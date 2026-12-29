#!/usr/bin/env python3
"""Makes the height tiles that `generator_tool --srtm_path` reads, from open global models.

  fetch_heights.py --source glo30 --maps Slovenia_East Slovenia_West
  fetch_heights.py --source sonny --maps Slovenia_East Slovenia_West

Sources:
  sonny    the ground from laser scans, Europe, CC BY 4.0, https://sonny.4lima.de. Google gives the 1" archives only to
           a signed in person: download them by a browser to own_maps/sources/heights/sonny_raw, they are repacked
  glo30    Copernicus DEM, the surface with forests and buildings, https://registry.opendata.aws/copernicus-dem/
  gedtm30  the ground without forests and buildings, CC BY 4.0, https://codeberg.org/openlandmap/GEDTM30, a slow server

Sonny has no tiles of an open sea: with --maps the absent ones are listed, make the ones of the sea by --sea.

A tile is N46E014.SRTMGL1.hgt.zip: 3601 x 3601 samples, one per arc second, the edges shared with the neighbours.
Needs `rasterio`.
"""

import argparse
import io
import math
import os
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
import rasterio
from mirror_maps import REPO, limit_rects
from rasterio.enums import Resampling
from rasterio.merge import merge

SAMPLES = 3601
STEP = 1 / 3600
VOID = -32768
MARGIN = 0.1  # Degrees around a map: a road which crosses its border needs heights at all its points.
GEDTM30 = "https://s3.opengeohub.org/global/dtm/v1.2/gedtm_rf_m_30m_s_20060101_20151231_go_epsg.4326.3855_v1.2.tif"
GLO30 = "https://copernicus-dem-30m.s3.amazonaws.com/{0}/{0}.tif"


def tile_name(lat, lon):
    return f"{'NS'[lat < 0]}{abs(lat):02d}{'EW'[lon < 0]}{abs(lon):03d}"


def sources(source, lat, lon):
    """Urls of the files under a tile, and how many of their units are in a meter."""
    if source == "gedtm30":
        return [GEDTM30], 10
    around = [(y, x) for y in (lat - 1, lat, lat + 1) for x in (lon - 1, lon, lon + 1)]
    names = [f"Copernicus_DSM_COG_10_{'NS'[y < 0]}{abs(y):02d}_00_{'EW'[x < 0]}{abs(x):03d}_00_DEM" for y, x in around]
    return [GLO30.format(name) for name in names], 1


def open_existing(url):
    try:
        return rasterio.open(url)
    except rasterio.errors.RasterioIOError as e:
        if "404" in str(e):
            return None  # No tile over an open sea.
        raise


def make_tile(source, lat, lon, folder):
    path = folder / f"{tile_name(lat, lon)}.SRTMGL1.hgt.zip"
    if path.exists():
        return f"{path.name}: present"
    urls, units = sources(source, lat, lon)
    datasets = [d for d in map(open_existing, urls) if d]
    if not datasets:
        return write_tile(folder, tile_name(lat, lon), np.zeros((SAMPLES, SAMPLES)))
    # Samples are the centers of pixels, so the bounds are half a step wider than the degree.
    bounds = (lon - STEP / 2, lat - STEP / 2, lon + 1 + STEP / 2, lat + 1 + STEP / 2)
    data, _ = merge(datasets, bounds=bounds, res=STEP, nodata=-999999, dtype="float64", resampling=Resampling.bilinear)
    for d in datasets:
        d.close()
    heights = data[0]
    assert heights.shape == (SAMPLES, SAMPLES), heights.shape
    known = heights > -999 * units
    # The models have no data only over the sea.
    return write_tile(folder, tile_name(lat, lon), np.where(known, np.rint(heights / units), 0))


def hgt_files(archive):
    """Tiles of an archive, also of one that Google made of the archives of a folder."""
    with zipfile.ZipFile(archive) as z:
        for name in z.namelist():
            if name.lower().endswith(".zip"):
                yield from hgt_files(io.BytesIO(z.read(name)))
            elif name.lower().endswith(".hgt"):
                yield Path(name).stem.upper(), z.read(name)


def write_tile(folder, name, heights):
    known = heights[heights != VOID]
    if not known.size:
        raise SystemExit(f"No heights in {name}")
    path = folder / f"{name}.SRTMGL1.hgt.zip"
    part = path.with_suffix(".part")
    with zipfile.ZipFile(part, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr(f"{name}.hgt", heights.astype(">i2").tobytes())
    part.rename(path)
    return f"{path.name}: {known.min()}..{known.max()} m, unknown {heights.size - known.size}"


def repack(raw, folder):
    archives = sorted(raw.glob("*.zip"))
    if not archives:
        raise SystemExit(f"No archives in {raw}")
    for archive in archives:
        for name, data in hgt_files(archive):
            heights = np.frombuffer(data, ">i2")
            if heights.size != SAMPLES * SAMPLES:
                raise SystemExit(f"{name} of {archive.name} is not a tile of 1 arc second")
            print(write_tile(folder, name, heights), flush=True)


def tiles_of(map_ids):
    tiles = set()
    for left, bottom, right, top in (rect for map_id in map_ids for rect in limit_rects(map_id)):
        lats = range(max(-90, math.floor(bottom - MARGIN)), min(90, math.ceil(top + MARGIN)))
        lons = range(max(-180, math.floor(left - MARGIN)), min(180, math.ceil(right + MARGIN)))
        tiles |= {(lat, lon) for lat in lats for lon in lons}
    return sorted(tiles)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--source", choices=("sonny", "glo30", "gedtm30"), required=True)
    parser.add_argument("--maps", nargs="+", help="ids of data/countries.json, not groups")
    parser.add_argument("--sea", nargs="+", default=[], help="tiles to make of zeros, like N44E012")
    parser.add_argument("--dir", type=Path, default=REPO / "own_maps/sources/heights")
    args = parser.parse_args()
    folder = args.dir / args.source
    folder.mkdir(parents=True, exist_ok=True)
    for name in args.sea:
        print(write_tile(folder, name, np.zeros((SAMPLES, SAMPLES))))
    if args.source == "sonny":
        repack(args.dir / "sonny_raw", folder)
        absent = [
            n for t in tiles_of(args.maps or []) if not (folder / f"{(n := tile_name(*t))}.SRTMGL1.hgt.zip").exists()
        ]
        if absent:
            print("No tiles, download them or make the sea by --sea:", *absent)
        return
    if not args.maps:
        parser.error("--maps is needed for this source")

    os.environ.setdefault("GDAL_DISABLE_READDIR_ON_OPEN", "EMPTY_DIR")
    with ThreadPoolExecutor(4) as pool:
        for line in pool.map(lambda t: make_tile(args.source, *t, folder), tiles_of(args.maps)):
            print(line, flush=True)


if __name__ == "__main__":
    main()
