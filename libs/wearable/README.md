# wearable

Application facade for watches: local maps, viewport to tiles, tile rendering, the label cache and
label placement per frame, the route, tracks and bookmarks, routing and guidance. The API that watch
bridges (ObjC++ on watchOS, JNI on Wear OS) call.

Depends on `cpu_render`, `routing`, `storage` (country borders and tree, the terrain grid only),
`terrain`, `indexer`, `platform` and lower layers. Never on `map` or `drape`.

- `wearable_framework.*`: `WearableFramework`, with the phone's map settings and the place under a tap.
- `user_layer.*`: the route, tracks and bookmarks projected to a frame.
- `route_builder.*`: routes on the watch with `routing::IndexRouter`, along tracks and trails with
  `routing::TrackRouter`, trails of the map data.
- `route_follower.*`: guidance along a route or a track, through its stops, with turn notices for
  haptics.
- `elevation_profile.*`: the elevation chart of a route or a trail with its ascent and descent.
- `maps_catalog.*`: maps the watch downloads by itself: countries tree, names, hashes, servers, and
  the terrain blocks of each map (`twm_grid.json`).
- `wearable_tests/`: unit tests.
- `watch_core_bench/`: feasibility benchmark of the core on watchOS.

See [docs/WEARABLES.md](../../docs/WEARABLES.md).
