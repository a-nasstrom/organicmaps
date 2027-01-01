#!/usr/bin/env python3
"""Compares own maps with the ready ones: sizes, types of objects, roads, marked trails, routes and search.

  compare_maps.py --tools build-own-maps --ready own_maps/ready/maps/261110 --own own_maps/build/maps/<run>/261229

The routes and the queries are in compare/<country>, see --cases. A line of a route is "lat lon lat lon". The maps of
the neighbour countries for the routes over the border are taken from the folder of the ready maps for both sides. Needs
generator_tool, routes_builder_tool and search_quality_tool. Prints only what differs more than --tolerance, and totals.
Roads are compared one by one at the same place, trails by their OSM ids.
"""

import argparse
import re
import struct
import subprocess
import tempfile
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
DATA = REPO / "data"
VEHICLES = ("car", "bicycle", "pedestrian")


def run(command):
    result = subprocess.run([str(c) for c in command], capture_output=True, text=True, errors="replace")
    if result.returncode != 0:
        raise SystemExit(f"{command[0]} failed:\n{result.stderr[-2000:]}")
    return result.stdout


def read_route(path):
    """The result code, minutes and kilometers. The format is in routes_builder.cpp, RoutesBuilder::Result::Dump()."""
    data, offset = path.read_bytes(), 0

    def get(kind):
        nonlocal offset
        value = struct.unpack_from("<" + kind, data, offset)[0]
        offset += struct.calcsize("<" + kind)
        return value

    code = get("i")
    get("d")  # Time of building.
    get("i")  # Vehicle.
    points = get("Q")
    offset += 16 * points  # Checkpoints.
    if get("Q") == 0:
        return code, 0, 0
    return code, get("d") / 60, get("d") / 1000


def sections(path):
    """The sizes of the sections by their names. The format is in files_container.cpp."""
    data = path.read_bytes()
    offset = struct.unpack_from("<Q", data)[0]

    def varuint():
        nonlocal offset
        value = shift = 0
        while True:
            byte = data[offset]
            offset += 1
            value |= (byte & 127) << shift
            shift += 7
            if byte < 128:
                return value

    sizes = {}
    for _ in range(varuint()):
        length = varuint()
        name = data[offset : offset + length].decode()
        offset += length
        varuint()  # Offset of the section.
        sizes[name] = varuint()
    return sizes


class Side:
    def __init__(self, name, folder, neighbours, args, root):
        self.name, self.args, self.root = name, args, root / name
        self.maps = {p.stem: p for p in folder.glob("*.mwm") if not p.stem.startswith("World")}
        # The routing tool wants maps in folders with their versions, the search tool wants them all together. Maps of
        # different builds must have different versions: the roads on a border are not checked within one version.
        folders = (
            (f"routing/{args.ready.resolve().name}", neighbours),
            (f"routing/{folder.resolve().name}", self.maps),
            ("search", self.maps),
        )
        for kind, maps in folders:
            links = self.root / kind
            links.mkdir(parents=True, exist_ok=True)
            for map_id, path in maps.items():
                (links / f"{map_id}.mwm").symlink_to(path.resolve())
        for world in ("World", "WorldCoasts"):
            (self.root / "search" / f"{world}.mwm").symlink_to(DATA / f"{world}.mwm")

    def objects(self, map_id):
        """The count of objects by type, the fields of roads by place and the OSM ids of trails."""
        folder = self.root / f"types_{map_id}"
        folder.mkdir()
        (folder / f"{map_id}.mwm").symlink_to(self.maps[map_id].resolve())
        out = run([self.args.tools / "generator_tool", f"--data_path={folder}", f"--user_resource_path={DATA}",
                   f"--output={map_id}", "--stats_types", "--dump_roads"])  # fmt: skip
        text = (folder / f"{map_id}.stats").read_text()
        types = re.findall(r"^ *([\w-]+): size =.*?features = *(\d+);", text, re.M)
        roads, trails = defaultdict(list), set()
        for line in out.split("\n"):
            kind, *values = line.split("\t")
            if kind == "road":
                roads[tuple(values[:3])].append(dict(field.split("=", 1) for field in values[3:]))
            elif kind == "trail":
                trails.add(int(values[0]))
        return {name: int(count) for name, count in types}, roads, trails

    def routes(self, cases, vehicle, resources):
        dump = self.root / f"dump_{cases.name}_{vehicle}"
        dump.mkdir()
        cases = cases / f"{vehicle}.txt"
        run([self.args.tools / "routes_builder_tool", f"--routes_file={cases}", f"--dump_path={dump}",
             f"--data_path={self.root / 'routing'}/", f"--resources_path={resources}/", f"--vehicle_type={vehicle}",
             "--threads=2", "--timeout=60"])  # fmt: skip
        return [read_route(dump / f"{i}.mapsme.dump") for i in range(len(cases.read_text().splitlines()))]

    def search(self, cases):
        names = self.root / f"list_{cases.name}.txt"
        names.write_text("\n".join([*self.maps, "World", "WorldCoasts"]) + "\n")
        out = run([self.args.tools / "search_quality_tool", f"--data_path={DATA}/", f"--mwm_path={self.root / 'search'}/",
                   f"--mwm_list_path={names}", f"--queries_path={cases / 'queries.txt'}", "--viewport=zurich",
                   "--top=1", "--locale=en"])  # fmt: skip
        return {q.strip(): answer.strip() for q, answer in re.findall(r"^(\S.*?)\s*\t(.*?)\t?\[[\d.]+s\]$", out, re.M)}


