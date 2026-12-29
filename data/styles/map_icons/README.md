# Map icons, one family

A glyph in a circle colored by what the place is for, for every icon of the map styles. For now only the watch apps
draw them, the phone apps have `data/styles/default/*/symbols`.

- `colors.csv`: the colors of the groups, the glyph's and the rim's in the dark circles (`surface`) of `neon` and
  `roadster`. `libs/wearable/list_icons.cpp` has the same, a test compares them.
- `icons.csv`: a line for each icon of the styles, without its `-m`, `-s` or `-xs`, and for those only lists have.
  - `group`: the color of its circle, of `colors.csv`. `quiet` is the icon of
    `data/styles/default` a bit translucent, for gates, barriers and masts; `as-is` is that icon unchanged.
  - `glyph`: a file of `glyphs/`.
  - `size`: of the circle, 18 points if empty.
  - `small_glyph`: for the small icons without a circle, if not the same.
- `glyphs/`: white is drawn in the color of the look, black shows the circle under it.

Metro logos and the points of a route are taken from `data/styles/default/*/symbols`.

`tools/python/map_icons.py` draws an atlas for each look asked for (`light`, `dark`, `neon`, `roadster`), of any density
and of the icons of any styles. It stops at an icon without a line here. With `--lists` it also draws the
glyphs named, white and without circles, for the lists of an app.

After a change run `tools/unix/generate_watch_symbols.sh`, the call for the watches: it writes `data/symbols_watch`.
Commit its result separately, as `[styles] Regenerated`.

Which icon a place has is told by the map styles, for the outdoors styles of the watches also by
`data/styles/outdoors/include/watch_icons.mapcss`.

## Where the glyphs are from

| Files | Set | Version | License |
|---|---|---|---|
| `maki-*` | [Maki](https://github.com/mapbox/maki) | 8.2.0 | CC0 1.0 |
| `temaki-*` | [Temaki](https://github.com/rapideditor/temaki) | 5.13.0 | CC0 1.0 |
| `pinhead-*` | [Pinhead](https://pinhead.ink) | 16.26.0 | CC0 1.0 |
| `om-*` | Organic Maps, `data/styles/default/light/symbols`; `om-wifi` drawn anew | | as the project |

The names after the prefix are the sets' own, with dashes.
