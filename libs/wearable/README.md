# wearable

Application facade for watches: local maps, viewport to tiles, tile rendering, the label cache and
label placement per frame, later routing. The API that watch bridges (ObjC++ on watchOS, JNI on
Wear OS) call.

Depends on `cpu_render`, `indexer`, `platform` and lower layers. Never on `map` or `drape`.

- `wearable_framework.*`: `WearableFramework`.
- `wearable_tests/`: unit tests.
- `watch_core_bench/`: feasibility benchmark of the core on watchOS.

See [docs/WEARABLES.md](../../docs/WEARABLES.md).
