#!/usr/bin/env python3
"""Builds the sea of the whole planet with coastline_generator_tool, for the coastline stage of maps_generator.

  build_coasts.py --tool build/coastline_generator_tool --output own_maps/build/coasts coastlines-split-4326.zip
  build_coasts.py ... --key service_account.json https://drive.google.com/file/d/ID/view

The archive is https://osmdata.openstreetmap.de/download/coastlines-split-4326.zip (ODbL), a new one every day. From
Google Drive it is read as a stream, nothing is saved. Set PLANET_COASTS_URL of map_generator.ini to file://<output>.
"""

import argparse
import io
import json
import re
import subprocess
import zipfile
from collections import deque
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from mirror_maps import API, BLOCK, REPO, Drive


class DriveFile(io.RawIOBase):
    """A file of Google Drive to read from any place, a few parts are asked for ahead."""

    PART = 8 * BLOCK
    AHEAD = 4

    def __init__(self, drive, file_id):
        self.drive = drive
        self.url = f"{API}/files/{file_id}?supportsAllDrives=true"
        self.size = int(json.load(drive.request(self.url + "&fields=size"))["size"])
        self.position = 0
        self.pool = ThreadPoolExecutor(self.AHEAD)
        self.parts = deque()

    def _load(self, index):
        begin = index * self.PART
        end = min(begin + self.PART, self.size)
        for attempt in range(3):
            try:
                data = self.drive.request(self.url + "&alt=media", headers={"Range": f"bytes={begin}-{end - 1}"}).read()
                if len(data) == end - begin:
                    return data
            except OSError:
                if attempt == 2:
                    raise
        raise OSError(f"Can't read bytes {begin}-{end}")

    def readable(self):
        return True

    def seekable(self):
        return True

    def tell(self):
        return self.position

    def seek(self, offset, whence=io.SEEK_SET):
        self.position = offset + {io.SEEK_SET: 0, io.SEEK_CUR: self.position, io.SEEK_END: self.size}[whence]
        return self.position

    def readinto(self, buffer):
        if self.position >= self.size:
            return 0
        index = self.position // self.PART
        while self.parts and self.parts[0][0] != index:
            self.parts.popleft()
        while len(self.parts) < self.AHEAD:
            following = self.parts[-1][0] + 1 if self.parts else index
            if following * self.PART >= self.size:
                break
            self.parts.append((following, self.pool.submit(self._load, following)))
        data = self.parts[0][1].result()
        begin = self.position - index * self.PART
        count = min(len(buffer), len(data) - begin)
        buffer[:count] = data[begin : begin + count]
        self.position += count
        return count


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("archive", help="a path or a link to a file of Google Drive")
    parser.add_argument("--key", help="path to the key of a service account, for Google Drive")
    parser.add_argument("--tool", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    link = re.match(r"https://drive\.google\.com/file/d/([\w-]+)", args.archive)
    if link and not args.key:
        parser.error("--key is needed for Google Drive")
    source = io.BufferedReader(DriveFile(Drive(args.key, None), link[1]), BLOCK) if link else args.archive

    args.output.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(source) as archive:
        name = next(n for n in archive.namelist() if n.endswith(".shp"))
        command = [args.tool, f"--resources={REPO / 'data'}", f"--output={args.output}"]
        tool = subprocess.Popen(command, stdin=subprocess.PIPE)
        try:
            with archive.open(name) as shapes, tool.stdin:
                while data := shapes.read(BLOCK):
                    tool.stdin.write(data)
        except BrokenPipeError:
            pass  # The tool says what is wrong.
        if tool.wait() != 0:
            raise SystemExit("The sea is not built")


if __name__ == "__main__":
    main()
