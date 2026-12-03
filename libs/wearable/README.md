# wearable

Application facade for watches: local maps, viewport to tiles, tile rendering and caching, and
later routing. The API that watch bridges (ObjC++ on watchOS, JNI on Wear OS) call.

Depends on `cpu_render`, `indexer`, `platform` and lower layers. Never on `map` or `drape`.

See [docs/WEARABLES.md](../../docs/WEARABLES.md).
