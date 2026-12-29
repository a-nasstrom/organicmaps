#!/usr/bin/env python3
"""Draws an atlas of map symbols for each look from data/styles/map_icons, see README.md there.

All icons of the map styles make one family: a glyph in a circle colored by what the place is for. Their names are the
ones of data/styles/default, so the styles need no changes."""

import argparse
import csv
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

STYLES = Path("styles")
ICONS = STYLES / "map_icons"
# Cities have their own metro logos, and the points of a route are not places.
AS_IS = re.compile(r"subway|light_?rail|route-")

CIRCLE_SIZE = 18
# Icons without a circle are as small as the ones of data/styles/default.
SMALL_SIZE = 12
SMALL_SIZES = {"peak-xs": 7, "peak-s": 11, "volcano-s": 10, "volcano-active-s": 10}
GLYPH_IN_CIRCLE = 0.61
HALO = 0.9
QUIET_OPACITY = {"light": 0.7, "dark": 0.8, "neon": 0.7, "roadster": 0.7}

# The folder of data/styles/default, what is under a small glyph, the column of colors.csv for small glyphs, and whether
# the circles are dark with a rim, as in the neon looks.
LOOKS = {
    "light": ("light", "#FFFFFF", "circle", False),
    "dark": ("dark", "#14181C", "roadster", False),
    "neon": ("dark", "#07132F", "neon", True),
    "roadster": ("dark", "#210A07", "roadster", True),
}
# The only glyphs of the lists: white, colored by the code.
LISTS = "lists"


def read_rows(data, name, key):
    with open(data / ICONS / name, newline="") as f:
        return {row[key]: row for row in csv.DictReader(f)}


def style_icons(data, patterns):
    names = set()
    for pattern in patterns:
        for path in (data / STYLES).glob(pattern):
            text = re.sub(r"/\*.*?\*/", "", path.read_text(), flags=re.S)
            names.update(re.findall(r"icon-image:\s*([\w-]+)\.svg", text))
    return names


def draw(data, glyph, x, y, size, ink, hole, stroke=0):
    """A glyph is white, or without a color; what is black in it shows the circle."""
    svg = (data / ICONS / "glyphs" / f"{glyph}.svg").read_text()
    left, top, width, height = map(float, re.search(r'viewBox="([^"]+)"', svg)[1].split())
    body = re.search(r"<svg[^>]*>(.*)</svg>", svg, re.S)[1].replace("#fff", ink).replace("#000", hole)
    scale = size / max(width, height)
    line = f'stroke="{ink}" stroke-width="{2 * stroke / scale:.3f}" stroke-linejoin="round" ' if stroke else ""
    return (
        f'<g fill="{ink}" {line}transform="translate({x - width * scale / 2:.3f} {y - height * scale / 2:.3f}) '
        f'scale({scale:.4f}) translate({-left:g} {-top:g})">{body}</g>'
    )


def circle_icon(data, look, colors, group, glyph, size):
    _, _, column, is_dark = LOOKS[look]
    r = size / 2
    if is_dark:
        ink, fill = colors[group][column], colors["surface"][column]
        edge, opacity = ink, 1
    else:
        ink, fill = "#FFFFFF", colors[group]["circle"]
        edge, opacity = ink, 0.85
    width = r * (0.11 if is_dark else 0.07)
    return (
        f'<circle cx="{r}" cy="{r}" r="{r - width / 2:.3f}" fill="{fill}"/>'
        + draw(data, glyph, r, r, size * GLYPH_IN_CIRCLE, ink, fill)
        + f'<circle cx="{r}" cy="{r}" r="{r - width / 2:.3f}" fill="none" stroke="{edge}" stroke-opacity="{opacity}" '
        f'stroke-width="{width:.3f}"/>'
    )


def small_icon(data, look, colors, group, glyph, size):
    _, halo, column, _ = LOOKS[look]
    glyph_size = size - 2 * HALO
    c = size / 2
    return f'<g opacity="0.85">{draw(data, glyph, c, c, glyph_size, halo, halo, HALO)}</g>' + draw(
        data, glyph, c, c, glyph_size, colors[group][column], halo
    )


def default_svg(data, look, name):
    return (data / STYLES / "default" / LOOKS[look][0] / "symbols" / f"{name}.svg").read_text()


def wrap_svg(size, body):
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 {size} {size}">{body}</svg>'


