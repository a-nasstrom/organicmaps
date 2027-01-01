# Wearables

Architecture and file layout for smartwatch support: Apple Watch first, then Wear OS map support,
then other watch platforms.

Status: the watchOS app works in the simulator, also without the phone. It downloads maps from the
Organic Maps servers or gets them from the iPhone, shows them with bookmarks and tracks from the phone
and the hiking and cycling routes of the map data, builds routes on the watch and guides
along them, routes and trails alike, and mirrors the route and navigation of the iPhone app (roadmap
steps 3 and 4). Paths marked _planned_ do not exist yet.

Where the work stands, what is left and how to continue: [WEARABLES_STATUS.md](WEARABLES_STATUS.md); the
research behind it: [wearables_research/](wearables_research/README.md).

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
| CoreGraphics + CoreText | `iphone/Watch/WatchCoreApi` | watchOS; iPhone for phone-rendered tiles (planned) |
| `android.graphics.Canvas` | `android/wear/.../wear/map` | Wear OS; Android phone for phone-rendered tiles (planned) |
| SVG writer | `libs/cpu_render` (planned) | Golden images in desktop tests and CI |

JNI consumers get the `DisplayList` as a flat buffer instead of one JNI call per primitive.

Text is the one thing that needs the platform during layout: label collision needs text sizes, so
the placer asks a `cpu_render::TextMeasurer` supplied by the backend. Shaping and drawing stay on the
platform (CoreText, Android `Paint`), which avoids bundling FreeType and HarfBuzz on the watch. Icons
come from an atlas as the main apps' one, `symbols.png`; their rects are read from `symbols.xml`.

Areas are stored in `.mwm` as triangles. A backend fills all triangles of one area as a single path
(nonzero winding) so that anti-aliasing does not show seams between triangles.

### `libs/wearable`

A small application facade for watches, much lighter than `map::Framework`: register local maps,
convert viewport (center, zoom, screen size) to tiles, render and cache tiles, and the user layer.
See [`libs/wearable/wearable_framework.hpp`](../libs/wearable/wearable_framework.hpp).

- **User layer** (`user_layer.*`): the route, tracks and bookmarks projected to a frame and clipped to
  the screen. The platform draws the lines and marks; bookmark names and the finish flag go to the
  overlay placer before the map labels, so map labels make room for them.
- **Routing on the watch** (`route_builder.*`): `routing::IndexRouter` over the maps registered on the
  watch, the same router as in the main apps, without `RoutingSession`, which is bound to the GUI
  thread. Country borders come from `packed_polygons.bin` through `storage::CountryInfoReader`, the
  country tree from `countries.json`; the full `storage::Storage` with its downloader is not linked.
- **Trails** (`RouteBuilder::FindTrails`, `BuildTrail`): hiking, walking and cycling routes of the
  map data (OSM route relations) with a road near the user, and their lines built by
  `RelationTrackBuilder` from `libs/map`, also across neighbour maps. Following a trail uses the
  track guidance below. `cpu_render` draws these routes under their roads, unlike drape's stripes
  over them: the roads take the outdoors rules and get one pale band, up to three route colors
  taking turns along it in one order on every road. All the bands of a tile are one layer with one
  opacity (`LineLayerPrimitive`), so they show no darker spots where roads meet. Both watches draw
  them opaque and mix in what was under them: a transparency layer of the system takes longer.
  Roads' bands that meet are joined into one line (`LineChains`), as a wide line costs the most by its
  ends. Points are thinned and the dashes counted along the whole road, so bands go on across tiles.
  A tap selects what is drawn, as on the phone: the placed icons and labels of the last frame, then
  the routes there, and the selected one is drawn bold over a casing.
- **Maps catalog** (`maps_catalog.*`): the maps the watch downloads by itself, from the
  `countries.json` of the app's data version: the tree with localized names
  (`data/countries-strings`), sizes and BLAKE3 hashes, the map covering a point, a search, the file
  paths on the servers (`downloader::GetFileDownloadUrl`) and the server list from the meta server
  with the built-in fallback, as the main apps get them. `storage::Storage` is not used: its queue,
  terrain and diffs are not needed on the watch.
