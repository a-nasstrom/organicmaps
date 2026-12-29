#!/usr/bin/env python3
"""Keeps ready maps and terrain in a local folder and uploads them to a Google shared drive.

  mirror_maps.py fetch Poland Austria Slovenia
  mirror_maps.py upload --key service_account.json --drive SHARED_DRIVE_ID

The folder has the layout of the map servers: maps/<version>/*.mwm, terrain/<version>/*.twm, each version with its
catalog. Files are checked against the catalog by size and BLAKE3, uploaded ones by SHA-1. Nothing is ever deleted
or replaced on the drive. Needs `blake3`, and `openssl` for the upload.
"""

import argparse
import base64
import functools
import hashlib
import json
import re
import shutil
import subprocess
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from blake3 import blake3

REPO = Path(__file__).resolve().parents[3]
CDN = "https://cdn.organicmaps.app"
API = "https://www.googleapis.com/drive/v3"
UPLOAD_API = "https://www.googleapis.com/upload/drive/v3/files"
FOLDER_TYPE = "application/vnd.google-apps.folder"
BLOCK = 1 << 20
UPLOAD_CHUNK = 32 * BLOCK


def digest(path, hasher):
    with open(path, "rb") as f:
        while data := f.read(BLOCK):
            hasher.update(data)
    return hasher


def is_valid(path, item):
    if not path.is_file() or path.stat().st_size != item["s"]:
        return False
    # The same truncated hash as in coding::Blake3::CalculateMwmBase64.
    return base64.b64encode(digest(path, blake3()).digest()[:9]).decode() == item["h"]


def nodes(node):
    yield node
    for child in node.get("g", []):
        yield from nodes(child)


@functools.cache
def limit_rects(map_id):
    """Left, bottom, right, top of every part of the map: a map may lie on both sides of the 180th meridian."""
    poly = (REPO / "data/borders" / f"{map_id}.poly").read_text()
    rects = []
    for ring in poly.split("END"):
        points = [(float(x), float(y)) for x, y in re.findall(r"^\s+(\S+)\s+(\S+)\s*$", ring, re.M)]
        if points:
            lons, lats = zip(*points)
            rects.append((min(lons), min(lats), max(lons), max(lats)))
    return rects


def block_origin(block_id):
    lat = int(block_id[1:3]) * (1 if block_id[0] == "N" else -1)
    lon = int(block_id[4:7]) * (1 if block_id[3] == "E" else -1)
    return lon, lat


def is_under(block, map_id):
    lon, lat = block_origin(block["id"])
    return any(
        lon < right and lon + block["sx"] > left and lat < top and lat + block["sy"] > bottom
        for left, bottom, right, top in limit_rects(map_id)
    )


def select(countries):
    catalog = json.loads((REPO / "data/countries.json").read_text())
    grid = json.loads((REPO / "data/twm_grid.json").read_text())
    maps, blocks = {}, {}
    for country in countries:
        found = [n for root in nodes(catalog) if root["id"] == country for n in nodes(root) if "g" not in n]
        if not found:
            raise SystemExit(f"No {country} in countries.json")
        maps.update((n["id"], n) for n in found)
    for map_id in maps:
        blocks.update((block["id"], block) for block in grid["blocks"] if is_under(block, map_id))
    return [
        ("maps", str(catalog["v"]), ".mwm", list(maps.values()), REPO / "data/countries.json"),
        ("terrain", str(grid["v"]), ".twm", list(blocks.values()), REPO / "data/twm_grid.json"),
    ]


def fetch_file(url, path, item):
    if is_valid(path, item):
        return
    part = path.with_name(path.name + ".part")
    for _ in range(3):
        try:
            request = urllib.request.Request(url, headers={"User-Agent": "map-mirror/1.0"})
            with urllib.request.urlopen(request, timeout=120) as src, open(part, "wb") as dst:
                shutil.copyfileobj(src, dst, BLOCK)
        except (urllib.error.URLError, TimeoutError, ConnectionError) as e:
            print("retry", path.name, e, flush=True)
            time.sleep(5)
            continue
        if is_valid(part, item):
            part.rename(path)
            print("ok", path.name, flush=True)
            return
        print("retry", path.name, "is not the file of the catalog", flush=True)
    raise SystemExit(f"Can't download {url}")


def fetch(args):
    with ThreadPoolExecutor(args.jobs) as pool:
        tasks = []
        for kind, version, ext, items, catalog in select(args.countries):
            folder = args.dir / kind / version
            folder.mkdir(parents=True, exist_ok=True)
            shutil.copy(catalog, folder)
            for item in items:
                name = item["id"] + ext
                url = f"{CDN}/{kind}/{version}/{urllib.parse.quote(name)}"
                tasks.append(pool.submit(fetch_file, url, folder / name, item))
        for task in tasks:
            task.result()
    print("done", len(tasks), "files in", args.dir)