def make_svg(data, look, colors, name, rows):
    if AS_IS.match(name):
        return default_svg(data, look, name)
    base, kind = re.fullmatch(r"(.*)-(xs|s|m|l)", name).groups() if name != "zero-icon" else (name, "m")
    if base not in rows:
        sys.exit(f"No row for {name} in {ICONS}/icons.csv")
    row = rows[base]
    group = row["group"]
    if group == "as-is":
        return default_svg(data, look, name)
    if group == "quiet":
        svg = default_svg(data, look, name)
        head = re.search(r"<svg[^>]*>", svg)
        return f'{svg[: head.end()]}<g opacity="{QUIET_OPACITY[look]}">{svg[head.end() :].replace("</svg>", "</g></svg>")}'
    if kind == "m":
        size = int(row["size"] or CIRCLE_SIZE)
        body = circle_icon(data, look, colors, group, row["glyph"], size)
    else:
        size = SMALL_SIZES.get(name, SMALL_SIZE)
        body = small_icon(data, look, colors, group, row["small_glyph"] or row["glyph"], size)
    return wrap_svg(size, body)


def pack_png(path):
    """As optipng does in generate_symbols.sh: rows without filters are a third smaller."""
    png = path.read_bytes()
    chunks, pos = [], 8
    while pos < len(png):
        (size,) = struct.unpack(">I", png[pos : pos + 4])
        chunks.append((png[pos + 4 : pos + 8], png[pos + 8 : pos + 8 + size]))
        pos += size + 12
    header = chunks[0][1]
    width, height, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", header)
    assert (depth, color, interlace) == (8, 6, 0), "Not a plain RGBA picture"
    rows = zlib.decompress(b"".join(data for kind, data in chunks if kind == b"IDAT"))
    stride = width * 4
    result, up = bytearray(), bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        kind, row = rows[start], bytearray(rows[start + 1 : start + 1 + stride])
        for i in range(stride) if kind else ():
            left, corner = (row[i - 4], up[i - 4]) if i >= 4 else (0, 0)
            if kind == 1:
                row[i] = (row[i] + left) & 255
            elif kind == 2:
                row[i] = (row[i] + up[i]) & 255
            elif kind == 3:
                row[i] = (row[i] + (left + up[i]) // 2) & 255
            else:
                guess = left + up[i] - corner
                nearest = min((left, up[i], corner), key=lambda value: abs(guess - value))
                row[i] = (row[i] + nearest) & 255
        result += b"\0" + row
        up = row
    with path.open("wb") as f:
        f.write(png[:8])
        for kind, data in ((b"IHDR", header), (b"IDAT", zlib.compress(result, 9)), (b"IEND", b"")):
            f.write(struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data)))


def write_atlas(skin_generator, out, pixels, svgs):
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for name, svg in svgs.items():
            (Path(tmp) / f"{name}.svg").write_text(svg)
        subprocess.run(
            [
                skin_generator,
                f"--symbolWidth={pixels}",
                f"--symbolHeight={pixels}",
                f"--symbolsDir={tmp}",
                f"--skinName={out}/basic",
                "--skinSuffix=",
            ],
            check=True,
        )
    pack_png(out / "symbols.png")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path, help="the data folder")
    parser.add_argument("skin_generator", type=Path, help="skin_generator_tool")
    parser.add_argument("out", type=Path, help="gets <look>/symbols.png and symbols.xml")
    parser.add_argument("--looks", nargs="+", choices=LOOKS, required=True)
    parser.add_argument("--pixels", type=int, required=True, help="width of an 18 units wide symbol, 36 for xhdpi")
    parser.add_argument("--styles", nargs="+", required=True, help="patterns of the .mapcss files in data/styles")
    parser.add_argument("--extra", nargs="*", default=[], help="symbols that no style has, drawn by the code")
    parser.add_argument("--lists", nargs="*", default=[], help=f"icons whose white glyphs go to {LISTS}/")
    parser.add_argument("--list-pixels", type=int, default=64, help="width of a glyph of --lists")
    args = parser.parse_args()

    rows = read_rows(args.data, "icons.csv", "icon")
    colors = read_rows(args.data, "colors.csv", "group")
    names = sorted(style_icons(args.data, args.styles).union(args.extra))

    for look in args.looks:
        svgs = {name: make_svg(args.data, look, colors, name, rows) for name in names}
        write_atlas(args.skin_generator, args.out / look, args.pixels, svgs)
    if args.lists:
        size = CIRCLE_SIZE
        svgs = {
            name: wrap_svg(size, draw(args.data, rows[name]["glyph"], size / 2, size / 2, size, "#FFFFFF", "#000000"))
            for name in args.lists
        }
        write_atlas(args.skin_generator, args.out / LISTS, args.list_pixels, svgs)


if __name__ == "__main__":
    main()