def compare_numbers(title, a, b, args, min_difference):
    for name in sorted(a.keys() | b.keys()):
        was, now = a.get(name, 0), b.get(name, 0)
        if abs(was - now) > max(min_difference, args.tolerance * max(was, now)) or (
            min(was, now) == 0 and max(was, now) > 3
        ):
            print(f"  {title}{name}: {was} -> {now}")


def compare_roads(a, b):
    same, fields = 0, Counter()
    for place in a.keys() & b.keys():
        for x, y in zip(a[place], b[place]):
            same += 1
            fields.update(name for name in x.keys() | y.keys() if x.get(name) != y.get(name))
    only = [sum(map(len, roads.values())) - same for roads in (a, b)]
    differ = ", ".join(f"{name} {count}" for name, count in fields.most_common()) or "nothing"
    print(f"  roads: {same} at the same place, only in ready {only[0]}, only in own {only[1]}; differ in {differ}")


def compare_trails(a, b):
    only = ["".join(f" {osm_id}" for osm_id in sorted(ids)) or " none" for ids in (a - b, b - a)]
    print(f"  trails: {len(a & b)} the same, only in ready:{only[0]}, only in own:{only[1]}")


def compare(ready, own, resources, args):
    def both(pool, method, *params):
        return [pool.submit(getattr(side, method), *params) for side in (ready, own)]

    with ThreadPoolExecutor(6) as pool:
        objects = {m: both(pool, "objects", m) for m in sorted(own.maps)}
        routes = {(c, v): both(pool, "routes", c, v, resources) for c in args.cases for v in VEHICLES}
        search = {c: both(pool, "search", c) for c in args.cases}

    for map_id, results in objects.items():
        (types_a, roads_a, trails_a), (types_b, roads_b, trails_b) = (r.result() for r in results)
        paths = [side.maps[map_id] for side in (ready, own)]
        sizes = [path.stat().st_size / 1e6 for path in paths]
        counts = [sum(types.values()) for types in (types_a, types_b)]
        print(f"{map_id}: {sizes[0]:.0f} -> {sizes[1]:.0f} MB, objects {counts[0]} -> {counts[1]}")
        compare_numbers("section ", *map(sections, paths), args, 1000)
        compare_numbers("", types_a, types_b, args, args.min_objects)
        compare_roads(roads_a, roads_b)
        compare_trails(trails_a, trails_b)

    for (cases, vehicle), results in routes.items():
        (a, b), same = (r.result() for r in results), 0
        for i, (x, y) in enumerate(zip(a, b), 1):
            close = x[0] == y[0] and all(abs(p - q) <= args.tolerance * max(p, q) for p, q in zip(x[1:], y[1:]))
            same += close
            if not close:
                print(
                    f"  {vehicle} {i}: code {x[0]} -> {y[0]}, {x[2]:.2f} -> {y[2]:.2f} km, {x[1]:.1f} -> {y[1]:.1f} min"
                )
        failed = sum(x[0] != 0 for x in b)
        print(f"{cases.name}, {vehicle}: {same} of {len(a)} routes are the same, {failed} not built")

    for cases, results in search.items():
        a, b = (r.result() for r in results)
        for query in a:
            if a[query] != b.get(query):
                print(f"  {query}: {a[query]} -> {b.get(query)}")
        print(f"{cases.name}, search: {sum(a[q] == b.get(q) for q in a)} of {len(a)} first answers are the same")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tools", type=Path, required=True, help="the folder with the built tools")
    parser.add_argument("--ready", type=Path, required=True)
    parser.add_argument("--own", type=Path, required=True)
    folder = Path(__file__).parent / "compare"
    parser.add_argument("--cases", type=lambda name: folder / name, nargs="+", default=[folder / "slovenia"],
                        help="folders of compare or paths to other ones")  # fmt: skip
    parser.add_argument("--tolerance", type=float, default=0.1)
    parser.add_argument("--min-objects", type=int, default=20)
    args = parser.parse_args()

    if args.ready.resolve().name == args.own.resolve().name:
        parser.error("The folders are named by the versions of the maps, the versions must differ")
    ready_maps = {p.stem: p for p in args.ready.glob("*.mwm")}
    own_maps = {p.stem for p in args.own.glob("*.mwm")}
    neighbours = {m: p for m, p in ready_maps.items() if m not in own_maps}
    with tempfile.TemporaryDirectory() as root:
        root = Path(root)
        resources = root / "resources"  # The routing tool takes the world map for an ordinary one.
        resources.mkdir()
        for path in DATA.iterdir():
            if path.suffix != ".mwm":
                (resources / path.name).symlink_to(path)
        ready = Side("ready", args.ready, {}, args, root)
        ready.maps = {m: p for m, p in ready.maps.items() if m in own_maps}  # The neighbours are linked already.
        own = Side("own", args.own, neighbours, args, root)
        compare(ready, own, resources, args)


if __name__ == "__main__":
    main()
