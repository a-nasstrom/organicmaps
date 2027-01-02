"""The sources of heights and depths, by the table in sources.toml: which ones have a square, and how to read it."""

import io
import math
import re
import tomllib
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path

import numpy as np
import rasterio
from mirror_maps import API, Drive
from rasterio.enums import Resampling
from rasterio.merge import merge
from rasterio.transform import from_origin
from rasterio.warp import reproject

TABLE = Path(__file__).with_name("sources.toml")
NODES = 3600  # In a degree. A tile has one more, its sides are common with the neighbours.
STEP = 1 / NODES
MARGIN = 360  # Nodes around a tile that its depths are made with: neighbours have the same ones at their common side.
BLEND = 0.03  # Degrees from the edge of a source of depths to where the next one is not seen.
VOID = -32768


class Latitude(int):
    def __format__(self, spec):
        return f"{abs(self):02d}" if not spec else ("NS" if spec.isupper() else "ns")[self < 0] + f"{abs(self):02d}"


class Longitude(int):
    def __format__(self, spec):
        return f"{abs(self):03d}" if not spec else ("EW" if spec.isupper() else "ew")[self < 0] + f"{abs(self):03d}"


def tile_name(lat, lon):
    return f"{Latitude(lat):N}{Longitude(lon):E}"


def open_raster(path):
    try:
        return rasterio.open(path)
    except rasterio.errors.RasterioIOError as e:
        if re.search("404|No such file", str(e)):
            return None
        raise


def download(url, path):
    part = path.with_name(path.name + ".part")
    path.parent.mkdir(parents=True, exist_ok=True)
    request = urllib.request.Request(url, headers={"User-Agent": "own-maps/1.0"})
    with urllib.request.urlopen(request, timeout=300) as source, open(part, "wb") as target:
        while data := source.read(1 << 20):
            target.write(data)
    part.rename(path)
    return path


class Source:
    def __init__(self, row, folder, offline, drive):
        self.row = row
        self.name = row["name"]
        self.raw = folder / f"{self.name}_raw"
        self.offline = offline
        self.drive = drive

    def must_have(self, lat, lon):
        return tile_name(lat, lon) in self.row.get("squares", [])

    def may_have(self, lat, lon):
        if tile_name(lat, lon) in self.row.get("except", {}):
            return False
        if "squares" in self.row:
            return self.must_have(lat, lon)
        return any(w < lon + 1 and e > lon and s < lat + 1 and n > lat for w, s, e, n in self.row["boxes"])

    def address(self, lat, lon, side=1):
        """Of the file with the square, files of |side| degrees."""
        bottom, left = math.floor(lat / side) * side, math.floor(lon / side) * side
        return self.row["address"].format(
            bottom=Latitude(bottom), top=Latitude(bottom + side), left=Longitude(left), right=Longitude(left + side)
        )

    def heights(self, lat, lon):
        """3601 x 3601 heights from the north-west corner, VOID where unknown. None without the square."""
        return {"archive": self._from_archive, "cog": self._from_cog}[self.row["access"]](lat, lon)

    def _from_archive(self, lat, lon):
        name = tile_name(lat, lon)
        path = self.raw / f"{name}.zip"
        if not path.exists() and self.drive and not self.offline:
            self.drive.fetch(path)
        if not path.exists():
            return None
        data = next((data for tile, data in hgt_files(path) if tile == name), None)
        if data is None or len(data) != 2 * (NODES + 1) ** 2:
            raise SystemExit(f"{path} has no tile of 1 arc second")
        return np.frombuffer(data, ">i2").reshape(NODES + 1, NODES + 1).astype("int16")

    def _from_cog(self, lat, lon):
        # The sides of a tile are between the pixels of the neighbour files.
        datasets = []
        for address in sorted({self.address(y, x) for y in range(lat - 1, lat + 2) for x in range(lon - 1, lon + 2)}):
            local = self.raw / address.rsplit("/", 1)[1]
            dataset = open_raster(local if local.exists() or self.offline else address)
            if dataset:
                datasets.append(dataset)
        # Samples are the centers of pixels, so the bounds are half a step wider than the degree.
        bounds = (lon - STEP / 2, lat - STEP / 2, lon + 1 + STEP / 2, lat + 1 + STEP / 2)
        if not any(overlap(d.bounds, bounds) > 0.01 for d in datasets):
            return None
        units = self.row.get("units", 1)
        unknown = -999999
        data, _ = merge(
            datasets, bounds=bounds, res=STEP, nodata=unknown, dtype="float64", resampling=Resampling.bilinear
        )
        for dataset in datasets:
            dataset.close()
        heights = data[0]
        assert heights.shape == (NODES + 1, NODES + 1), heights.shape
        heights = np.where(heights > -999 * units, np.rint(heights / units), VOID).astype("int16")
        # The sides are half a pixel out of the file, if there is no neighbour.
        for side, inner in ((heights[0], heights[1]), (heights[-1], heights[-2]),
                            (heights[:, 0], heights[:, 1]), (heights[:, -1], heights[:, -2])):  # fmt: skip
            np.copyto(side, inner, where=side == VOID)
        return heights

    def depths(self, lat, lon):
        """Depths at the nodes of a tile with MARGIN around, 0 is the land, and the trust in them from 0 to 1."""
        margin = MARGIN * STEP
        bounds = (lon - margin, lat - margin, lon + 1 + margin, lat + 1 + margin)
        paths = {"wcs": self._box, "sheets": self._sheets}[self.row["access"]](lat, lon, bounds)
        side = NODES + 1 + 2 * MARGIN
        if not paths:
            return None, np.zeros((side, side), "float32")
        datasets = [rasterio.open(path) for path in paths]
        source, transform = merge(datasets, bounds=intersection(extent(datasets), widen(bounds, 2 * self.row["step"])))
        crs = datasets[0].crs
        west, south, east, north = extent(datasets)
        for dataset in datasets:
            dataset.close()

        depths = np.zeros((side, side), "float32")
        target = from_origin(bounds[0] - STEP / 2, bounds[3] + STEP / 2, STEP, STEP)
        # A source knows the land, too: its heights would raise the bottom by the shore.
        reproject(
            np.minimum(source[0], 0), depths, src_transform=transform, src_crs=crs, dst_transform=target, dst_crs=crs,
            resampling=Resampling.bilinear,
        )  # fmt: skip
        x = bounds[0] + np.arange(side) * STEP
        y = bounds[3] - np.arange(side) * STEP
        to_edge = np.minimum.outer(np.minimum(y - south, north - y), np.minimum(x - west, east - x))
        return depths, np.clip(to_edge / BLEND, 0, 1).astype("float32")

    def _box(self, lat, lon, bounds):
        """One file that has the most of the bounds, downloaded if none has the whole tile."""
        box = next(intersection(bounds, box) for box in self.row["boxes"] if overlap(bounds, box))
        files = []
        for path in sorted(self.raw.glob("*.tif")):
            with rasterio.open(path) as dataset:
                files.append((overlap(dataset.bounds, box), path))
        best, path = max(files, default=(0, None))
        if best > 0.999 or (self.offline and best > 0):
            return [path]
        if self.offline:
            return []
        west, south, east, north = box
        address = self.row["address"].format(west=west, south=south, east=east, north=north)
        return [download(address, self.raw / f"{self.name}_{tile_name(lat, lon)}.tif")]

    def _sheets(self, lat, lon, bounds):
        corners = {(y, (x + 180) % 360 - 180) for y in (bounds[1], bounds[3]) for x in (bounds[0], bounds[2])}
        paths = set()
        for address in {self.address(y, x, self.row["sheet"]) for y, x in corners if -90 <= y < 90}:
            path = self.raw / address.rsplit("/", 1)[1]
            if not path.exists():
                if self.offline:
                    raise SystemExit(f"No {path}")
                download(address, path)
            paths.add(path)
        return sorted(paths)


