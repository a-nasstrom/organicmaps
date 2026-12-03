# Wearables

Architecture and file layout for smartwatch support: Apple Watch first, then Wear OS map support,
then other watch platforms.

Status: the watchOS app shows offline maps in the simulator (roadmap step 3, first part). Paths
marked _planned_ do not exist yet.

## Goals and constraints

- Offline OpenStreetMap data from the same `.mwm` files and the same `drules` styles as the main apps,
  with no second data pipeline.
- One C++ renderer for all watches. Platform code only rasterizes primitives and draws UI.
- watchOS gives third-party apps no Metal or OpenGL, so `drape` cannot run there. Rendering is done
  on the CPU.
- Watches have little memory: render small tiles, keep a bounded tile cache, and read `.mwm` through
  memory-mapped readers, as the rest of the core does.
- App Store builds for watchOS must include `arm64`. Older watches (Series 8, SE 2, Ultra 1) run
  `arm64_32`, so the core must build and stay correct with 32-bit pointers.

## Layers

```
 watch UI                    iphone/Watch (SwiftUI)  |  android/wear (Kotlin)  |  other vendors
                                     |                         |
 bridge                      iphone/Watch/WatchCoreApi (ObjC++) | JNI (planned)
                                     |                         |
 application  (layer 6)      libs/wearable      WearableFramework: maps, viewport, tile cache, routing
                                     |
 rendering    (layer 5)      libs/cpu_render    features + styles -> DisplayList (plain data)
                                     |
 data         (layer 3)      libs/indexer       .mwm reading, classificator, drules, feature stylist
```

`libs/cpu_render` and `libs/wearable` follow the strict layering from the root `CLAUDE.md`: they
depend only on lower layers and never on `drape`, `drape_frontend`, `shaders` or `map`.

### The platform contract: `DisplayList`

`cpu_render` never draws pixels itself. For a tile it produces a `cpu_render::DisplayList`: areas and
lines in tile pixel coordinates, sorted by draw order, with resolved ARGB colors, plus label and icon
candidates. See [`libs/cpu_render/display_list.hpp`](../libs/cpu_render/display_list.hpp).

Tiles are rasterized once and cached as images. Labels and icons are not part of the tile image: for
every frame `cpu_render::OverlayPlacer` places the candidates of all visible tiles in screen space, so
labels stay upright, are not cut at tile edges and do not overlap.

Every platform implements one small backend that replays a `DisplayList`:

| Backend | Where | Used by |
|---|---|---|
| CoreGraphics + CoreText | `iphone/Watch/WatchCoreApi` (planned) | watchOS; iPhone for phone-rendered tiles |
| `android.graphics.Canvas` | Wear OS module (planned) | Wear OS; Android phone for phone-rendered tiles |
| SVG writer | `libs/cpu_render` (planned) | Golden images in desktop tests and CI |

JNI consumers will get the `DisplayList` as a flat buffer instead of one JNI call per primitive.

Text is the one thing that needs the platform during layout: label collision needs text sizes, so
the placer asks a `cpu_render::TextMeasurer` supplied by the backend. Shaping and drawing stay on the
platform (CoreText, Android `Paint`), which avoids bundling FreeType and HarfBuzz on the watch. Icons
come from the same `symbols.png` atlas as the main apps; their rects are read from `symbols.xml`.

Areas are stored in `.mwm` as triangles. A backend fills all triangles of one area as a single path
(nonzero winding) so that anti-aliasing does not show seams between triangles.

### `libs/wearable`

A small application facade for watches, much lighter than `map::Framework`: register local maps,
convert viewport (center, zoom, screen size) to tiles, render and cache tiles, provide my-position
and route overlays. Routing and search are added later through the existing `routing` and `search`
libraries. API sketch: [`libs/wearable/wearable_framework.hpp`](../libs/wearable/wearable_framework.hpp).

## Operating modes

1. **On-watch rendering.** The C++ core runs on the watch with `.mwm` files stored on the watch.
   Used on watchOS and Wear OS. Works without the phone.
2. **Phone-rendered tiles.** The phone runs the same `cpu_render`, rasterizes tiles with its own
   backend and sends images to the watch. Used for watches that cannot run C++ (Garmin Connect IQ,
   Zepp OS and similar), and as a fallback when a region is not stored on the watch.

Navigation state (next turn, distance, street, remaining distance and time) always comes from the
phone in both modes when the phone navigates, using the message fields already defined in
[`android/libs/wear-protocol`](../android/libs/wear-protocol). Field names are shared across
platforms; the iOS mirror lives in `iphone/Watch/Shared` (planned).

