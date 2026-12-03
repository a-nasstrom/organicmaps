# cpu_render

CPU map renderer for devices without a usable GPU API, first of all watches.

Turns the features of one tile (from `indexer`, styled by `drules`) into a `DisplayList`: plain
data that each platform rasterizes with its own backend. Never depends on `drape`, `shaders` or `map`.
It still compiles `drape_frontend/stylist.cpp` until the stylist moves to `indexer` (seam 1 in
[docs/WEARABLES.md](../../docs/WEARABLES.md)).

- `display_list.hpp`: the output contract for all platforms: areas and lines in draw order, plus label
  and icon candidates (`Overlay`).
- `tile_renderer.*`: features of an XYZ tile to a `DisplayList`, following drape's rules for colors,
  widths, depth order and which features to skip, and hiking and cycling routes over their roads.
- `overlay_placer.*`: places the label and icon candidates of all visible tiles in screen space, most
  important first, without overlaps. Text sizes come from the platform's `TextMeasurer`; icon sizes
  from `SymbolAtlas` (`symbols.xml`).
- `cpu_render_tests/`: unit tests, also run in the watch simulator by
  `iphone/Watch/scripts/run_core_tests.sh`.