class DriveFolder:
    """A folder of a shared Google Drive with the archives."""

    def __init__(self, key, drive_id, folder_id):
        self.drive = Drive(key, drive_id)
        self.files = self.drive.children(folder_id)

    def fetch(self, path):
        if found := self.files.get(path.name):
            path.parent.mkdir(parents=True, exist_ok=True)
            part = path.with_name(path.name + ".part")
            part.write_bytes(self.drive.request(f"{API}/files/{found['id']}?alt=media&supportsAllDrives=true").read())
            part.rename(path)


def extent(datasets):
    lefts, bottoms, rights, tops = zip(*(d.bounds for d in datasets))
    return min(lefts), min(bottoms), max(rights), max(tops)


def widen(bounds, by):
    return bounds[0] - by, bounds[1] - by, bounds[2] + by, bounds[3] + by


def intersection(a, b):
    return max(a[0], b[0]), max(a[1], b[1]), min(a[2], b[2]), min(a[3], b[3])


def overlap(a, b):
    """The part of |b| that is in |a|."""
    west, south, east, north = intersection(a, b)
    return max(0, east - west) * max(0, north - south) / ((b[2] - b[0]) * (b[3] - b[1]))


def hgt_files(archive):
    """Tiles of an archive, also of one that Google made of the archives of a folder."""
    with zipfile.ZipFile(archive) as z:
        for name in z.namelist():
            if name.lower().endswith(".zip"):
                yield from hgt_files(io.BytesIO(z.read(name)))
            elif name.lower().endswith(".hgt"):
                yield Path(name).stem.upper(), z.read(name)


def read_table():
    return tomllib.loads(TABLE.read_text(encoding="utf-8"))


def attributions(names):
    """What the apps must tell about the sources."""
    keys = ("name", "url", "license", "attribution", "changed")
    return [{k: row[k] for k in keys} for rows in read_table().values() for row in rows if row["name"] in names]
