#!/usr/bin/env python3
"""Builds the terrain files with terrain_generator_tool, and their catalog in the format of data/twm_grid.json.

  build_terrain.py --tool build/terrain_generator_tool --heights own_maps/sources/heights/sonny \\
    --depths own_maps/sources/heights/etopo --output own_maps/build/terrain --maps Slovenia_West Slovenia_East --blocks N45E013:3x2 N46E016:1x1

A block is its south-west corner and its size in degrees, west to east first. Every degree of it needs a height tile,
see fetch_heights.py. The depths are in tiles of their own, a tile without the sea is not needed. Needs `blake3`.
"""

import argparse
import base64
import datetime
import json
import re
import subprocess
from pathlib import Path

from blake3 import blake3
from mirror_maps import digest, is_under


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tool", type=Path, required=True)
    parser.add_argument("--heights", type=Path, required=True)
    parser.add_argument("--depths", type=Path, help="tiles with the depths of the sea, without them it is flat")
    parser.add_argument("--output", type=Path, required=True, help="the files go to its <version> folder")
    parser.add_argument("--version", type=int, default=int(datetime.date.today().strftime("%y%m%d")))
    parser.add_argument("--maps", nargs="+", required=True, help="the maps which the terrain is downloaded with")
    parser.add_argument("--blocks", nargs="+", required=True)
    args = parser.parse_args()

    folder = args.output / str(args.version)
    folder.mkdir(parents=True, exist_ok=True)
    blocks = []
    for block in args.blocks:
        match = re.fullmatch(r"([NS]\d\d[EW]\d{3}):(\d+)x(\d+)", block)
        if not match:
            parser.error(f"Bad block {block}")
        name, width, height = match[1], int(match[2]), int(match[3])
        subprocess.run(
            [args.tool, f"--heights={args.heights}", f"--block={name}", f"--width={width}", f"--height={height}",
             f"--output={folder}"] + ([f"--depths={args.depths}"] if args.depths else []),
            check=True,
        )  # fmt: skip
        path = folder / f"{name}.twm"
        hash = base64.b64encode(digest(path, blake3()).digest()[:9]).decode()
        blocks.append({"id": name, "sx": width, "sy": height, "s": path.stat().st_size, "h": hash})

    coverage = {}
    for map_id in args.maps:
        coverage[map_id] = [b["id"] for b in blocks if is_under(b, map_id)]
        if not coverage[map_id]:
            raise SystemExit(f"No blocks under {map_id}")
    catalog = {"v": args.version, "blocks": blocks, "mwms": coverage}
    (folder / "twm_grid.json").write_text(json.dumps(catalog, indent=1) + "\n")


if __name__ == "__main__":
    main()
