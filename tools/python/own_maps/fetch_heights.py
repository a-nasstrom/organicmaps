#!/usr/bin/env python3
"""Makes the tiles of heights and depths for maps, from the sources that sources.toml has for their region.

  fetch_heights.py --maps Slovenia_East Slovenia_West

  land/      heights of the land, 0 is the sea, for roads (SRTM_PATH of map_generator.ini) and the terrain
  depths/    depths of the sea, no data is the land, only for build_terrain.py --depths: roads, bridges and ferries have
             to be at the heights of the land
  sources.json   the sources of each tile, its check sum, and what has to be told about the sources

Where the sea is, is known by the coastline, see build_coasts.py. A tile is N46E014.SRTMGL1.hgt.zip: 3601 x 3601 samples,
one per arc second, the edges shared with the neighbours.

What is downloaded stays in <source>_raw/. Sonny's archives are not given without signing in: put them there by hand, or
give a folder of a shared Google Drive that has them. Needs `rasterio`.
"""

import argparse
import datetime
import hashlib
import json
import math
import os
import subprocess
import tempfile
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from mirror_maps import REPO, limit_rects
from rasterio.fill import fillnodata
from sources import MARGIN, NODES, VOID, DriveFolder, Source, attributions, read_table, tile_name

MAP_MARGIN = 0.1  # Degrees around a map: a road which crosses its border needs heights at all its points.
SUFFIX = ".SRTMGL1.hgt.zip"
INNER = np.s_[MARGIN:-MARGIN, MARGIN:-MARGIN]


def tiles_of(map_ids):
    tiles = set()
    for left, bottom, right, top in (rect for map_id in map_ids for rect in limit_rects(map_id)):
        lats = range(max(-90, math.floor(bottom - MAP_MARGIN)), min(90, math.ceil(top + MAP_MARGIN)))
        lons = range(max(-180, math.floor(left - MAP_MARGIN)), min(180, math.ceil(right + MAP_MARGIN)))
        tiles |= {(lat, lon) for lat in lats for lon in lons}
    return sorted(tiles)


def sea_masks(tool, coasts, tiles):
    """{tile: where the sea is, with MARGIN around}"""
    names = [tile_name(*tile) for tile in tiles]
    side = NODES + 1 + 2 * MARGIN
    with tempfile.TemporaryDirectory() as folder:
        subprocess.run(
            [tool, f"--sea_masks={','.join(names)}", f"--margin={MARGIN}", f"--coasts={coasts}",
             f"--resources={REPO / 'data'}", f"--output={folder}"],
            check=True, stderr=subprocess.DEVNULL,
        )  # fmt: skip
        return {
            tile: np.fromfile(Path(folder) / f"{name}.sea", "uint8").reshape(side, side) > 0
            for tile, name in zip(tiles, names)
        }


def make_heights(sources, tile, sea):
    heights = np.full((NODES + 1, NODES + 1), VOID, "int16")
    used = []
    for source in sources:
        if not ((heights == VOID) & ~sea).any():
            break
        if not source.may_have(*tile):
            continue
        data = source.heights(*tile)
        if data is None:
            if source.must_have(*tile):
                raise SystemExit(f"{source.name} has to have {tile_name(*tile)}")
            continue
        better = (heights == VOID) & (data != VOID)
        if better.any():
            heights[better] = data[better]
            used.append(source.name)
    absent = heights == VOID
    if on_land := np.count_nonzero(absent & ~sea):
        raise SystemExit(f"No heights for {on_land} samples of the land in {tile_name(*tile)}")
    heights[absent] = 0
    return heights, used


def make_depths(sources, tile, sea):
    """|sea| is with MARGIN around."""
    depths = np.zeros(sea.shape, "float32")
    used = []
    # From the last source to the first one, each next covers the former.
    for source in reversed(sources):
        if source.may_have(*tile):
            data, trust = source.depths(*tile)
            if (trust[INNER] > 0).any():
                depths = depths + trust * (data - depths)
                used.insert(0, source.name)
    # Grids are coarse, in some places by the shore they have the land where the sea is.
    known = ~sea | (depths < 0)
    depths[~sea] = 0
    depths = fillnodata(depths, known, max_search_distance=MARGIN)
    depths = np.rint(np.minimum(np.nan_to_num(depths), 0)).astype("int16")
    depths[~sea] = VOID
    return depths[INNER], used


def write_tile(folder, name, samples):
    data = samples.astype(">i2").tobytes()
    path = folder / f"{name}{SUFFIX}"
    part = path.with_suffix(".part")
    with zipfile.ZipFile(part, "w") as z:
        z.writestr(zipfile.ZipInfo(f"{name}.hgt"), data, zipfile.ZIP_DEFLATED)
    part.rename(path)
    known = samples[samples != VOID]
    print(f"{folder.name}/{name}: {known.min()}..{known.max()} m", flush=True)
    return hashlib.sha256(data).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--maps", nargs="+", required=True, help="ids of data/countries.json, not groups")
    parser.add_argument("--dir", type=Path, default=REPO / "own_maps/sources/heights")
    parser.add_argument("--coasts", type=Path, default=REPO / "own_maps/build/coasts/latest_coasts.geom")
    parser.add_argument("--tool", type=Path, default=REPO / "build-own-maps/terrain_generator_tool")
    parser.add_argument("--offline", action="store_true", help="only what is in *_raw/, without downloads")
    parser.add_argument("--drive", nargs=3, metavar=("KEY", "DRIVE_ID", "FOLDER_ID"), help="where the archives are")
    args = parser.parse_args()

    os.environ.setdefault("GDAL_DISABLE_READDIR_ON_OPEN", "EMPTY_DIR")
    drive = DriveFolder(*args.drive) if args.drive else None
    table = read_table()
    heights, depths = (
        [Source(row, args.dir, args.offline, drive) for row in table[kind]] for kind in ("heights", "depths")
    )
    land_dir, depths_dir = args.dir / "land", args.dir / "depths"
    for folder in (land_dir, depths_dir):
        folder.mkdir(parents=True, exist_ok=True)
    report_path = args.dir / "sources.json"
    report = json.loads(report_path.read_text()) if report_path.exists() else {"tiles": {}}

    tiles = tiles_of(args.maps)
    masks = sea_masks(args.tool, args.coasts, tiles)

    def make(tile):
        name, sea = tile_name(*tile), masks[tile]
        data, used = make_heights(heights, tile, sea[INNER])
        row = {"date": f"{datetime.date.today()}", "heights": used, "heights_sum": write_tile(land_dir, name, data)}
        if sea[INNER].any():
            data, used = make_depths(depths, tile, sea)
            row |= {"depths": used, "depths_sum": write_tile(depths_dir, name, data)}
        return name, row

    with ThreadPoolExecutor(4) as pool:
        report["tiles"].update(pool.map(make, tiles))
    report["tiles"] = dict(sorted(report["tiles"].items()))
    names = {name for row in report["tiles"].values() for name in row["heights"] + row.get("depths", [])}
    report["attributions"] = attributions(names)
    report_path.write_text(json.dumps(report, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
