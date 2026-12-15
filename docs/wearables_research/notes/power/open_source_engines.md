# Performance and efficiency techniques in open-source map engines, applied to a CPU-rendered offline vector map on a watch

Scope: mapsforge/VTM, MapLibre Native, Tangram ES, libosmscout, Navit, Organic Maps drape, BRouter, and watch map apps (Bangle.js; Pebble and Wear OS searched, nothing found). Code constants were read from the projects' current master/main branches on 2026-12-08. Organic Maps constants were read from the local checkout (branch `wearables-spike-watchos`). Its upstream URLs are given in the `organicmaps/organicmaps` master layout, where the libraries sit under `libs/`.

## 1. mapsforge / VTM: tile pipeline, tile caches, label layer, simplification

### Takeaway
mapsforge (classic, CPU/Canvas) renders raster tiles into a small screen-sized LRU memory cache, with an optional file cache behind it. Since the LabelLayer redesign, labels are no longer baked into tiles. A background thread lays them out again only when the visible tile set changes, then draws them straight onto the canvas. VTM (its OpenGL successor) does label placement on a worker thread, debounced by 100 ms after a position change. Both patterns carry over directly to a watch CPU renderer: cache raster tiles without labels, and run label layout off the main thread, debounced and only on tile-set change.

### Cited Findings
- **Memory tile cache sizing (mapsforge Android).** `AndroidUtil.getMinimumCacheSize` returns `Math.max(4, screenRatio * (2 + (height / tileSize)) * (2 + (width / tileSize)))`. That is one spare row and column on each side of the viewport, with an overdraw factor applied to the view dimension first. — [AndroidUtil.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map-android/src/main/java/org/mapsforge/map/android/util/AndroidUtil.java)
- **Two-level cache.** `createTileCache` always builds an `InMemoryTileCache` (first level). It wraps it in a `TwoLevelTileCache` with a `FileSystemTileCache` second level only when a writable cache directory exists. The file cache can be `persistent` or not; compatibility overloads default to non-persistent. — [AndroidUtil.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map-android/src/main/java/org/mapsforge/map/android/util/AndroidUtil.java)
- **File cache budget.** The estimated file size per tile is `4 * tileSize * tileSize` bytes, which is deliberately pessimistic; a code comment says the real average is "probably 50K compressed". `maxCacheFiles = 2000` ("arbitrary, probably too high"). The file cache is disabled when it could not hold at least the memory cache. — [AndroidUtil.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map-android/src/main/java/org/mapsforge/map/android/util/AndroidUtil.java)
- **Transparent layers cost memory.** `createTileRendererLayer` documents `hasAlpha` as "if the layer is transparent (more memory)" and `cacheLabels` as "should usually be false". — [AndroidUtil.java](https://github.com/mapsforge/mapsforge/blob/master/mapsforge-map-android/src/main/java/org/mapsforge/map/android/util/AndroidUtil.java)
- **Why the LabelLayer exists.** Labels drawn into tiles caused problems with rotation, clipping at tile edges, road names overwriting each other, and missing priority. In the redesign, TileRendererLayer draws ways and areas only, and LabelLayer draws labels and icons "directly onto the canvas". Clipping at tile boundaries disappeared, and so did the accounting for dependencies between tiles. — [mapsforge LabelLayer.md (Debian copy, 0.20.0)](https://sources.debian.org/src/mapsforge/0.20.0-2/docs/LabelLayer.md)
- **TileBasedLabelStore.** An LRU cache of label items keyed by tile, filled by the DatabaseRenderer as a by-product of tile rendering. A LayoutCalculator thread recomputes the layout only when the visible tile set changes, then asks the LabelLayer to redraw. Labels are redrawn (blitted) on every map redraw but not re-laid out. Rotation would force a re-layout on every rotation change. — [LabelLayer.md](https://sources.debian.org/src/mapsforge/0.20.0-2/docs/LabelLayer.md)
- **Known costs, as the doc notes.** Layout is expensive, which is why it runs off the UI thread. Label retrieval goes tile by tile, and every item passes through the render theme, which is costly. Keeping label data for all visible tiles can cause out-of-memory errors. A proposed speedup treats each label as a circle of its maximum radius so overlap tests get cheaper. — [LabelLayer.md](https://sources.debian.org/src/mapsforge/0.20.0-2/docs/LabelLayer.md)
- **Downside.** Labels computed live are not part of cached images. That makes the LabelLayer unsuitable when labels must be baked into tiles (atlas or offline rendering). — [mapsforge-dev thread](https://groups.google.com/g/mapsforge-dev/c/UA3EHDx9yDw)
- **VTM debounced label placement.** `LabelLayer` has `MAX_RELABEL_DELAY = 100` ms. On `Map.POSITION_EVENT`, it calls `mWorker.submit(MAX_RELABEL_DELAY)`, a coalescing `SimpleWorker`, so placement runs at most every 100 ms on a worker thread while the map moves. `CLEAR_EVENT` cancels the worker. — [vtm LabelLayer.java](https://github.com/mapsforge/vtm/blob/master/vtm/src/org/oscim/layers/tile/vector/labeling/LabelLayer.java)
- **VTM label stability.** `LabelPlacement` favours "the label that was active earlier" when resolving conflicts. It adds 10 px slack "to rather keep label and avoid flickering", and uses `MIN_CAPTION_DIST = 5` and `MIN_WAY_DIST = 3`. — [vtm LabelPlacement.java](https://github.com/mapsforge/vtm/blob/master/vtm/src/org/oscim/layers/tile/vector/labeling/LabelPlacement.java)
- **VTM tile cache.** `TileManager` holds a fixed array `mTiles = new MapTile[mCacheLimit]`. It trims the cache in batches (`CACHE_THRESHOLD = 25`, `CACHE_CLEAR_THRESHOLD = 10`) and caps pending uploads at `MAX_TILES_IN_QUEUE = 20`. — [vtm TileManager.java](https://github.com/mapsforge/vtm/blob/master/vtm/src/org/oscim/layers/tile/TileManager.java)
- **VTM simplification and label knobs.** The changelog lists MVT simplification (`Parameters.SIMPLIFICATION_TOLERANCE`, `SIMPLIFICATION_EXCEPTIONS`, 0.19.0) and additional mapsforge simplification (0.13.0, more in the unreleased version). It also lists polygon label "optimal placement" disabled by default (`Parameters.POLY_LABEL`, 0.12.0) and repeat proximity for labels with the same text (`REPEAT_PROXIMITY_SQR`, 0.26.0). Latest release: 0.31.0 (2026-10-28). — [vtm Changelog](https://github.com/mapsforge/vtm/blob/master/docs/Changelog.md)

### Inferences
- For a watch: a raster tile LRU sized to about (visible tiles + 1 ring) costs roughly 9 to 16 tiles of 256 px. At 2 bytes/px (RGB565) or 4 bytes/px (RGBA), that is about 128 to 256 KB per tile. Labels-free tiles plus a separate label overlay let tiles survive rotation and reuse across label changes.
- VTM's debounce (relabel at most every 100 ms, on a worker thread) and the "prefer the previously active label" rule are cheap ways to cut both CPU and flicker.

### Gaps
- No documented per-tile render timings for mapsforge on low-end hardware were found.
- The default VTM `cacheLimit` value passed to TileManager was not checked.

## 2. mapsforge binary .map format (small storage, cheap reads)

### Takeaway
The .map format is built for direct random access with almost no index RAM. Each zoom interval has its own sub-file with a fixed 5-byte-per-tile index, so a tile's offset is computed rather than searched. Inside a tile, coordinates are varint-encoded single or double deltas in microdegrees. Each way carries a 16-bit sub-tile bitmap so readers can skip ways outside the area they need.

### Cited Findings
- **Zoom intervals.** One sub-file per zoom interval (base, min and max zoom), each holding a tile index segment and a tile data segment. A header entry is 19 bytes per interval. — [Specification-Binary-Map-File.md](https://github.com/mapsforge/mapsforge/blob/master/docs/Specification-Binary-Map-File.md)
- **Tile index.** A fixed 5-byte entry per tile. The top bit marks "tile fully covered by water"; the remaining 39 bits are the offset. Tile coordinates are implicit (row-major), and an empty tile has the same offset as the next tile. — [spec](https://github.com/mapsforge/mapsforge/blob/master/docs/Specification-Binary-Map-File.md)
- **Encoding.** VBE-U and VBE-S varints. Coordinates are in microdegrees, relative to the tile's top-left corner. The encoder picks single-delta or double-delta per way, recorded in a flag. — [spec](https://github.com/mapsforge/mapsforge/blob/master/docs/Specification-Binary-Map-File.md)
- **Per-tile zoom table.** Each tile header holds a zoom table of POI and way counts per zoom level, so a reader can stop early at lower zooms. A first-way offset lets it skip all POIs. — [spec](https://github.com/mapsforge/mapsforge/blob/master/docs/Specification-Binary-Map-File.md)
- **Skipping ways.** Each way has a data size (to skip it) and a 16-bit bitmap of the 4×4 sub-tiles at zoom+2 it touches. Tag names are stored once per file; tags in data are implicit integer IDs. — [spec](https://github.com/mapsforge/mapsforge/blob/master/docs/Specification-Binary-Map-File.md)

### Inferences
- The water-tile bit and the sub-tile bitmap are cheap culling aids worth copying into any watch tile format: whole ocean tiles become a fill, and ways outside the area are skipped without decoding.

### Gaps
- No official size figures (MB per country) were collected for mapsforge .map files in this pass.

## 3. MapLibre Native and Tangram ES: symbol placement frequency, cross-tile index, render-on-demand

### Takeaway
MapLibre Native does not place symbols every frame. Placement is recomputed at most once per update period, 300 ms by default (the fade duration). The period shrinks while zooming out and is forced to 30 ms only in a special untilted case. Between placements it keeps the old result and animates fades. A `CrossTileSymbolIndex` gives the same label in parent and child tiles a stable ID, so it does not flicker across tile loads. Rendering is on demand: `needsRepaint` is true only while transitions are running. Tangram ES places labels every frame against a coarse 256-px grid but skips fade transitions when zoom crosses an integer level, using parent and child "proxy" tiles.

### Cited Findings
- **Placement period.** `Placement::getUpdatePeriod` returns `max(DEFAULT_TRANSITION_DURATION, transition duration) * (1 - zoomAdjustment(zoom))`. A code comment explains that even if the transition duration is under 300 ms, the engine still waits that default before trying another placement. — [placement.cpp](https://github.com/maplibre/maplibre-native/blob/main/src/mln/text/placement.cpp)
- **Default duration.** `DEFAULT_TRANSITION_DURATION = Milliseconds(300)`. — [constants.hpp](https://github.com/maplibre/maplibre-native/blob/main/include/mln/util/constants.hpp)
- **Zoom-out adjustment.** `zoomAdjustment = max(0, (placementZoom - zoom) / 1.5)`. When zooming out quickly, both fades and the interval between placements shrink so collisions are removed sooner. — [placement.cpp](https://github.com/maplibre/maplibre-native/blob/main/src/mln/text/placement.cpp)
- **Reuse between placements.** In `RenderOrchestrator`, a new `Placement` is created only if `!placementController.placementIsRecent(...)`; otherwise `setPlacementStale()` keeps the old one. `needsRepaint = hasTransitions(now)`, so repainting continues only while fades run. A 30 ms override applies in one case: the code comment says untilted views squeeze the period to coalesce bucket updates from several tiles, while tilted views place rarely for performance. — [render_orchestrator.cpp](https://github.com/maplibre/maplibre-native/blob/main/src/mln/renderer/render_orchestrator.cpp)
- **Cross-tile symbol index.** `crossTileSymbolIndex.addLayer(layer, longitude)` assigns cross-tile IDs, and placements are looked up by `symbol.getCrossTileID()`. — [render_orchestrator.cpp](https://github.com/maplibre/maplibre-native/blob/main/src/mln/renderer/render_orchestrator.cpp), [cross_tile_symbol_index.cpp](https://github.com/maplibre/maplibre-native/blob/main/src/mln/text/cross_tile_symbol_index.cpp)
- **Collision design.** The design notes describe a global collision index plus fade animation used to bring symbols in and out across tiles. — [mapbox-gl-native wiki: Collision Detection](https://github.com/mapbox/mapbox-gl-native/wiki/Collision-Detection), [Map Label Placement in Mapbox GL](https://blog.mapbox.com/map-label-placement-in-mapbox-gl-c6f843a7caaa)
- **Worker coalescing.** The MapLibre geometry tile worker queues messages that arrive while it is busy and merges them into the next work item for that tile. — [MapLibre Native design book: geometry tile worker](https://maplibre.org/maplibre-native/docs/book/design/geometry-tile-worker.html)
- **Tangram ES label pass.** `LabelManager::updateLabelSet` collects labels from visible tiles, sorts them by priority, and resizes an `ISect2D` grid to `viewport / 256` cells. It runs `handleOcclusions` and drops labels within `repeatDistance` of another in the same `repeatGroup`. On an integer zoom change it calls `skipTransitions`, which matches labels in the parent or child proxy tile so they do not fade out and in again. — [tangram-es labelManager.cpp](https://github.com/tangrams/tangram-es/blob/main/core/src/labels/labelManager.cpp)
- **Tangram ES curved labels.** Tangram ES lays out text with HarfBuzz, which is fast enough to recompute curved labels on each zoom tick. — [Mapzen: The Twists and Turns of Curved Labels](https://mapzen.com/blog/curved-labels/)
- **Tangram ES app reference.** The styluslabs "maps" app is a Tangram-ES-based offline maps app (Android, Linux, iOS) using tilemaker MBTiles. — [styluslabs/maps](https://github.com/styluslabs/maps)

### Inferences
- For a watch: run full collision placement at most every ~300 ms, or only when motion stops, and reuse the previous placement in between. Key labels by a stable cross-tile ID (for example, feature ID) so they persist across tile and zoom changes. Prefer "keep the previously visible label" for hysteresis. A coarse uniform grid (viewport / 64 to 128 px on a small screen) is enough for collision queries.
- MapLibre's 30 ms override exists to coalesce tile arrivals; a CPU watch renderer can likewise batch tile arrivals into one placement.

### Gaps
- No MapLibre Native or Tangram ES port to watchOS, Wear OS or embedded watches was found.
- MapLibre's in-memory tile cache defaults were not checked in this pass.

## 4. Organic Maps / MAPS.ME drape: overlay tree, tile-based geometry, frame suspension

### Takeaway
Drape generates per-tile geometry on a pool of 2 or 3 reader threads. All labels and icons ("overlay handles") are placed in a global `OverlayTree`, a 4-D/R-tree style spatial tree. The overlay tree is not rebuilt every frame: during motion it updates every 5, 10 or 15 frames depending on how many handles exist, and it is invalidated once on the first frame after motion stops. The render loop suspends entirely after 2 inactive frames and waits for a message. These are the same principles a watch CPU renderer needs: no work without change, and label placement rate-limited during motion and finalised once at rest.

### Cited Findings
- **Reader threads.** `GetReadingThreadsCount()` returns `Platform::CpuCores() >= 6 ? 3 : 2`; tile reading tasks are pushed to a `base::ThreadPool`. — [libs/drape_frontend/read_manager.cpp](https://github.com/organicmaps/organicmaps/blob/master/libs/drape_frontend/read_manager.cpp)
- **Adaptive overlay update period.** `kMinFrameUpdatePeriod = 5`, `kAvgFrameUpdatePeriod = 10`, `kMaxFrameUpdatePeriod = 15`, with thresholds `kMinHandlesCount = 100` and `kMaxHandlesCount = 1000`. In `OverlayTree::Frame()`, more than 1000 cached handles gives an update every 15 frames, fewer than 100 every 5, otherwise every 10. Between updates the previous placement is reused. — [libs/drape/overlay_tree.cpp](https://github.com/organicmaps/organicmaps/blob/master/libs/drape/overlay_tree.cpp)
- **Spatial tree.** `class OverlayTree : public m4::Tree<ref_ptr<OverlayHandle>, detail::OverlayTraits>`, with per-rank handle buckets reserved as `{300, 200, 50, 20}`. — [libs/drape/overlay_tree.hpp](https://github.com/organicmaps/organicmaps/blob/master/libs/drape/overlay_tree.hpp), [overlay_tree.cpp](https://github.com/organicmaps/organicmaps/blob/master/libs/drape/overlay_tree.cpp)
- **Active vs inactive frames.** `FrontendRenderer` computes `isActiveFrame` from model-view or viewport changes, animations, interpolations and dynamic textures. On the first inactive frame it calls `m_overlayTree->InvalidateOnNextFrame()`, a final full label placement after motion stops. Once `m_inactiveFramesCounter > kMaxInactiveFrames` (`kMaxInactiveFrames = 2`), it parks in `ProcessSingleMessage()` until a message arrives, so no frames are drawn while idle. — [libs/drape_frontend/frontend_renderer.cpp](https://github.com/organicmaps/organicmaps/blob/master/libs/drape_frontend/frontend_renderer.cpp), [frontend_renderer.hpp](https://github.com/organicmaps/organicmaps/blob/master/libs/drape_frontend/frontend_renderer.hpp)
- **Message budget.** While active, the frontend processes queued messages only until the frame budget runs out: `kVSyncInterval = 0.06` s for GL, `0.03` s for Metal and Vulkan. — [frontend_renderer.cpp](https://github.com/organicmaps/organicmaps/blob/master/libs/drape_frontend/frontend_renderer.cpp)
- **Displacement stability.** A comment in `overlay_handle.hpp` discusses a "displayFlag" that would keep labels stable based on browsing history. It rejects the idea because it makes displacement depend on history rather than priorities and harder to test and debug. — [libs/drape/overlay_handle.hpp](https://github.com/organicmaps/organicmaps/blob/master/libs/drape/overlay_handle.hpp)

### Inferences
- For a watch, the drape model maps to: (a) per-tile feature reading and geometry preparation on a worker; (b) a global overlay index re-run every N frames during motion, plus once at rest; (c) a hard stop of the draw loop when idle.
- OM deliberately chose priority-deterministic placement over history-based stickiness, unlike VTM and MapLibre. A watch renderer has to pick one; history-based stickiness lowers flicker but complicates testing.

### Gaps
- The drape description here comes from reading code. I found no current design doc or talk describing the overlay tree.

## 5. libosmscout and Navit: CPU rendering tricks, caching, embedded use

### Takeaway
libosmscout's own performance guide is the most directly applicable CPU-rendering checklist. It recommends mmap'd data and index caches, node simplification (fast or Douglas-Peucker) by a millimetre tolerance, dropping areas below a minimum size, and pushing style rules to higher zooms. It names labels as the most expensive step, and recommends drawing partial results after about 100 ms, tile caching with blitting from a back buffer, and showing a scaled old image during zoom and pan. Navit uses a binary tiled "binfile" (tiles as zip members) built for rendering, search and routing on embedded devices.

### Cited Findings
- **Data access.** Use mmap for data and index files. Size `AreaAreaIndexCacheSize` and `AreaNodeIndexCacheSize` to hold most of the index. `MaxAreaLevel` limits how many quadtree levels beyond the current zoom are searched. — [libosmscout: Performance optimizations](https://libosmscout.sourceforge.net/tutorials/perfopt/)
- **Geometry reduction.** `OptimizeWayNodes` and `OptimizeAreaNodes` offer "fast" (drop near-coincident nodes) and "quality" (Douglas-Peucker) modes, tuned by `OptimizeErrorToleranceMm`. `AreaMinDimensionMM` drops areas too small to see, and `LineMinWidthPixel` keeps thin lines visible. — [perfopt](https://libosmscout.sourceforge.net/tutorials/perfopt/)
- **Labels.** Label rendering (font measuring and drawing) is called the most expensive step. `LabelSpace`, `PlateLabelSpace` and `SameLabelSpace` control density. `DropNotVisiblePointLabels` should stay off when rendering tiles, because hidden labels still affect placement. — [perfopt](https://libosmscout.sourceforge.net/tutorials/perfopt/)
- **Rendering strategy.** Draw partial results after about 100 ms. Render into tiles and copy most of the map from a back buffer. During zoom and pan, scale the current image with GUI or OS magnification instead of waiting for a re-render. Favour response time over completeness. — [perfopt](https://libosmscout.sourceforge.net/tutorials/perfopt/)
- **Backends.** Cairo is the reference backend and Qt is feature complete; AGG lacks external images, patterns, plate labels and symbols. — [OSM wiki: Libosmscout](https://wiki.openstreetmap.org/wiki/Libosmscout)
- **Tile-size waste (older note).** In OSM Scout Server, a 256×256 tile request rendered a 1024×1024 area, so only 6.25% of the work was used. — [osmscout-server README (fork)](https://github.com/linecode/osmscout-server)
- **Maintainer status, 2016.** A cell-based data cache improved database access time, but rendering was "a little bit too slow on older devices". This is an old post. — [Framstag OSM diary](https://api.openstreetmap.org/user/Framstag/diary/37691)
- **Navit binfile.** A binary format "optimized for use with Navit (rendering, search, routing on embedded devices)". The world is split into tiles, each a member file in a zip; the query "order" equals tile name length minus 4. — [Navit docs: Binfile](https://navit.readthedocs.io/en/trunk/user/configuration/maps/binfile.html)

### Inferences
- "Show the scaled previous frame immediately, refine later" (libosmscout) is the CPU equivalent of rendering at lower resolution during motion. On a watch, scale or blit the cached bitmap during crown zoom and re-render crisply once the zoom settles.
- Render tiles at exactly the size you blit, to avoid the 6.25% waste seen in OSM Scout Server.

### Gaps
- No current (2022–2026) benchmarks of libosmscout or Navit rendering on low-power or automotive hardware were found.
- Navit's rendering-side caching was not researched in depth.

## 6. BRouter: .rd5 format, sizes, memory budget, use on watches

### Takeaway
BRouter stores routing data in 5°×5° `.rd5` files of roughly 10 to 255 MB each (European tiles are 125 to 255 MB). Each file is split internally into 1/32° micro-tiles (the newer format; the older used 1/80°), loaded lazily into a `NodesCache`. The memory budget is the Android `memoryclass` (default 64 MB, clamped to 16 to 256 MB), with a two-stage garbage collection when the cache exceeds 1/8 of the budget. I found no evidence that any Apple Watch app runs BRouter on the watch itself; Cartograph Maps 3 uses BRouter on iPhone.

### Cited Findings
- **Tiles.** `.rd5` files cover 5×5 degrees of latitude and longitude; `.bef` elevation files use the same grid. — [BRouter docs: build_segments.md](https://github.com/abrensch/brouter/blob/master/docs/developers/build_segments.md)
- **File sizes (listing dated 2026-12-08).** E5_N45: 254,294,443 bytes; E10_N45: 199,978,656; E5_N50: 183,214,010; W5_N50: 139,919,535; E0_N45: 128,684,894; E10_N50: 125,749,233; W125_N35: 56,201,816; E25_N65: 10,032,564. — [brouter.de segments4 directory](https://brouter.de/brouter/segments4/)
- **Micro-tile divisor.** `PhysicalFile` keeps a 25-entry `fileIndex` (one per 1°×1° sub-square). The `divisor` is 80 for the old format and 32 for the new one, detected by CRC. The 1/32° micro-tiles and tailored compression are also described by the developer on the mailing list. — [PhysicalFile.java](https://github.com/abrensch/brouter/blob/master/brouter-mapaccess/src/main/java/btools/mapaccess/PhysicalFile.java), [osm-android-bikerouting group](https://groups.google.com/g/osm-android-bikerouting/c/7Bi7nGAsCcs)
- **Memory budget.** `RoutingContext.memoryclass = 64` (MB). `RoutingEngine` sets `maxmem = memoryclass * 1024 * 1024` and builds `NodesCache(..., maxmem, ...)`. The Android `BRouterView` clamps `memoryclass` to [16, 256]. — [RoutingContext.java](https://github.com/abrensch/brouter/blob/master/brouter-core/src/main/java/btools/router/RoutingContext.java), [RoutingEngine.java](https://github.com/abrensch/brouter/blob/master/brouter-core/src/main/java/btools/router/RoutingEngine.java), [BRouterView.java](https://github.com/abrensch/brouter/blob/master/brouter-routing-app/src/main/java/btools/routingapp/BRouterView.java)
- **Cache split and GC.** `NodesCache` sets `maxmemtiles = maxmem / 8` and `nodesMap.maxmem = 2 * maxmem / 3`. When the micro-cache sum passes `maxmemtiles`, it collects unused micro-caches and enables garbage collection. On the next overflow it cleans "ghosts" and doubles `maxmemtiles`. — [NodesCache.java](https://github.com/abrensch/brouter/blob/master/brouter-mapaccess/src/main/java/btools/mapaccess/NodesCache.java)
- **Time limit.** `RoutingEngine.doRun(long maxRunningTime)` accepts a time budget for the search. — [RoutingEngine.java](https://github.com/abrensch/brouter/blob/master/brouter-core/src/main/java/btools/router/RoutingEngine.java)
- **Round trips.** The Android service supports `engineMode=4` round trips (`roundTripDistance`, default 1500 m). — [android_service.md](https://github.com/abrensch/brouter/blob/master/docs/developers/android_service.md)
- **Recent changes.** The changelog mentions "more careful memory allocation" and a new file format with a 25% size reduction. — [BRouter revision history](https://brouter.de/brouter_bin)
- **Server tip.** Leave enough free RAM for the OS file cache to hold the rd5 data. — [osm-android-bikerouting group](https://groups.google.com/g/osm-android-bikerouting/c/7Bi7nGAsCcs)
- **Cartograph Maps 3.** The iOS app lists Mapsforge offline vector maps and BRouter offline route calculation. The listing does not mention a watch app. — [App Store: Cartograph Maps 3](https://apps.apple.com/app/id1588186796)
- **Other watch routing.** Komoot and Strava added offline routes on Apple Watch in January 2026, but Komoot's watch does not re-route offline. — [9to5Mac, 2026-01-28](https://9to5mac.com/2026/01/28/apple-watch-offline-map-routes-debut-for-strava-and-komoot-apps), [DC Rainmaker](https://www.dcrainmaker.com/2026/01/komoots-offline-routing.html)
- **WristTopo.** Generates a route to a point without the phone but needs a data connection; its offline maps are downloaded from the iPhone companion. — [the5krunner](https://the5krunner.com/2026/06/11/apple-watch-offline-maps/), [App Store](https://apps.apple.com/us/app/wristtopo-offline-navigation/id6739765329)

### Inferences
- BRouter's design (lazy 1/32° micro-tiles from one big file, a single tunable MB budget, a time cap) fits a watch: a 16 to 32 MB `memoryclass` is the floor BRouter itself allows. A full 5°×5° rd5 (up to about 250 MB) is large for watch storage; corridor- or region-cut extracts would be needed. This is inferred, not documented.

### Gaps
- No published BRouter route-time or peak-RAM measurements on phones or watches were found.
- Cartograph's watch support is unconfirmed.

## 7. Watch map apps (Bangle.js, Pebble, Wear OS): very low CPU and memory tricks

### Takeaway
The only open-source watch map found is Bangle.js "openstmap". It avoids on-watch rendering entirely. The phone-side uploader pre-renders OSM raster tiles, pre-dithers them to the display's 3 bpp palette (8 bpp optional on Bangle.js 1, about 2.6× larger), and stores them on the watch. The watch only blits images (`g.drawImage`) at the current scale, layering maps by resolution. No open-source Pebble or Wear OS on-watch vector renderer was found.

### Cited Findings
- **Pre-dithered bitmaps.** Default is pre-dithered 3 bpp bitmaps matching the screen. 8-bit maps take about 2.6× more space. Bangle.js 2 supports only 3 bpp. Users choose map size, a route corridor width (for example ±500 m) and a detail level; higher detail keeps labels readable but takes much more space. — [openstmap README](https://github.com/espruino/BangleApps/blob/master/apps/openstmap/README.md)
- **Drawing.** Maps are sorted by scale so the highest resolution draws last (`m.maps.sort((a,b) => b.scale-a.scale)`). Tiles of `map.tilesize` are drawn with `g.drawImage(img, x, y, {scale: d})`, so zoom is done by image scaling. — [openstmap.js](https://github.com/espruino/BangleApps/blob/master/apps/openstmap/openstmap.js)
- **Black-and-white layer.** A 2024-12-11 commit "openstmap - allow usage of black&white map layer" exists in a mirror; I could not confirm details. — [BangleApps mirror](https://git.noordstar.me/FOSS/BangleApps/src/branch/master/apps/openstmap)
- **Other watch apps.** The Pebble and Wear OS searches surfaced only phone apps (styluslabs maps, AlpiMaps, OpenMapTiles iOS demo) and no watch-side renderers. — [styluslabs/maps](https://github.com/styluslabs/maps), [akylas/alpimaps](https://github.com/akylas/alpimaps)

### Inferences
- For the cheapest watch path: move rendering to the phone. Ship pre-rendered, palette-reduced tiles for a route corridor, and have the watch only blit and scale. This trades storage and flexibility for near-zero watch CPU.

### Gaps
- No open-source Pebble or Wear OS offline vector map renderer was found. Zepp/Amazfit open-source map apps were not found in this pass.
- openstmap's tile dimensions and compression were not confirmed from its docs.
