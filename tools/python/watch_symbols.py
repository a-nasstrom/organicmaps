#!/usr/bin/env python3
"""Draws the map symbols of the watch apps (data/symbols_watch) from data/styles/watch_icons, see README.md there.

All icons of the map styles make one family: a glyph in a circle colored by what the place is for. Their names are the
phone's, so the styles need no changes."""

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
ICONS = STYLES / "watch_icons"
# The styles that the watches draw.
MAPCSS = [
    "default/include/*.mapcss",
    "outdoors/include/*.mapcss",
    "outdoors/watch_*/*.mapcss",
    "outdoors/neon/*.mapcss",
    "outdoors/roadster/*.mapcss",
]
# Drawn by libs/wearable itself.
CODE_SYMBOLS = ["route-point-finish"]
# Cities have their own metro logos, and a finish is the phone's.
PHONE_SYMBOLS = re.compile(r"subway|light_?rail|route-")
# Icons are for 2x screens: skin_generator_tool draws an 18 units wide symbol with that many pixels.
SYMBOL_PIXELS = 36

CIRCLE_SIZE = 18
# Icons without a circle are as small as the phone's.
SMALL_SIZE = 12
SMALL_SIZES = {"peak-xs": 7, "peak-s": 11, "volcano-s": 10, "volcano-active-s": 10}
GLYPH_IN_CIRCLE = 0.61
HALO = 0.9
QUIET_OPACITY = {"light": 0.7, "dark": 0.8, "neon": 0.7, "roadster": 0.7}

COLORS = {
    "water": "#0B9CC0",
    "nature": "#2F8F4E",
    "stay": "#7B52C7",
    "food": "#DB7C1F",
    "move": "#2B6BD1",
    "sight": "#9A6237",
    "serv": "#5C6F86",
    "med": "#D13A3A",
}
NEON_COLORS = {
    "water": "#45D0F5",
    "nature": "#5BDB8C",
    "stay": "#B99AFF",
    "food": "#FFB454",
    "move": "#7FB0FF",
    "sight": "#E3B184",
    "serv": "#B4C6DE",
    "med": "#FF7A7A",
}
ROADSTER_COLORS = {
    "water": "#62C6DE",
    "nature": "#7CC98A",
    "stay": "#C3A0EA",
    "food": "#FFB454",
    "move": "#8FB2F0",
    "sight": "#E6B48C",
    "serv": "#C9C2C0",
    "med": "#FF8078",
}
# The phone's folder, what is under a small glyph, the colors of small glyphs, and the circle of the neon looks.
LOOKS = {
    "light": ("light", "#FFFFFF", COLORS, None),
    "dark": ("dark", "#14181C", ROADSTER_COLORS, None),
    "neon": ("dark", "#07132F", NEON_COLORS, "#07132F"),
    "roadster": ("dark", "#210A07", ROADSTER_COLORS, "#210A07"),
}


def style_icons(data):
    names = set(CODE_SYMBOLS)
    for pattern in MAPCSS:
        for path in (data / STYLES).glob(pattern):
            text = re.sub(r"/\*.*?\*/", "", path.read_text(), flags=re.S)
            names.update(re.findall(r"icon-image:\s*([\w-]+)\.svg", text))
    return sorted(names)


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


def circle_icon(data, look, group, glyph, size):
    _, _, _, surface = LOOKS[look]
    r = size / 2
    if surface:
        ink, fill = LOOKS[look][2][group], surface
        edge, opacity = ink, 1
    else:
        ink, fill = "#FFFFFF", COLORS[group]
        edge, opacity = ink, 0.85
    width = r * (0.11 if surface else 0.07)
    return (
        f'<circle cx="{r}" cy="{r}" r="{r - width / 2:.3f}" fill="{fill}"/>'
        + draw(data, glyph, r, r, size * GLYPH_IN_CIRCLE, ink, fill)
        + f'<circle cx="{r}" cy="{r}" r="{r - width / 2:.3f}" fill="none" stroke="{edge}" stroke-opacity="{opacity}" '
        f'stroke-width="{width:.3f}"/>'
    )


def small_icon(data, look, group, glyph, size):
    _, halo, colors, _ = LOOKS[look]
    glyph_size = size - 2 * HALO
    c = size / 2
    return f'<g opacity="0.85">{draw(data, glyph, c, c, glyph_size, halo, halo, HALO)}</g>' + draw(
        data, glyph, c, c, glyph_size, colors[group], halo
    )


def phone_svg(data, look, name):
    return (data / STYLES / "default" / LOOKS[look][0] / "symbols" / f"{name}.svg").read_text()


def make_svg(data, look, name, rows):
    if PHONE_SYMBOLS.match(name):
        return phone_svg(data, look, name)
    base, kind = re.fullmatch(r"(.*)-(xs|s|m|l)", name).groups() if name != "zero-icon" else (name, "m")
    if base not in rows:
        sys.exit(f"No row for {name} in {ICONS}/icons.csv")
    row = rows[base]
    group = row["group"]
    if group == "phone":
        return phone_svg(data, look, name)
    if group == "quiet":
        svg = phone_svg(data, look, name)
        head = re.search(r"<svg[^>]*>", svg)
        return f'{svg[: head.end()]}<g opacity="{QUIET_OPACITY[look]}">{svg[head.end() :].replace("</svg>", "</g></svg>")}'
    if kind == "m":
        size = int(row["size"] or CIRCLE_SIZE)
        body = circle_icon(data, look, group, row["glyph"], size)
    else:
        size = SMALL_SIZES.get(name, SMALL_SIZE)
        body = small_icon(data, look, group, row["small_glyph"] or row["glyph"], size)
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 {size} {size}">{body}</svg>'


def pack_png(path):
    """As optipng does with the phone's symbols: rows without filters are a third smaller."""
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path, help="the data folder")
    parser.add_argument("skin_generator", type=Path, help="skin_generator_tool")
    args = parser.parse_args()

    with open(args.data / ICONS / "icons.csv", newline="") as f:
        rows = {row["icon"]: row for row in csv.DictReader(f)}
    names = style_icons(args.data)

    for look in LOOKS:
        out = args.data / "symbols_watch" / look
        out.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory() as tmp:
            for name in names:
                (Path(tmp) / f"{name}.svg").write_text(make_svg(args.data, look, name, rows))
            subprocess.run(
                [
                    args.skin_generator,
                    f"--symbolWidth={SYMBOL_PIXELS}",
                    f"--symbolHeight={SYMBOL_PIXELS}",
                    f"--symbolsDir={tmp}",
                    f"--skinName={out}/basic",
                    "--skinSuffix=",
                ],
                check=True,
            )
        pack_png(out / "symbols.png")


if __name__ == "__main__":
    main()