- **Following tracks and trails** (`RouteBuilder::BuildTrack`, `BuildTrailRoute`): as the phone
  follows a track, through `routing::TrackRouter`: a straight approach to the track, then the track
  with turn hints where it bends, its heights and `TrackMatcher` for loops and rejoins. A trail is
  followed along its longest line, from the end nearer to the user.
- **Guidance** (`route_follower.*`): `routing::Route::MoveIterator` with GPS positions gives what the
  phone shows while navigating: the next turn, its distance, the street, the turn after it when it
  comes within 13 s or within the next turn's notice ("Then…", as Valhalla joins maneuvers), what is
  left and the progress. Turn notices for taps on the wrist are timed by the route's own speed to the
  turn, not the GPS speed, which is 0 at a stop: 35 s before the turn (at least 200 m) and 10 s
  before it, as Valhalla's pre-transition cues, on foot no nearer than 30 m so that a position of
  the saving GPS (every 20 m) falls before the turn, in a vehicle no nearer than 40 m. Uncertain positions do not move along a track, as in
  `RoutingSession`. A route through stops (`RouteBuilder::Build` with checkpoints) is followed part by
  part, as `RoutingSession::PassCheckpoints` does. Ideas taken from Ferrostar (its code is not used):
  a stop or the destination is also reached within 25 m in a straight line, coming from another
  side, a loop only after half of it; going against the route, on it or within 50 m, for three
  positions in a row (course beyond 135°) gives a "turn around" notice once; the position is shown
  on the route's line by car and bike within the matching threshold, on foot only within the GPS's
  error and at most 10 m, so that a path beside the route is not hidden. By car a rebuilt route
  leaves in the direction of the last positions, as the phone's (`PositionAccumulator`). The app
  rebuilds a route at most every 10 s, after failures every 30, 60 and 120 s and after 50 m of way.
- **GPS simulator** (`wearable_tests/gps_simulator.*`, tests only): fixes along a route or a line
  every 20 m as the saving GPS gives them, at the route's speed, with seeded drifting noise, dropouts
  and detours to the side. `guidance_simulation_tests.cpp` walks whole routes with it and checks
  that each turn is told once ahead and once at it, the noise is not taken for leaving the route or
  for going back, the shown position moves 10 m at most on foot, and the end is reached; with
  `OMIM_ROUTE_MAP=<path to an .mwm>` also on a real map.
- **Elevation** (`elevation_profile.*`): the chart of a route or a trail with its ascent, descent and
  lowest and highest points, counted as the phone's `ElevationInfo` does (changes under 5 m are
  noise). Heights come from the `altitudes` section of the maps, sampled from the terrain at each
  point: over bridges and through tunnels (found by the road's types) the profile goes straight
  between their ends. `GetDistanceAlong` places a point (a tap on a trail) on its chart.
- **Composition** (`route_composition.*`, `map_matching.*`): what a route goes along, its surfaces and
  kinds of ways in meters, read from its roads. A recorded workout is matched to the roads first, by
  a hidden Markov model as Valhalla's Meili (its sigma 4.07 m, beta 3, 50 m search, a point every
  10 m), lighter for a watch: a change of road costs a fixed penalty instead of routing between the
  candidates; the lengths go along the roads, not the GPS's noise.
- **Terrain** (`WearableFramework::RegisterTerrain`, `SetTerrainVisible`): the phone's terrain layer
  from the same `.twm` files, kept as on the phone in `terrain/<version>/<id>.twm` and read through
  `terrain::TerrainProvider`. `cpu_render` traces the contour lines with `terrain::TraceIsolines`
  and the style's `IsolinesStyle`, with their heights as path labels, and draws the hill shading on
  the CPU (`hillshade.*`): the lighting of drape's terrain shaders at the mesh vertices, with their
  smoothed normals, interpolated into an image of half the tile size. Both from zoom 11 and not in
  the vehicle style, as in drape. The maps catalog gives the blocks of each map from
  `twm_grid.json`, their hashes and their paths on the servers.