## File layout

```
docs/WEARABLES.md                    this document

libs/cpu_render/                     NEW  C++ CPU renderer, platform independent
  display_list.hpp                        output contract for all platforms
  tile_renderer.{hpp,cpp}                 features of a tile -> DisplayList
  overlay_placer.{hpp,cpp}                label and icon placement per frame, symbols.xml
  svg_canvas.{hpp,cpp}              planned  test backend for golden images
  cpu_render_tests/                       unit tests on minsk-pass.mwm

libs/wearable/                       NEW  watch application facade
  wearable_framework.{hpp,cpp}            maps, viewport -> tiles, label cache and placement
  wearable_tests/                         unit tests
  watch_core_bench/                       feasibility benchmark (step 1)

libs/indexer/feature_stylist.{hpp,cpp}  planned, moved from drape_frontend/stylist.* (seam 1)

iphone/Watch/                        NEW  watchOS app
  Watch.xcodeproj                         OMapsWatch target, in xcode/omim.xcworkspace
  WatchApp/                               SwiftUI app: map, crown zoom, position
  WatchCoreApi/                           ObjC++ bridge to libs/wearable + CoreGraphics backend
  scripts/                                watchOS core build, core tests in the simulator, maps copy
  Shared/                           planned  phone <-> watch message types, used by both targets
  WatchTests/                       planned
iphone/Maps/Core/Watch/             planned  WatchConnectivity on the phone (like Core/CarPlay)

android/wear/                        EXISTS  Wear OS app, text navigation today
android/sdk/wear/render/            planned  JNI to libs/wearable + Canvas backend for the map
```

Vendor watches without C++ (Garmin and others) get their own top-level directory next to `iphone/`
and `android/` when they are started, for example `garmin/`. They depend only on the phone-rendered
tile mode and the shared message fields.

## Builds

- **watchOS:** the core libraries are built by the per-library projects in `xcode/`, which share
  `xcode/common.xcconfig`. With watchOS added there (seam 2) the same static-library targets build
  for the watch, for `arm64` and `arm64_32`. `Watch.xcodeproj` references the library projects and
  depends on their targets; `ALLOW_TARGET_PLATFORM_SPECIALIZATION` lets Xcode build them for the
  watch. The app target compiles the `cpu_render` and `wearable` sources itself, so they need no
  Xcode projects of their own. Only `base`, `coding`, `geometry`, `platform`, `indexer` and their
  3party dependencies are linked; `drape`, `shaders` and `map` are not.
  `iphone/Watch/scripts/build_core.sh` builds the libraries from the command line.
- **Desktop CMake:** `cpu_render` and `wearable` are added to `libs/CMakeLists.txt` with their tests,
  so renderer logic is tested on Linux and macOS CI without a watch.
- **Wear OS:** the map module builds a native library from the same CMake targets, without `drape`.

## Changes to existing upstream files ("seams")

All new code goes into new directories. Changes to existing files are kept small, each in its own
commit that could be sent upstream on its own:

1. Move `libs/drape_frontend/stylist.*` to `libs/indexer/feature_stylist.*`, together with the
   hatching pattern names from `libs/drape/hatching_decl.hpp`. `drape_frontend` and
   `map/transit/transit_reader.cpp` include it from the new place. Needed because `cpu_render` must
   not depend on `drape_frontend`.
2. Done. `xcode/common.xcconfig`: watchOS in `SUPPORTED_PLATFORMS`, `WATCHOS_DEPLOYMENT_TARGET`,
   `arm64_32` in `VALID_ARCHS` for the watch, `ALLOW_TARGET_PLATFORM_SPECIALIZATION`.
   `xcode/platform/platform.xcodeproj`: Qt sources excluded for watch SDKs, as for iOS.
3. Done. `libs/platform/platform_ios.mm` uses `WKInterfaceDevice` instead of `UIDevice` under
   `TARGET_OS_WATCH`; the APIs match, so no separate file was needed. `socket_apple.mm` refuses to
   open sockets on the watch because CFStream SSL settings are unavailable there (sockets are only
   used for tracking). `OMIM_OS_WATCHOS` is not added until C++ code needs it.
4. Done. `libs/CMakeLists.txt`: `cpu_render` and `wearable` with their tests.
5. Done. `xcode/omim.xcworkspace`: `iphone/Watch/Watch.xcodeproj`.
6. `iphone/Maps`: embed the watch app and add `Core/Watch/`. This is the last seam because it touches
   `Maps.xcodeproj`, the most conflict-prone file.

## Repository workflow (fork)

