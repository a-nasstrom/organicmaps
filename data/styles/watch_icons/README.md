# Map icons of the watch apps

One family for all map styles of Organic Maps for Apple Watch and Wear OS: a glyph in a circle colored by what the
place is for. The phone apps do not use them.

- `icons.csv`: a line for each icon of the styles, without its `-m`, `-s` or `-xs`.
  - `group`: the color of its circle, see `COLORS` in `tools/python/watch_symbols.py`. `quiet` is the phone's icon a bit
    translucent, for gates, barriers and masts; `phone` is the phone's icon as it is.
  - `glyph`: a file of `glyphs/`.
  - `size`: of the circle, 18 points if empty.
  - `small_glyph`: for the small icons without a circle, if not the same.
- `glyphs/`: white is drawn in the color of the look, black shows the circle under it.

Metro logos and the finish of a route are taken from `data/styles/default/*/symbols`.

After a change run `tools/unix/generate_watch_symbols.sh`: it writes `data/symbols_watch/<look>/symbols.{png,xml}` and
stops at an icon of a style without a line here. Commit its result separately, as `[styles] Regenerated`.

Which icon a place has is told by the map styles, for the outdoors styles of the watches also by
`data/styles/outdoors/include/watch_icons.mapcss`.

## Where the glyphs are from

| Files | Set | Version | License |
|---|---|---|---|
| `maki-*` | [Maki](https://github.com/mapbox/maki) | 8.2.0 | CC0 1.0 |
| `temaki-*` | [Temaki](https://github.com/rapideditor/temaki) | 5.13.0 | CC0 1.0 |
| `pinhead-*` | [Pinhead](https://pinhead.ink) | 16.26.0 | CC0 1.0 |
| `phone-*` | the phone's icons, `data/styles/default/light/symbols` | | as the project |

The names after the prefix are the sets' own, with dashes.