- **Heading up** (`Viewport::m_heading`, `m_centerOffsetPx`): while navigating the map turns with the
  user and the position sits low on the screen, as in outdoor navigation apps. Tiles are drawn in a
  north-up square that covers the screen at any heading (`GetTileSpace`) and turned around the
  position; labels and icons are placed on the screen afterwards, so they stay upright, and the
  labels along roads turn with the roads and stay readable.
- **Map settings** (`WearableFramework`): as the phone's: a large font (labels and bookmark names 1.6
  times larger), transliteration, units (the core's settings, also for the contour lines), and 3D
  buildings. A watch tile is seen straight from above, so `cpu_render` raises a building like an
  oblique view from the south: the walls from the base to the roof, darker, and the roof lifted by
  the height of the metadata (as drape's RuleDrawer), the buildings to the south drawn over the ones
  to the north. The tile also reads the buildings just to the south of it, whose roofs reach into it.
- **Places** (`WearableFramework::GetPlaceAt`): the named object nearest to a tap, as the phone's
  place page selects one; sharing uses the phone's links (`ge0::GenerateHttpShowMapUrl`).
- **Map styles** (`WearableFramework::SetStyle`): the default or the outdoors style, light or dark,
  switched without reloading the classificator, as `Framework::MarkMapStyle` does. The symbols are the
  watches' own, an atlas for each view (`data/symbols_watch`, made of `data/styles/map_icons`).
  The outdoors styles of all four views are the phone's in other colors
  (`data/styles/outdoors/{watch_light,watch_dark,neon,roadster}/colors.mapcss`), in a file of their own,
  `drules_watch.bin`, that only the watch apps have; each is loaded when it is first chosen.
- **Round trips** (`wearable::LoopGenerator`): where no trail fits, loops from the start of a length and
  a grade asked: the router builds a loop through three corners of a square in a circle passing the
  start, in six directions (or the one asked and 40° to its sides), its radius corrected by the length
  found; the loops are ranked by the length, the grade (`GetHikingGrade` or `GetCyclingGrade`) and the
  share of the way gone twice, and a loop going mostly along a better one is dropped; each has its real
  direction and its shape.
- **Search** (`wearable::PlaceSearch`): the phone's search everywhere with `search::Engine` on one
  thread, by a name, an address, coordinates or one of the phone's categories (its translated name and
  a space, as a category request). It needs `categories.txt`, `categories_cuisines.txt` and, for the
  addresses through `osm::Editor`, `editor.config`.

## Operating modes

1. **On-watch rendering.** The C++ core runs on the watch with `.mwm` files stored on the watch.
   Used on watchOS and Wear OS. Works without the phone.
2. **Phone-rendered tiles.** The phone runs the same `cpu_render`, rasterizes tiles with its own
   backend and sends images to the watch. Used for watches that cannot run C++ (Garmin Connect IQ,
   Zepp OS and similar), and as a fallback when a region is not stored on the watch.

Navigation state (next turn, distance, street, remaining distance and time) comes from the phone in
both modes when the phone navigates, using the message fields already defined in
[`android/libs/wear-protocol`](../android/libs/wear-protocol). The watch can also navigate on its own
in mode 1.

### Phone link on iOS

WatchConnectivity between the iPhone app (`iphone/Maps/Core/Watch`) and the watch app
(`iphone/Watch/WatchApp/PhoneLink.swift`). Message types are in
[`iphone/Watch/Shared/WatchProtocol.swift`](../iphone/Watch/Shared/WatchProtocol.swift), compiled into
both apps: a dictionary with a protocol version, a kind and a binary property list payload.

| What | Direction | Transport |
|---|---|---|
| Route polyline, route type, navigating or not | phone -> watch | application context: the latest state wins, delivered when the watch app opens |
| Next turn, distances, street, time while navigating | phone -> watch | message, at most once a second, while the watch app is open |
| Lists of maps and of bookmark lists on the phone | watch asks | message with a reply |
| Bookmarks and tracks of a list | watch asks | message reply; a file when bigger than 60 KB |
| A list sent from the phone ("Send to Apple Watch" in its menu, also for imported GPX) | phone -> watch | message when the watch app is open, user info delivered when it opens otherwise; a file when bigger than 60 KB |
| Map files | watch asks | `transferFile` of the phone's `.mwm` |

Maps can also be downloaded by the watch itself (Maps -> Download), so the watch works without the
phone: a background `URLSession` in `iphone/Watch/WatchApp/MapDownloader.swift` over the watch's
Wi-Fi or LTE, or through the iPhone when the system routes it there; without "Maps over mobile data"
neither over LTE nor over a link the system calls expensive. A download goes on while the app
is in the background, the file is checked against the catalog's size and hash before it is
installed, and the next server is tried when one fails. WorldCoasts comes with the first map; maps
older than the app's data version get an update button.

Routes and tracks are simplified to about a meter and sent as 32-bit floats: a 7 km walking route is
about 1 KB. Maps are sent once and again only when the user updates them. The watch app is embedded
in the iPhone app (`Watch/` in its bundle), as App Store distribution requires; WatchConnectivity
does not pair the apps otherwise, even in the simulator.

## Power

On a watch the sensors that run without a pause cost more than drawing the map. `wearable::GetPowerPlan`
(`libs/wearable/power_policy.hpp`) turns what the user does into the location accuracy and filter, the
compass and the frame rate; the apps apply it:

| The user | GPS | Compass | Frames |
|---|---|---|---|
| looks at the map | ten meters, every 10 m | on the map only | when something changes |
| has a dialog over the whole map | as without it | off, the last look stays | the last one stays; a new position is shown at once |
| has the wrist down (Always On) | off | off | no map: the next turn and the minutes left, each second near a turn, else every 10 s |
| navigates or records | best, every 5 m, also in the background | on the map only | as above |
| rests while navigating (motion and positions) | coarse, until 50 m away | | |
| in Low Power Mode or hot | filter 10 m | off | at most 2 a second |

The settings' "GPS accuracy" changes only navigation and recording: Auto is the table above; Maximum
takes each best position, also on rests, in Low Power Mode and hot; Battery saving takes ten meters
every 20 m while moving (our choice) and rests as Auto.

The watch's renderer draws a frame only when something drawn changed, moves the placed labels with the
map for 150 ms before placing them again, renders missing tiles in batches between frames and composes
frames 48 points bigger than the screen on each side: between them the system's compositor moves, turns and
scales the last frame to the camera (dragging, following the position, the map's turns), and the position is
a layer of its own (see "Smooth movement" in `WEARABLES_FEATURES.md`). Frames, labels and tiles are marked as `os_signpost`
intervals (subsystem `app.organicmaps.watch`, Points of Interest) for Instruments. Measure the
battery with the same 60-minute walk before and after a change: the system's Workout app, our
navigation with the map on screen, with the wrist down, and on the metrics screen.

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
  user_layer.{hpp,cpp}                    route, tracks and bookmarks projected to a frame
  route_builder.{hpp,cpp}                 routing on the watch with IndexRouter
  route_follower.{hpp,cpp}                guidance along a route or a track
  maps_catalog.{hpp,cpp}                  maps to download: countries tree, names, hashes, servers
  wearable_tests/                         unit tests
  watch_core_bench/                       feasibility benchmark (step 1), watchOS and Wear OS over adb

libs/indexer/feature_stylist.{hpp,cpp}  planned, moved from drape_frontend/stylist.* (seam 1)

iphone/Watch/                        NEW  watchOS app
  Watch.xcodeproj                         OMapsWatch target, in xcode/omim.xcworkspace
  WatchApp/                               SwiftUI app: map, lists, navigation, phone link
  WatchApp/LocalizedStrings/              generated strings tagged apple-watch
  WatchCoreApi/                           ObjC++ bridge to libs/wearable + CoreGraphics backend
  scripts/                                watchOS core build, core tests in the simulator, maps copy
  Shared/                                 phone <-> watch message types, used by both apps
  WatchTests/                       planned
iphone/Maps/Core/Watch/              NEW  WatchConnectivity on the phone (like Core/CarPlay)

android/wear/                        EXISTS  Wear OS app: the watch's own map, the phone's navigation
  src/main/cpp/                      NEW  JNI bridge to libs/wearable, the watch's Platform
  src/main/java/.../wear/map/        NEW  Canvas backend, render thread, map surface
  src/main/assets/                   NEW  links to the core's resources in data/
  scripts/copy_maps_to_watch.sh      NEW  maps onto a watch until it downloads them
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
  Xcode projects of their own. It links `base`, `coding`, `geometry`, `platform`, `indexer`,
  `routing`, `routing_common`, `traffic`, `transit`, `opening_hours`, `storage` (only the country
  borders and tree are pulled in) and their 3party dependencies; `drape`, `shaders` and `map` are
  not. `iphone/Watch/scripts/build_core.sh` builds the libraries from the command line.
- **iOS:** the `OMaps` target depends on `OMapsWatch` and embeds it, so every iOS build also builds
  the watch app and the core libraries for watchOS.
- **What the watch app needs in the Apple developer account.** Xcode makes these itself when it signs automatically with
  a team signed in there; a simulator needs none of them:

  | | Release | Debug | Target |
  |---|---|---|---|
  | The watch app's id | `app.organicmaps.watchkitapp` | `app.organicmaps.debug.watchkitapp` | `OMapsWatch` |
  | The extension's id | `app.organicmaps.watchkitapp.widgets` | `app.organicmaps.debug.watchkitapp.widgets` | `OMapsWatchWidgets` |
  | The app group | `group.app.organicmaps.watchkitapp` | `group.app.organicmaps.debug.watchkitapp` | both |

  Both ids have to be allowed for the group: its entitlement is in `WatchApp/OMapsWatch.entitlements`, beside HealthKit,
  and in `Widgets/Widgets.entitlements`, where it is the only one. The phone app has no part in the group.
  All of them come from `WATCH_APP_BUNDLE_ID`, a build setting of the project `Watch.xcodeproj`, one line for Debug and
  one for Release: another prefix is written there, and in `IPHONE_APP_BUNDLE_ID` of the target `OMapsWatch`, the phone
  app's id. `WATCH_APP_GROUP` beside the first is `group.` and that id; the entitlements and, as `AppGroup`, both
  `Info.plist` take the group from it, and the code from `Info.plist`. The team (`DEVELOPMENT_TEAM`) is set in both
  targets. The extension has its own `PrivacyInfo.xcprivacy`: the defaults of the
  group, reason `1C8F.1`.
- **Desktop CMake:** `cpu_render` and `wearable` are added to `libs/CMakeLists.txt` with their tests,
  so renderer logic is tested on Linux and macOS CI without a watch.
- **Wear OS:** `android/wear` builds `liborganicmaps_wear.so` (`android/wear/src/main/cpp`) from the
  same CMake targets, without `drape` and `map`, for `armeabi-v7a` and `arm64-v8a`.
- **NaN on the watches.** The project is built with `-ffast-math`, which lets an optimized build take every number for
  a finite one: `std::isnan` folds to false. In the watches' code NaN is "not known", so `cpu_render`, `wearable`, the
  Wear OS bridge and the `OMapsWatch` target add `-fno-finite-math-only`; `hillshade.cpp` does not compile without it.
  The other libraries keep the project's flags: do not pass NaN to them. The tests are built without optimization by
  default; the same ones in `RelWithDebInfo` tell of such errors (with a JDK there, or the bridge's are left out). Four
  fail there for another reason, a last bit in exact comparisons: `ActivityJournal_Terrain`, `ActivityJournal_Mark`,
  `WorkoutSession_FloorAfterSilentStop` and `WearBridge_FixturesDrivenAsTheCore`.
- **To see how fast the map is**, a debug app with the core optimized (a debug core draws a tile some 5 times slower;
  its asserts are why it stays the default):
  - watchOS, from `iphone`: `xcodebuild -workspace ../xcode/omim.xcworkspace -scheme OMapsWatch -destination
    'generic/platform=watchOS Simulator' ARCHS=arm64 GCC_OPTIMIZATION_LEVEL=3 -derivedDataPath <a folder of its own>
    build`;
  - Wear OS, from `android`: `./gradlew :wear:assembleGoogleDebug -Parm64 -PoptimizedCore`.
- **The watch app for a device**, from `iphone`: `xcodebuild -workspace ../xcode/omim.xcworkspace -scheme OMapsWatch
  -configuration Release -destination 'generic/platform=watchOS' CODE_SIGNING_ALLOWED=NO build`. Only it builds for
  `arm64_32`, where `CGFloat` is a `float`: errors of narrowing are not seen in the simulator's builds.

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
6. Done. `iphone/Maps`: `Core/Watch/` with the phone link, started from `MapsAppDelegate`, and the
   watch app embedded in `Maps.xcodeproj`, the most conflict-prone file.
7. Done. `tools/unix/generate_localizations.sh`: watch strings tagged `apple-watch` in
   `data/strings/strings.txt`; existing keys are reused where they fit.
8. `storage/routing_helpers.cpp` defines `MakeNumMwmTree` next to `CreateNumMwmIds(Storage)`, so using
   the first links the whole `Storage`. `wearable::RouteBuilder` has its own copy until they are split.
9. `libs/map/relation_track.*` builds trail lines from route relations with `indexer` and `storage`
   only, apart from two drape-specific builders. `libs/wearable` compiles it until the geometry part
   moves out of `map`. Seam 1 also covers `drape_frontend/relations_draw_info.*` and the plain C++
   `drape/color.cpp`, which `cpu_render` compiles for the settings and the colors of the routes.
10. Done. `CMakeLists.txt`: `android/wear/src/main/cpp` next to the phone's JNI library for Android
    builds; its target is built only when the Wear OS app asks for it.

## Repository workflow (fork)

- `master` mirrors upstream `organicmaps/organicmaps` and gets no own commits.
- `wearables` is the fork's own master: the stable state everything starts from, for the watch apps
  and for the phone apps alike, which will be customized in full over time. Since 2026-12-15 it
  holds the working Apple Watch app (it was developed in `wearables-spike-watchos`, which `wearables`
  was fast-forwarded to). Later the fork may move to a repository of its own name with this branch
  as its main branch; until then `wearables` plays that role.
- Nothing is committed on `wearables` directly. Every change, for any platform, is made in a branch
  cut from `wearables` and merged back when it is done and checked:
  - `wearables-ios-<topic>`: the Apple Watch app and the iPhone side of its phone link;
  - `wearables-wearos-<topic>`: the Wear OS app and its JNI bridge;
  - `wearables-android-<topic>`: the Android phone side (the phone link, phone-rendered tiles);
  - `wearables-<vendor>-<topic>` for other watches (`garmin`, ...), `wearables-core-<topic>` for
    `libs/wearable` and `libs/cpu_render` alone, `wearables-om-<topic>` for the shared Organic Maps
    code (routing, search, styles, ...), `wearables-docs-<topic>` for documents only.
  (git cannot have both `wearables` and `wearables/<topic>`, hence the dashes.)
- A branch is merged into `wearables` only when the Apple Watch app still works: `wearable_tests`
  and `cpu_render_tests` pass, the guidance simulations show no regression, and the change is checked
  in the simulator on the three watch sizes (SE 40 mm, Series 46 mm, Ultra 49 mm). A change that
  touches Wear OS also builds the Wear OS app and is checked on its three round emulator sizes (192, 227
  and 240 dp). Merges, not rebases, because `wearables` is shared; `--no-ff`, so that each
  topic stays visible in the history.
- Upstream `master` is merged into `wearables` regularly, in a `wearables-upstream-<date>` branch
  checked like any other.
- Improvements that could also go to upstream are made like everything else: in a branch from
  `wearables`, merged into `wearables`. Only if we decide to send one upstream, its commits are
  cherry-picked onto a branch from a fresh `origin/master` (`upstream-<topic>`) for the pull request
  to `organicmaps/organicmaps` (see `docs/PR_GUIDE.md`): a pull request from a `wearables` branch
  would carry all of the fork's commits. Keep such commits small and free of watch code, so that they
  apply to `origin/master` as they are.
- Commits follow `docs/COMMIT_MESSAGES.md`: `[wearables]`, `[ios]`, `[android]` or the library name as
  the subsystem, and `Signed-off-by`.

## Roadmap

1. Done, see "Feasibility results".
2. Done: `cpu_render` and its tests. Left: SVG backend with golden images, seam 1.
3. watchOS app. Done: CoreGraphics backend, tile and label caches, pan, Digital Crown and double tap
   zoom, GPS position and follow mode, icons, point and area labels, road names on straight parts of
   roads, bookmarks and tracks, maps list with delete, routes on the watch (walking, cycling, driving)
   with turn guidance and rerouting, following a track, trails nearby with following, the hiking and
   cycling layers, localized strings, the phone's navigation screen (the next turn and the one after
   it, what is left, arrival, progress), taps on the wrist before turns, turn hints along tracks and
   trails, a route overview and the elevation profiles of routes and trails, the outdoors style and
   light, dark or automatic (by the sun) appearance, contour lines and hill shading from the terrain
   files downloaded per map, the phone's menu and the settings that apply on the watch (3D buildings,
   a large font, transliteration, units, zoom buttons, bookmark names, auto zoom, roads to avoid,
   mobile data), a place selected by a tap or a long tap with a route there and sharing, the arrow
   of the direction, navigation as a workout that goes on with the wrist down (Always On) with its
   metrics (time, heart rate, distance, speed, steps, energy), what lies ahead on the route (water,
   toilets, huts, viewpoints, peaks, marks, stops) and controls (stop after a
   confirmation, a summary with heart rate, speed and elevation charts and splits, the last 30 kept
   in a list with the shapes of the ways), a workout without a route and back to its start the same
   way or by the shortest route, shapes of trails and tracks in their lists, smooth zoom by the
   buttons with the tiles of the zooms around shown until the new ones are drawn, thinner route and
   track lines than the phone's, the position or the tapped point on
   the elevation charts and any point of them by a tap, routes through stops, a tap picking a trail
   under the finger over a label beside it, tracks with their shape, length and distance followed from
   the nearer end or reversed, the map back to the position while navigating, the map turned with
   the user while navigating, the route being planned and recalculated shown, the first instruction
   right at the start, off the route with the distance back, the climbing left, a summary on
   arrival. Left: real-watch testing, app icon, translations of the new strings, curved road names, road shields, symbols along lines, keeping labels out of the clock
   area, rendering in the background while the user drags, route labels on trails, the subway layer.
4. Phone link on iOS. Done: the phone's route and navigation on the watch, maps, bookmarks and
   tracks sent on request, a list or an imported GPX sent from the phone, maps downloaded by the
   watch itself with updates. Left: map transfer from the phone checked on a real watch (it does not
   complete in the simulator, see below), its progress, a background download checked on a real
   watch.
5. Wear OS map using the same core; then phone-rendered tiles for vendor watches. The research and
   its steps W1-W7: [WEARABLES_WEAROS.md](WEARABLES_WEAROS.md).

The workout and navigation features next, step by step with their rules for tests and docs:
[WEARABLES_PLAN.md](WEARABLES_PLAN.md); the specs of the features done, to maintain them and to
reimplement them on Wear OS: [WEARABLES_FEATURES.md](WEARABLES_FEATURES.md); where the ideas, rules and
formulas come from, for our own use: [WEARABLES_REFERENCES.md](WEARABLES_REFERENCES.md).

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
- ICU data was 1.3 MB, 3.3 MB since ICU 79 (`data/icudt79l.dat`, letter orders added);
  the whole bench binary with ICU code is 1.6 MB.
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

### Routing on the watch

Release build in the Apple Watch Series 12 simulator, `Belarus_Minsk Region.mwm`, the first build of
each type (cold data); the core alone takes 17.5 MB before routing:

| Route | Build, ms | Length | Time | Footprint after |
|---|---|---|---|---|
| Walking, Upper Town -> Victory Square | 159 | 2.0 km | 26 min | 21.6 MB |
| Cycling, railway station -> National Library | 417 | 9.4 km | 40 min | 23.0 MB |
| Driving, railway station -> National Library | 135 | 9.6 km | 13 min | 23.1 MB |
| Driving, Minsk -> Barysaw | 379 | 74.8 km | 65 min | 24.4 MB |

### The phone link in the simulator

Checked on a paired iPhone 18 Pro Max and Apple Watch Series 12 simulators: the lists of maps and of
bookmarks from the phone, bookmarks and a track sent to the watch, the phone's route shown on the
watch and its navigation (turn, distance, time) in the watch's banner. The simulators emulate a
Bluetooth link of about 130 KB/s and queue everything behind a file transfer: after a 105 MB map
transfer started, messages waited 16 minutes. The watch's `wcd` then received the file but never
passed it to the app, so map transfer has to be checked on a real watch. Until then maps are copied
to the simulator with `iphone/Watch/scripts/copy_maps_to_simulator.sh`.

### Maps downloaded on the watch

In the simulator (the Mac's network), Austria_Carinthia (57.6 MB) was found by its Russian name,
downloaded from the Organic Maps servers, checked and shown in seconds, with its trails nearby. The
catalog's names, `data/countries-strings` for 42 languages, add 5.3 MB to the watch app.

### Navigation and map styles in the simulator

Lendkanalweg in Klagenfurt as a cycling route on the watch: 4.2 km, 17 min, 442-454 m with 7 m up and
13 m down, built with its turn hints in a few hundred milliseconds. Riding it with simulated
positions, the turn panel counted down to the next turn with the turn after it, and the remaining
time, distance, arrival and progress followed. The outdoors and dark styles switch at once, with the
dark symbols. Taps on the wrist cannot be felt in the simulator.

### Terrain in the simulator

The terrain of Carinthia, three blocks of 48.7 MB, was downloaded on the watch from the Organic Maps
servers, checked and shown with the outdoors style: contour lines with their heights and the hill
shading of the Karawanks. Release build in the Apple Watch Series 12 simulator (the Mac's CPU), the
map and the terrain warm: the terrain adds 2-3 ms to a tile at zooms 11-16, which takes 0-2 ms
without it.

### Other watch map engines (December 2026)

No engine runs maps on the Apple Watch for other apps: watchOS has no Metal or OpenGL for them,
MapLibre closed watchOS support as out of scope, Mapbox offers static images only, and MapKit shows
only Apple's online maps (no `MKTileOverlay` on watchOS, no offline maps for apps). The offline watch
apps draw their own maps on the CPU: WorkOutDoors ("created from scratch", vector OSM maps on the
watch) and Pedometer++ (its own SwiftUI tile engine), as `cpu_render` does; the Komoot watch app keeps
a 3 km corridor of the route offline and recalculates routes online only. On Wear OS, Mapsforge or
MapLibre with BRouter do run on watches (GlanceMap), but none of them reads `.mwm`: they would need
their own data and downloads. OM's own drape on OpenGL ES would run there, but the Wear OS app takes
`cpu_render` on Canvas to share the watch renderer with watchOS; see [WEARABLES_WEAROS.md](WEARABLES_WEAROS.md).