- `master` mirrors upstream `organicmaps/organicmaps` and gets no own commits.
- `wearables` is the integration branch. Work happens in `wearables-<topic>` branches merged into it
  (git cannot have both `wearables` and `wearables/<topic>`).
- Upstream `master` is merged into `wearables` regularly. Merges, not rebases, because the branch is
  shared.
- Commits follow `docs/COMMIT_MESSAGES.md`: `[wearables]`, `[ios]`, `[android]` or the library name as
  the subsystem, and `Signed-off-by`.

## Roadmap

1. Done, see "Feasibility results".
2. Done: `cpu_render` and its tests. Left: SVG backend with golden images, seam 1.
3. watchOS MVP. Done: CoreGraphics backend, tile and label caches, pan, Digital Crown and double tap
   zoom, GPS position and follow mode, icons, point and area labels, road names on straight parts of
   roads. Left: real-watch testing, app icon, localized strings, dark style, curved road names, road
   shields, symbols along lines, keeping labels out of the clock area, rendering in the background
   while the user drags.
4. Phone link on iOS: navigation state and map transfer through WatchConnectivity.
5. Wear OS map using the same core; then phone-rendered tiles for vendor watches.

## Feasibility results

Measured with `libs/wearable/watch_core_bench` (Release, run in the Apple Watch Series 12 simulator
from Xcode 27.2 on an M4 Pro Mac). The bench loads classificator and drules, then for every tile
reads all features, styles them with `df::Stylist` and decodes their geometry: the CPU work before
rasterization. The simulator runs on the Mac CPU, so a real watch will be several times slower;
device numbers are still to be measured. Times vary up to 2x between runs when the Mac is busy.

| Map | Zooms | Non-empty tiles | Avg ms/tile | Max ms/tile | Peak footprint |
|---|---|---|---|---|---|
| `minsk-pass.mwm` (test map) | 12-17 | 1,710 | 0.2-1.2 | 6.4 | 16 MB |
| `World.mwm` | 4-9 | 150,059 | 0.17-0.32 | 3.5 | 21.5 MB |
| `Belarus_Minsk Region.mwm`, Minsk city | 12-17 | 14,791 | 0.74-5.5 | 16 | 21 MB |
| `Belarus_Minsk Region.mwm`, whole region | 10-14 | 36,208 | 0.26-1.9 | 29 | 21 MB |

The Minsk map (97 MB, data version 261110) is from the Organic Maps CDN, checked against its BLAKE3
hash in `countries.json`. City bounds: `53.82,27.40,53.98,27.70`. Example run:

```
build_and_run.sh watchsimulator arm64 Release "Apple Watch Series 12 (46mm)" \
  "Belarus_Minsk Region.mwm" 12,13,14,15,16,17 53.82,27.40,53.98,27.70
```

- `base`, `coding`, `geometry`, `platform`, `indexer` and their 3party libraries build for the
  watch simulator, `arm64` and `arm64_32` devices; the bench links for all three.
- Loading classificator and drules takes 13 ms and about 16 MB; this is most of the memory.
- `df::Stylist` compiles and works without `drape`, which confirms seam 1.
- ICU data is 1.3 MB (`data/icudt78l.dat`); the whole bench binary with ICU code is 1.6 MB.
- `arm64_32` adds 13 warnings in Organic Maps code about `uint64_t` narrowed to `size_t`, mostly file
  sizes and offsets in `coding` and `indexer/v2`. Harmless for maps under 4 GB; review before
  release.
- Dense city data does not change memory: the peak stays near 21 MB because `.mwm` files are
  memory-mapped and features are read per tile.
- The slowest tiles are at zooms 10-12, where one tile of the Minsk region holds up to 55,000
  features. Low-zoom tiles must be rendered in the background and cached, and the renderer should
  skip small features at those zooms rather than draw everything the main app draws.
- Still to measure: a real watch.

### The app in the simulator

Release build, Apple Watch Series 12 (46mm) simulator, World, WorldCoasts and Minsk Region maps, a
512x512 pixel tile:

| Zoom | Features to `DisplayList`, ms | Rasterization, ms | Primitives |
|---|---|---|---|
| 11 | 4-39 | 3-8 | 1,285-5,383 |
| 12 | 8-16 | 3-9 | 1,965-2,928 |
| 15 | 2-19 | 4 | 725-869 |
| 17 | 1.4-8 | 1.4-2.3 | 76-125 |

The first tile after start is the slowest (cold memory-mapped data). Rasterization with CoreGraphics
is cheap compared to reading and styling features. The app's memory footprint is 31 MB, 40 MB at
peak, with three maps of 170 MB registered.
