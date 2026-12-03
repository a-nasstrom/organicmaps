# cpu_render

CPU map renderer for devices without a usable GPU API, first of all watches.

Turns the features of one tile (from `indexer`, styled by `drules`) into a `DisplayList`: plain
data that each platform rasterizes with its own backend. Never depends on `drape`,
`drape_frontend`, `shaders` or `map`.

- `display_list.hpp`: the output contract for all platforms.
- `canvas.hpp`: backend interface for C++/ObjC++ backends and the text measurer.

See [docs/WEARABLES.md](../../docs/WEARABLES.md).
