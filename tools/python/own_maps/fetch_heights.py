#!/usr/bin/env python3
"""Makes the height tiles that `generator_tool --srtm_path` reads, from open global models.

  fetch_heights.py --source glo30 --maps Slovenia_East Slovenia_West
  fetch_heights.py --source sonny --maps Slovenia_East Slovenia_West
  fetch_heights.py --source etopo --maps Slovenia_West

Sources:
  sonny    the ground from laser scans, Europe, CC BY 4.0, https://sonny.4lima.de. Google gives the 1" archives only to
           a signed in person: download them by a browser to own_maps/sources/heights/sonny_raw, they are repacked
  glo30    Copernicus DEM, the surface with forests and buildings, https://registry.opendata.aws/copernicus-dem/
  etopo    the depths of the sea, zero on the land, public domain, https://www.ncei.noaa.gov/products/etopo-global-relief-model.
           Only for build_terrain.py --depths: roads, bridges and ferries have to be at the heights of the other sources
  gedtm30  the ground without forests and buildings, CC BY 4.0, https://codeberg.org/openlandmap/GEDTM30, a slow server

Sonny has no tiles of an open sea: with --maps the absent ones are listed, make the ones of the sea by --sea.

A tile is N46E014.SRTMGL1.hgt.zip: 3601 x 3601 samples, one per arc second, the edges shared with the neighbours.
Needs `rasterio`.
"""

import argparse
import io
import math
import os
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
import rasterio
from mirror_maps import REPO, limit_rects
from rasterio.enums import Resampling
from rasterio.merge import merge
from rasterio.warp import reproject

SAMPLES = 3601
STEP = 1 / 3600
VOID = -32768
MARGIN = 0.1  # Degrees around a map: a road which crosses its border needs heights at all its points.
GEDTM30 = "https://s3.opengeohub.org/global/dtm/v1.2/gedtm_rf_m_30m_s_20060101_20151231_go_epsg.4326.3855_v1.2.tif"
GLO30 = "https://copernicus-dem-30m.s3.amazonaws.com/{0}/{0}.tif"

ETOPO = "https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/15s/15s_surface_elev_gtif/{}"
ETOPO_SIDE = 15  # Degrees.
ETOPO_STEP = 1 / 240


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


def etopo_path(raw, lat, lon):
    """The file of 15 x 15 degrees, named by its north-west corner, which has the point. It is downloaded once."""
    top = math.floor(lat / ETOPO_SIDE) * ETOPO_SIDE + ETOPO_SIDE
    left = math.floor(lon / ETOPO_SIDE) * ETOPO_SIDE
    path = raw / f"ETOPO_2022_v1_15s_{tile_name(top, left)}_surface.tif"
    if not path.exists():
        part = path.with_suffix(".part")
        urllib.request.urlretrieve(ETOPO.format(path.name), part)
        part.rename(path)
    return path


def make_depths(lat, lon, raw, folder):
    name = tile_name(lat, lon)
    path = folder / f"{name}.SRTMGL1.hgt.zip"
    if path.exists():
        return f"{path.name}: present"
    # The samples of the model are between the degrees, so a tile needs a few of them from around.
    margin = 4 * ETOPO_STEP
    bounds = (lon - margin, lat - margin, lon + 1 + margin, lat + 1 + margin)
    corners = [(y, (x + 180) % 360 - 180) for y in (bounds[1], bounds[3]) for x in (bounds[0], bounds[2])]
    datasets = [rasterio.open(p) for p in sorted({etopo_path(raw, *c) for c in corners if -90 <= c[0] < 90})]
    source, transform = merge(datasets, bounds=bounds, nodata=0)
    crs = datasets[0].crs
    for d in datasets:
        d.close()
    heights = np.zeros((SAMPLES, SAMPLES), "float32")
    target = rasterio.transform.from_origin(lon - STEP / 2, lat + 1 + STEP / 2, STEP, STEP)
    reproject(source[0], heights, src_transform=transform, src_crs=crs, dst_transform=target, dst_crs=crs,
              resampling=Resampling.bilinear)  # fmt: skip
    return write_tile(folder, name, np.rint(np.minimum(heights, 0)))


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
    parser.add_argument("--source", choices=("sonny", "glo30", "gedtm30", "etopo"), required=True)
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

    if args.source == "etopo":
        raw = args.dir / "etopo_raw"
        raw.mkdir(exist_ok=True)
        for tile in tiles_of(args.maps):
            print(make_depths(*tile, raw, folder), flush=True)
        return

    os.environ.setdefault("GDAL_DISABLE_READDIR_ON_OPEN", "EMPTY_DIR")
    with ThreadPoolExecutor(4) as pool:
        for line in pool.map(lambda t: make_tile(args.source, *t, folder), tiles_of(args.maps)):
            print(line, flush=True)


if __name__ == "__main__":
    main()
