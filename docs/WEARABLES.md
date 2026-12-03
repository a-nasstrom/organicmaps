# Wearables

Architecture and file layout for smartwatch support: Apple Watch first, then Wear OS map support,
then other watch platforms.

Status: design. Directories below that are marked _planned_ do not exist yet.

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

`cpu_render` never draws pixels itself. For a tile it produces a `cpu_render::DisplayList`: areas,
lines, symbols and placed labels, already in tile pixel coordinates, sorted by draw order, with
resolved ARGB colors. See [`libs/cpu_render/display_list.hpp`](../libs/cpu_render/display_list.hpp).

Every platform implements one small backend that replays a `DisplayList`:

| Backend | Where | Used by |
|---|---|---|
| CoreGraphics + CoreText | `iphone/Watch/WatchCoreApi` (planned) | watchOS; iPhone for phone-rendered tiles |
| `android.graphics.Canvas` | Wear OS module (planned) | Wear OS; Android phone for phone-rendered tiles |
| SVG writer | `libs/cpu_render` (planned) | Desktop unit tests and golden images in CI |

C++ backends implement `cpu_render::Canvas` ([`canvas.hpp`](../libs/cpu_render/canvas.hpp)). JNI
consumers get the `DisplayList` as a flat buffer instead of one JNI call per primitive.

Text is the one thing that needs the platform during layout: label collision needs text sizes, so
`cpu_render` asks a `TextMeasurer` supplied by the backend. Shaping and drawing stay on the platform
(CoreText, Android `Paint`), which avoids bundling FreeType and HarfBuzz on the watch.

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
  canvas.hpp                              backend interface for C++/ObjC++ backends
  tile_renderer.{hpp,cpp}           planned  features of a tile -> DisplayList
  label_placer.{hpp,cpp}            planned  label priority and collision
  svg_canvas.{hpp,cpp}              planned  test backend
  cpu_render_tests/                 planned  golden SVG tests on minsk-pass.mwm

libs/wearable/                       NEW  watch application facade
  wearable_framework.hpp                  API used by watch bridges
  tile_cache.{hpp,cpp}              planned

libs/indexer/feature_stylist.{hpp,cpp}  planned, moved from drape_frontend/stylist.* (seam 1)
libs/platform/platform_watchos.mm       planned, WKInterfaceDevice instead of UIDevice (seam 3)

iphone/Watch/                        NEW  watchOS app
  Watch.xcodeproj                   planned  separate project, added to xcode/omim.xcworkspace
  WatchApp/                         planned  SwiftUI app: map, navigation, settings
  WatchCoreApi/                     planned  ObjC++ bridge to libs/wearable + CoreGraphics backend
  Shared/                           planned  phone <-> watch message types, used by both targets
  WatchTests/                       planned
iphone/Maps/Core/Watch/             planned  WatchConnectivity on the phone (like Core/CarPlay)

android/wear/                        EXISTS  Wear OS app, text navigation today
android/sdk/wear/render/            planned  JNI to libs/wearable + Canvas backend for the map
xcode/cpu_render, xcode/wearable    planned  static-lib projects, like the other libs
```

Vendor watches without C++ (Garmin and others) get their own top-level directory next to `iphone/`
and `android/` when they are started, for example `garmin/`. They depend only on the phone-rendered
tile mode and the shared message fields.

## Builds

- **watchOS:** the core libraries are built by the per-library projects in `xcode/`, which share
  `xcode/common.xcconfig`. Adding `watchos watchsimulator` to `SUPPORTED_PLATFORMS` there (seam 2)
  lets the same static-library targets build for the watch. Only the libraries `wearable` needs are
  linked: `base`, `coding`, `geometry`, `platform`, `indexer`, `cpu_render`, `wearable` and their
  3party dependencies. `drape`, `drape_frontend`, `shaders` and `map` are not linked.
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
2. `xcode/common.xcconfig`: add watchOS platforms, deployment target and `OTHER_LDFLAGS[sdk=watch*]`.
3. `libs/std/target_os.hpp`: add `OMIM_OS_WATCHOS` (`TARGET_OS_IPHONE` is also true on watchOS), and
   `libs/platform`: add `platform_watchos.mm`, excluding `platform_ios.mm` for the watch.
4. `libs/CMakeLists.txt`: add `cpu_render` and `wearable`.
5. `xcode/omim.xcworkspace`: add the new projects.
6. `iphone/Maps`: embed the watch app and add `Core/Watch/`. This is the last seam because it touches
   `Maps.xcodeproj`, the most conflict-prone file.

## Repository workflow (fork)

- `master` mirrors upstream `organicmaps/organicmaps` and gets no own commits.
- `wearables` is the integration branch. Work happens in `wearables/<topic>` branches merged into it.
- Upstream `master` is merged into `wearables` regularly. Merges, not rebases, because the branch is
  shared.
- Commits follow `docs/COMMIT_MESSAGES.md`: `[wearables]`, `[ios]`, `[android]` or the library name as
  the subsystem, and `Signed-off-by`.

## Roadmap

1. Spike: build `base`, `coding`, `geometry`, `platform`, `indexer` for the watchOS simulator, read
   `minsk-pass.mwm`, measure memory and time, measure the ICU size.
2. `cpu_render` with the SVG backend and desktop tests; seam 1.
3. watchOS MVP: CoreGraphics backend, tiles, Digital Crown zoom, GPS position, icons, main labels.
4. Phone link on iOS: navigation state and map transfer through WatchConnectivity.
5. Wear OS map using the same core; then phone-rendered tiles for vendor watches.