class Drive:
    def __init__(self, key_path, drive_id):
        self.key = json.loads(Path(key_path).read_text())
        self.id = drive_id
        self.token, self.expires = None, 0

    def _sign(self, data):
        # The private key goes to openssl by stdin and is never written to the disk.
        with tempfile.NamedTemporaryFile() as f:
            f.write(data)
            f.flush()
            command = ["openssl", "dgst", "-sha256", "-sign", "/dev/stdin", f.name]
            return subprocess.run(
                command, input=self.key["private_key"].encode(), capture_output=True, check=True
            ).stdout

    def _authorize(self):
        if time.time() < self.expires:
            return self.token

        def encode(data):
            return base64.urlsafe_b64encode(data).rstrip(b"=")

        now = int(time.time())
        claims = {
            "iss": self.key["client_email"],
            "scope": "https://www.googleapis.com/auth/drive",
            "aud": self.key["token_uri"],
            "iat": now,
            "exp": now + 3600,
        }
        unsigned = encode(b'{"alg":"RS256","typ":"JWT"}') + b"." + encode(json.dumps(claims).encode())
        assertion = (unsigned + b"." + encode(self._sign(unsigned))).decode()
        form = {"grant_type": "urn:ietf:params:oauth:grant-type:jwt-bearer", "assertion": assertion}
        with urllib.request.urlopen(self.key["token_uri"], urllib.parse.urlencode(form).encode(), timeout=60) as r:
            self.token, self.expires = json.load(r)["access_token"], now + 3000
        return self.token

    def request(self, url, data=None, headers=None, method=None):
        headers = {"Authorization": "Bearer " + self._authorize(), **(headers or {})}
        return urllib.request.urlopen(urllib.request.Request(url, data, headers, method=method), timeout=600)

    def children(self, parent):
        params = {
            "q": f"'{parent}' in parents and trashed=false",
            "corpora": "drive",
            "driveId": self.id,
            "includeItemsFromAllDrives": "true",
            "supportsAllDrives": "true",
            "pageSize": 1000,
            "fields": "nextPageToken,files(id,name,mimeType,sha1Checksum)",
        }
        files = {}
        while True:
            page = json.load(self.request(f"{API}/files?{urllib.parse.urlencode(params)}"))
            files.update((f["name"], f) for f in page["files"])
            if "nextPageToken" not in page:
                return files
            params["pageToken"] = page["nextPageToken"]

    def folder(self, parent, name):
        found = self.children(parent).get(name)
        if found and found["mimeType"] == FOLDER_TYPE:
            return found["id"]
        body = json.dumps({"name": name, "mimeType": FOLDER_TYPE, "parents": [parent]}).encode()
        headers = {"Content-Type": "application/json"}
        return json.load(self.request(f"{API}/files?supportsAllDrives=true", body, headers, "POST"))["id"]

    def upload(self, path, parent):
        size = path.stat().st_size
        body = json.dumps({"name": path.name, "parents": [parent]}).encode()
        headers = {"Content-Type": "application/json; charset=UTF-8", "X-Upload-Content-Length": str(size)}
        url = f"{UPLOAD_API}?uploadType=resumable&supportsAllDrives=true&fields=sha1Checksum"
        session = self.request(url, body, headers, "POST").headers["Location"]
        with open(path, "rb") as f:
            offset = 0
            while True:
                f.seek(offset)
                data = f.read(UPLOAD_CHUNK)
                headers = {"Content-Range": f"bytes {offset}-{offset + len(data) - 1}/{size}"}
                try:
                    return json.load(self.request(session, data, headers, "PUT"))["sha1Checksum"]
                except urllib.error.HTTPError as e:
                    if e.code != 308:  # "Resume Incomplete": the chunk is taken, more are expected.
                        raise
                    received = e.headers.get("Range")
                    offset = int(received.rsplit("-", 1)[1]) + 1 if received else 0


def upload(args):
    drive = Drive(args.key, args.drive)
    for folder in sorted(p for kind in ("maps", "terrain") for p in (args.dir / kind).glob("*") if p.is_dir()):
        parent = drive.folder(drive.folder(drive.id, folder.parent.name), folder.name)
        present = drive.children(parent)
        for path in sorted(p for p in folder.iterdir() if p.suffix in (".mwm", ".twm", ".json")):
            sha1 = digest(path, hashlib.sha1()).hexdigest()
            if path.name in present:
                if present[path.name].get("sha1Checksum") != sha1:
                    raise SystemExit(f"Another {folder.name}/{path.name} is on the drive, use a new version")
                continue
            if drive.upload(path, parent) != sha1:
                raise SystemExit(f"{path.name} is damaged on the drive")
            print("ok", folder.name, path.name, flush=True)
    print("done")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--dir", type=Path, default=REPO / "own_maps/ready", help="default: own_maps/ready")
    commands = parser.add_subparsers(required=True)
    p = commands.add_parser("fetch", help="download the ready maps of countries and the terrain under them")
    p.add_argument("countries", nargs="+", help="ids of data/countries.json, groups too")
    p.add_argument("--jobs", type=int, default=4)
    p.set_defaults(run=fetch)
    p = commands.add_parser("upload", help="upload what the drive does not have yet")
    p.add_argument("--key", required=True, help="path to the key of a service account")
    p.add_argument("--drive", required=True, help="id of the shared drive")
    p.set_defaults(run=upload)
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()
