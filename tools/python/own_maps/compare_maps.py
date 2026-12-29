#!/usr/bin/env python3
"""Compares own maps with the ready ones: sizes, types of objects, routes and search.

  compare_maps.py --tools build-own-maps --ready own_maps/ready/maps/261110 --own own_maps/build/maps/<run>/261229

The routes and the queries are in compare/slovenia, see --cases. A line of a route is "lat lon lat lon". The maps of the
neighbour countries for the routes over the border are taken from the folder of the ready maps for both sides. Needs
generator_tool, routes_builder_tool and search_quality_tool. Prints only what differs more than --tolerance, and totals.
"""

import argparse
import re
import struct
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
DATA = REPO / "data"
VEHICLES = ("car", "bicycle", "pedestrian")


def run(command):
    result = subprocess.run([str(c) for c in command], capture_output=True, text=True)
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
    offset += 16 * get("Q")  # Checkpoints.
    if get("Q") == 0:
        return code, 0, 0
    return code, get("d") / 60, get("d") / 1000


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

    def types(self, map_id):
        folder = self.root / f"types_{map_id}"
        folder.mkdir()
        (folder / f"{map_id}.mwm").symlink_to(self.maps[map_id].resolve())
        run([self.args.tools / "generator_tool", f"--data_path={folder}", f"--user_resource_path={DATA}",
             f"--output={map_id}", "--stats_types"])  # fmt: skip
        text = (folder / f"{map_id}.stats").read_text()
        return {name: int(count) for name, count in re.findall(r"^ *([\w-]+): size =.*?features = *(\d+);", text, re.M)}

    def routes(self, vehicle, resources):
        dump = self.root / f"dump_{vehicle}"
        dump.mkdir()
        cases = self.args.cases / f"{vehicle}.txt"
        run([self.args.tools / "routes_builder_tool", f"--routes_file={cases}", f"--dump_path={dump}",
             f"--data_path={self.root / 'routing'}/", f"--resources_path={resources}/", f"--vehicle_type={vehicle}",
             "--threads=2", "--timeout=60"])  # fmt: skip
        return [read_route(dump / f"{i}.mapsme.dump") for i in range(len(cases.read_text().splitlines()))]

    def search(self):
        names = self.root / "list.txt"
        names.write_text("\n".join([*self.maps, "World", "WorldCoasts"]) + "\n")
        out = run([self.args.tools / "search_quality_tool", f"--data_path={DATA}/", f"--mwm_path={self.root / 'search'}/",
                   f"--mwm_list_path={names}", f"--queries_path={self.args.cases / 'queries.txt'}", "--viewport=zurich",
                   "--top=1", "--locale=en"])  # fmt: skip
        return {q.strip(): answer.strip() for q, answer in re.findall(r"^(\S.*?)\s*\t\[[\d.]+s\]\n(\t.*)?", out, re.M)}


def compare(ready, own, resources, args):
    with ThreadPoolExecutor(6) as pool:
        types = [(m, pool.submit(ready.types, m), pool.submit(own.types, m)) for m in sorted(own.maps)]
        routes = [(v, pool.submit(ready.routes, v, resources), pool.submit(own.routes, v, resources)) for v in VEHICLES]
        search = pool.submit(ready.search), pool.submit(own.search)

    for map_id, a, b in types:
        a, b = a.result(), b.result()
        sizes = [side.maps[map_id].stat().st_size / 1e6 for side in (ready, own)]
        print(f"{map_id}: {sizes[0]:.0f} -> {sizes[1]:.0f} MB, objects {sum(a.values())} -> {sum(b.values())}")
        for name in sorted(a.keys() | b.keys()):
            was, now = a.get(name, 0), b.get(name, 0)
            if abs(was - now) > max(args.min_objects, args.tolerance * max(was, now)) or (
                min(was, now) == 0 and max(was, now) > 3
            ):
                print(f"  {name}: {was} -> {now}")

    for vehicle, a, b in routes:
        a, b, same = a.result(), b.result(), 0
        for i, (x, y) in enumerate(zip(a, b), 1):
            close = x[0] == y[0] and all(abs(p - q) <= args.tolerance * max(p, q) for p, q in zip(x[1:], y[1:]))
            same += close
            if not close:
                print(
                    f"  {vehicle} {i}: code {x[0]} -> {y[0]}, {x[2]:.2f} -> {y[2]:.2f} km, {x[1]:.1f} -> {y[1]:.1f} min"
                )
        print(f"{vehicle}: {same} of {len(a)} routes are the same, {sum(x[0] != 0 for x in b)} not built")

    a, b = (s.result() for s in search)
    for query in a:
        if a[query] != b.get(query):
            print(f"  {query}: {a[query]} -> {b.get(query)}")
    print(f"search: {sum(a[q] == b.get(q) for q in a)} of {len(a)} first answers are the same")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tools", type=Path, required=True, help="the folder with the built tools")
    parser.add_argument("--ready", type=Path, required=True)
    parser.add_argument("--own", type=Path, required=True)
    parser.add_argument("--cases", type=Path, default=Path(__file__).parent / "compare/slovenia")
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
