# 01. Shared C++ core and CPU renderer: architecture and code quality

Reviewer scope: `libs/wearable/` (incl. tests, `watch_core_bench`), `libs/cpu_render/`, the bridges
(`iphone/Watch/WatchCoreApi/*.mm`, `android/wear/src/main/cpp/.../core/*`), related CMake/Xcode, and how
the Swift and Kotlin apps use the core. Branch `wearables` at 8f941b8e, base 328293b3. Read-only review.
Path shorthands: `S/` = `iphone/Watch/WatchApp/`, `K/` = `android/wear/src/main/java/app/organicmaps/wear/`.

Scale: `libs/wearable` ~6.5k lines + ~4.3k test lines, `libs/cpu_render` ~1.6k + 0.4k tests.
The bridges hold another ~7.5k lines: iOS `MWMWatchRouter.mm` 1313, `MWMWatchMap.mm` 821, `WatchCanvas.mm` 390;
Android `WearRouter.cpp` 523, `WearMap.cpp` 553, `WearRouterJni.cpp` 492, `WearMapJni.cpp` 446, others.

`libs/platform/location_service/` is upstream code and the branch does not change it (`git diff 328293b3 wearables
-- libs/platform` touches only `platform_ios.mm`, `socket_apple.mm` and a test). Neither watch uses it.
It is out of scope from here on.

Legend: **V** = verified in code by reading it, **I** = inferred (the mechanism was read, the effect was
not run or measured). Severity: P0 crash/data loss/wrong guidance, P1 wrong result or big UX/perf/battery
cost, P2 quality/maintainability, P3 nit/idea.

## 1. Architecture as it is

```
Swift app (iphone/Watch/WatchApp)            Kotlin app (android/wear/.../wear)
  MapModel / Navigator / Workout*              MapRenderer / Navigator / Guide / Workout*
        |  ObjC objects                               |  JNI, little-endian byte buffers
  WatchCoreApi/*.mm  (ObjC++ bridge)            wear/src/main/cpp/core/*.cpp (C++ "bridge")
        \_____________________  ______________________/
                              \/
  libs/wearable: WearableFramework (maps, viewport math, tiles, label placement, user layer),
     RouteBuilder (IndexRouter/TrackRouter/AbsentRegionsFinder), Guidance/RouteFollower, LoopGenerator,
     PlaceSearch (search::Engine), PlaceInfo, MapsCatalog, SubwayLayer, power_policy, workout_* , personal_pace …
  libs/cpu_render: TileRenderer -> DisplayList (areas/lines/hillshade image + overlay candidates),
     OverlayPlacer (screen-space labels), hillshade; also compiles drape_frontend/stylist.cpp etc.
```

Threading contract as implemented. "Not thread safe" means each object belongs to one queue.
- WearableFramework belongs to the render queue (iOS `MapModel.queue`, Android render `HandlerThread`).
  The iOS main thread also calls its pure math (`MapModel.swift:350-352`).
- RouteBuilder and Guidance belong to the router queue (iOS `Navigator.queue`, Android `RouterThread`
  single executor). It reads the same `DataSource` concurrently, and `MwmSet` is mutex-protected.
- Pace bands are read cross-thread under `_paceMutex` / `m_guidanceMutex`.
- The global state set through static methods: transliteration and the measurement units.

## 2. Findings

### CORE-01 P1: The watch's router is never cleared, so it keeps stale map handles and graph caches (V mechanism, I effect)
- Evidence:
  - `libs/wearable/route_builder.cpp:79-85`: `SetCountries` resets `m_router` only when the list of
    country names changes: `if (countries == m_countries) return;`.
  - `route_builder.cpp:228-231` reuses `m_router` across all builds.
  - Nothing in `libs/wearable` calls `IndexRouter::ClearState()` (`grep ClearState libs/wearable` is empty). The phone calls it from
    `routing_session.cpp:69,161,237` and `async_router.cpp:274`.
  - `index_router.cpp:376-380`: `ClearRouteCalculationState()` is what calls `m_dataSource.FreeHandles()`
    and clears `m_roadGraph`.
  - Both apps send only names: `Navigator.swift:215`, `RouterThread.kt:105-108` (`if (maps != countriesSent)`).
- Why it matters:
  - After a map update, the country names stay the same while the file and `MwmId` change. The router
    keeps `IndexGraphLoaderImpl::m_graphs` and the routing `MwmDataSource` handles of the old mwm.
  - Routes then use the old data, the deleted file stays open (its disk space is not freed), and the graphs
    of every region ever routed through stay in RAM for the app's lifetime, on a ~1-2 GB device.
  - Upstream never runs this path, so it is untested.
- Fix:
  - Give `RouteBuilder::OnMapsChanged()` (or `SetCountries(names, versions)`) the job of resetting `m_router`
    whenever any registration changes.
  - Call `m_router->ClearState()` when guidance ends, on a memory warning, and after a loop search.
  - Add a test that registers a map, builds, re-registers the same country with another version and builds again.
- Confidence: high on the mechanism, medium on the visible symptom (stale data and memory, probably not a crash).

### CORE-02 P1: The platform contract leaks: about 30 policies are implemented twice, in Swift and in Kotlin (V, sub-audit plus spot checks)
WEARABLES_STATUS.md admits three of them: the rebuild policy, the auto-pause ticker and pace saving. The
full list is much longer. Selected rows (S = `iphone/Watch/WatchApp/`, K = `android/wear/src/main/java/app/organicmaps/wear/`):

| Policy | Swift | Kotlin | State |
|---|---|---|---|
| Reroute backoff 10/30/60/120 s, retry after 50 m, approach vs route rebuild | S/Navigator.swift:53-54,1195-1205,1281-1284 | K/route/Guide.kt:208-222,318,325 | match, written twice |
| Auto-pause ticker 2 s, pause timestamp | S/Navigator.swift:613-624 (`setPaused(true, at: .now)`) | K/route/WorkoutEvents.kt:47-58,132-136 (`min(now, lastPositionAt + SILENT_MS)`, `SILENT_MS = 15_000`) | **differ** (CORE-04) |
| Sample recorder 5 s / 25 m / cap 2000, keep every other | S/WorkoutSummary.swift:310-338 | K/route/Recorder.kt:13-37 | match |
| History: keep 30, thin to 600 points, file schema | S/WorkoutSummary.swift:103-160 | K/route/WorkoutHistory.kt:39-95 | numbers match, **format differs** (CORE-05) |
| Summary distance, when a workout is saved | S/Navigator.swift:801-817 | K/route/Workout.kt:156-181 | **differ** |
| Calories fallback, max HR by age | S/WorkoutSummary.swift:20-28, WorkoutSession.swift:45-51 | none (MetricPages.kt:20, MapSettings.kt:46) | **Android lacks** (CORE-06) |
| Health activity type | S/WorkoutSession.swift:96-101 | K/route/WorkoutSensors.kt:208-214 | **differ** |
| Remaining ascent (5 m noise), altitude at distance | S/Navigator.swift:999-1008,1210-1228 | K/route/Route.kt:72-95 | match; core `route_ahead::GetAscentBetween` exists and is ignored |
| Ahead banner (100 m / -20 m, 6 s), daylight and pace cadence 60 s, stop banner 4 s | S/Navigator.swift:852-940,56 | K/route/Ahead.kt:73-110, Guide.kt:256-324 | match; pace keys differ (`WatchPace.foot` vs `pace.foot`) |
| Back-to-start 50 m / 50 points, loop 30 m | S/Navigator.swift:747-776,308-314 | K/route/Navigator.kt:191-196,344-363, WayDone.kt:64-81 | match, input differs (throttled vs raw points) |
| Auto-zoom by speed, glide, beam, day/night 60 s | S/MapModel.swift:72-125,931-936 | K/map/MapModel.kt:767-808 | match (camera policy) |
| Short workout < 400 m | reads core `kShortWorkoutMeters` | K/route/WorkoutSummary.kt:62 hardcodes 400 | match now, will drift |
| Chart smoothing (120 pts, 60 s HR / 30 s speed / 50 m alt) | S/WorkoutSummary.swift:83-98,530-556 | K/ui/WorkoutCharts.kt:36-120 | match, first-sample edge differs |
| Voice locale choice | S/VoiceGuide.swift:34-49 | K/route/VoiceGuide.kt:148-162 | Kotlin has zh-Hans/Hant, nb aliases, en fallback; Swift lacks them |
| Close-turn display 400/150/60 m + 8 s | none | K/route/Route.kt:24-30, Guide.kt:40-45 | Android only |

- Why it matters:
  - The owner wants parity first and then a split into a new app. Every change to guidance or workout
    behaviour now costs two implementations and two test suites (XCTest is absent, Kotlin unit tests exist).
  - The C++ guidance simulations (`guidance_simulation_tests.cpp`) do not cover the rebuild policy, so they cannot protect it.
- Fix: add two thin, testable C++ state machines to `libs/wearable`, driven by time and positions only,
  with no timers inside. The platforms keep the timers and feed `Tick(now)`.
  - `NavigationSession` owns `Guidance`. It covers the reroute backoff, the approach rebuild, the banner
    timing (ahead, stop, daylight, close turn), pace saving, `PositionAccumulator` and "should rebuild now?".
  - `WorkoutSession` covers `AutoPause` with the pause timestamp, `Laps`, `BackAtStart`, the recorder
    throttle, the summary distance/energy/max-HR fallbacks, the short-workout rule, and a history
    serializer with thinning.
  - Keep the constants in core. Do this before W6/W7 and before step 13+ add more platform logic.

### CORE-03 P1: The C++ "bridge" logic is written twice, as ObjC++ and as JNI C++ (V)
- Evidence:
  - `android/wear/src/main/cpp/.../core/WearRouter.hpp` says of itself:
    "What MWMWatchRouter does on watchOS: builds a route … keeps it in a wearable::Guidance".
  - `WearMap.hpp` likewise: "as MWMWatchMap is on watchOS".
  - Duplicated pieces: kept route + approach, paces, `PositionAccumulator`, trail and loop result shaping,
    label placement throttling (`kLabelsIntervalSeconds = 0.15` in `MWMWatchMap.mm:62` and `WearMap.cpp:28`),
    fallback tile levels (`kMaxLevelsUp = 3`, `MWMWatchMap.mm:720`), tap picking (`PlaceAt`), regions outline.
  - Duplicated constants: `kChartPoints/kRouteChartPoints = 120`, `kPacePoints = 1000`, `kMaxTrails = 30`,
    search `kViewportMeters = 5000`. `kMaxLoops = 3` is in JNI but on iOS in Swift (`Navigator.swift:518`).
    Missing HR is `rate > 0` on iOS and NaN in JNI.
  - The tile cache is adaptive (12-24 by `os_proc_available_memory`) on iOS and fixed at 24 on Android.
- Why it matters:
  - About 2.5k lines of pure C++ logic exist twice, outside `libs/wearable`, with no C++ tests (bridges
    are untested), and outside the core's review rules.
  - It is the biggest obstacle to the planned split: the new app needs both copies or a rewrite.
- Fix:
  - Promote `WearRouter` to `libs/wearable/watch_router.{hpp,cpp}` (renamed, and its byte writers kept out).
  - Promote the platform-neutral half of `WearMap` (tile scheduling, label throttle and shift, fallback
    levels, picking) to `libs/wearable/watch_map.{hpp,cpp}`.
  - Make `MWMWatchRouter.mm` / `MWMWatchMap.mm` and the JNI files thin adapters, add C++ tests for the
    promoted classes, and move the constants into them.

### CORE-04 P1: Auto-pause differs: Kotlin backdates the pause and hardcodes the core's silent time wrongly for bicycles (V)
- Evidence:
  - `libs/wearable/workout_events.cpp:13-16`: `m_silentSeconds(bicycle ? 10 : 15)`.
  - `K/route/WorkoutEvents.kt:54,136`: `onPaused(true, min(now, lastPositionAt + SILENT_MS))` with
    `SILENT_MS = 15_000L` for every activity.
  - `S/Navigator.swift:620` pauses at `.now`, with no backdating.
- Why it matters: moving time and pace differ between watches for the same ride. A bike pause is
  backdated 5 s too late on Android, and iOS counts the silent 10-15 s as moving time.
- Fix: `AutoPause::Tick` should return the pause timestamp (the last movement + silent seconds). Both
  apps then use it, and the copy in Kotlin goes away.

### CORE-05 P2: Persistence formats are per platform and incompatible (V via sub-audit)
- Evidence:
  - Workout history: Swift writes Codable JSON `<epoch s>.json` with `routeType` Int, Apple reference-date
    doubles, objects per sample and `pausedSeconds` (`S/WorkoutSummary.swift:103-160`).
  - Kotlin writes `<epoch ms>.json` with enum names, parallel arrays, a `free` flag and no paused time
    (`K/route/WorkoutHistory.kt:39-95`).
  - Bookmarks: a Swift plist versus a Kotlin custom LE binary (`K/library/Collection.kt:74,112`). Kotlin
    dedupes on save, Swift appends duplicates.
  - The JNI already links `kml` (`android/wear/src/main/cpp/CMakeLists.txt:27`).
- Why it matters: there is no migration, sync or export path between apps or into the planned own app.
  Each schema change has to be made twice.
- Fix: define one schema in core:
  - workout history as a `kml`-like binary or JSON with a version field, serialized in C++;
  - user marks and tracks as `kml` binary (`libs/kml/serdes_binary`) or GPX, which OM already writes.
  - Do this before the user base grows; a format migration later costs more.

### CORE-06 P2: Core features that Android never binds (V)
- `workout_energy` (calorie fallback) and `workout_analysis::GetMaxHeartRate` have no JNI binding:
  `grep -n "Energy\|MaxHeartRate" android/wear/src/main/cpp` is empty, and `K/ui/MetricTiles` /
  `SummaryScreens.kt:293` leave the zones empty with a hint.
- Fix: bind them, or better, move them under `WorkoutSession` (CORE-02) so that no platform can skip them.

### CORE-07 P1 (perf/battery): The labels are placed again on every frame while the map turns or zooms, with full copies of the overlays (V mechanism, I magnitude)
- Evidence:
  - `MWMWatchMap.mm:692-708`: the shift shortcut applies only when `SameScale` holds, and `SameScale`
    requires the same heading and zoom.
  - During navigation with the compass, the heading changes nearly every frame, and so does the zoom
    during zoom animations.
  - `wearable_framework.cpp:461`: `turnedOverlays.emplace_back(it->second)` copies every overlay of
    every visible tile: 3 `std::string`s and a `FeatureID` with its `shared_ptr<MwmInfo>`.
  - `overlay_placer.cpp:98-118`: it builds a candidate vector and runs a `stable_sort` per call.
  - `overlay_placer.cpp:34-50`: the collision test is linear over all placed rects, O(N²).
  - Text is measured per candidate (CoreText calls are cached in `WatchCanvas.mm:232-247`).
- Why it matters: navigation is the main screen and it is heading-up. Placement can dominate the frame
  and cost battery. The signposts (`MWMWatchMap.mm:66-69`, "Labels") exist for Instruments, but no
  numbers are recorded in the docs.
- Fix:
  - Extend the 0.15 s shortcut to small heading deltas: rotate the placed positions about the anchor,
    keep the labels upright, and rotate path-text angles. Do the same for small zoom deltas.
  - Pass a rotation into `OverlaySource` instead of copying the overlays.
  - Use a uniform grid for the collisions, and cache the sorted candidates per tile set.
  - Measure with `watch_core_bench` extended per CORE-24.

### CORE-08 P2 (perf): A turned or offset viewport renders the tiles of a bounding square about 2.9× the screen area (V)
- Evidence: `wearable_framework.cpp:349-362`. Any heading, and also `m_centerOffsetPx != 0`, which is always
  set while navigating, switches to a square of side `2*hypot(dx,dy)`. `GetVisibleTiles` at
  `wearable_framework.cpp:378-406` lists every tile of that square.
- Why it matters: navigation (heading-up and offset) renders and caches many tiles that never appear
  on the screen. That costs CPU, the tile-cache pressure, and with it the eviction churn.
- Fix: keep the square for the coordinate space, but drop the tiles whose rect does not intersect the
  rotated screen quad (a 4-point polygon test). Expect 30-50% fewer tiles.

### CORE-09 P2 (perf): The user layer projects every point of every track on every frame (V)
- Evidence: `user_layer.cpp:184-222`. `AddLine` calls `toScreen` (a `std::function` that does trig) for each
  point, and only then computes the bounds and clips. There is no culling in mercator before the
  projection and no simplification by zoom.
- Why it matters: the phone's lists can bring dozens of tracks of 10k+ points. Each frame of a drag,
  glide or rotation pays O(all points).
- Fix: store each line's mercator bbox and skip the lines outside the inflated viewport. Keep
  per-zoom-bucket simplified copies (Douglas-Peucker in mercator) and project only those. Pass a
  transform struct instead of `std::function`.

### CORE-10 P2: Route building and guidance share one serial queue, so the guidance freezes during a rebuild or loop search (V mechanism)
- Evidence:
  - iOS: `Navigator.swift:1072-1085` sends `router.update(with:)` to the same `queue` as the builds
    (`MWMWatchRouter.h:168-170`: "call it from one serial queue").
  - Android: `RouterThread.kt:19` uses a single executor, and `Guide.kt:156-175` skips positions while
    `isUpdating`.
  - A build may take `kBuildTimeoutSeconds = 30` (`route_builder.cpp:46`). Trail and composition lookups
    run on the same queue.
- Why it matters: during a reroute the rejoin arrow, the back-on-route notice and the distance stay frozen
  for up to 30 s. During a loop search (CORE-11) it can be minutes.
- Fix: split `Guidance` (cheap, on its own serial queue or under a mutex) from `RouteBuilder` (slow, its
  own queue). Hand a new `shared_ptr<Route>` to the guidance atomically when the build finishes.
  CORE-02's `NavigationSession` is the natural owner of that swap.

### CORE-11 P2 (battery): The loop search has no overall time budget (V)
- Evidence:
  - `route_generator.cpp:225-275`: 6 bearings (`kBearings`) × 2 tries (`kTriesPerBearing`).
  - Each try is a `RouteBuilder::Build` that resets the delegate with a 30 s timeout
    (`route_builder.cpp:434-435`).
  - A timeout is converted to RouteNotFound, which stops only that bearing.
- Why it matters: the worst case is 12 × 30 s of full CPU on a watch, and it blocks guidance (CORE-10).
- Fix: one deadline for the whole search (e.g. 45-60 s) that each `Build` shares (pass the remaining
  time). Stop early when `n` acceptable loops are found. Build bearings in order of promise.

### CORE-12 P2 (memory): Country data is loaded up to three times, and the core has no trim API (V)
- Evidence:
  - `countries.txt` is parsed into a `CountryTree` in `maps_catalog.cpp:30`, `route_builder.cpp:94` and
    `place_search.cpp:70`.
  - `CountryInfoGetter`/`Reader` (packed_polygons with its own cache) is created in `maps_catalog.cpp:138`,
    `route_builder.cpp:91` and `place_search.cpp:65`.
  - iOS `trimCaches` (`MWMWatchMap.mm:756-762`) and Android `onTrimMemory` (`MapActivity.kt:139-141`)
    evict only tile bitmaps.
  - Untouched by either: the overlay cache (48 tiles), the `MwmSet` caches, `TerrainProvider::ClearCache()`
    (it exists, `terrain_provider.hpp:32`), `search::Engine::ClearCaches`, and the router graphs (CORE-01).
- Why it matters: watchOS kills an app over its memory limit without a warning (the code says so,
  `MWMWatchMap.mm:33-35`). Wear OS low-RAM devices do the same.
- Fix:
  - A `wearable::CountriesData` (tree, affiliations, info getter) created once and shared by catalog,
    router and search.
  - `WearableFramework::TrimMemory(level)` that clears the overlays, `m_dataSource->ClearCache()`, the
    terrain cache and the subway schemes, plus `RouteBuilder::TrimMemory()` and `PlaceSearch::ClearCaches()`.
  - Call it from both apps' memory hooks.

### CORE-13 P2 (bug, iOS): The user's "Latin letters" setting is lost on every launch (V)
- Evidence:
  - `MapModel.swift:404` calls `MWMWatchMap.setTransliteration(transliteration)` on main.
  - Then `MapModel.swift:433`, on the render queue, constructs `MWMWatchMap`, and `wearable_framework.cpp:57-59`
    runs `Transliteration::Instance().Init(...); SetTransliteration(false);`.
  - `didSet` does not fire in `init`, so nothing applies it again.
  - Android is probably fine: it applies the setting from a diff of settings (`MapRenderer.kt:482-486`).
    Verify that the first diff runs after `nativeCreate`.
- The root cause: process-global state (transliteration mode, `settings::kMeasurementUnits`) set behind
  an instance API, and the constructor overrides it.
- Fix: remove `SetTransliteration(false)` from the constructor and make both settings constructor `Params`.
  Or keep them static and let the apps apply them after construction. Add a test.

### CORE-14 P2 (layering, upstream, split blocker): The core compiles sources of higher layers (V)
- Evidence:
  - `libs/cpu_render/CMakeLists.txt` compiles `drape_frontend/stylist.cpp`,
    `drape_frontend/relations_draw_info.cpp` and `drape/color.cpp`.
  - `libs/wearable/CMakeLists.txt` compiles `map/relation_track.cpp`, and `route_builder.cpp:3` includes
    `"map/relation_track.hpp"`.
  - The watch's pbxproj compiles the same files again.
  - `docs/WEARABLES.md:40-41` claims they "never depend on `drape`, `drape_frontend`, `shaders` or `map`".
    True for linking, false for the sources (seams 1 and 9 at `WEARABLES.md:302-330` admit it).
- Why it matters: any binary that links `wearable`/`cpu_render` together with `map` or `drape_frontend`
  gets duplicate symbols or a silent ODR violation. The planned own app (phone map on drape plus watch
  features such as loops, workouts and the user layer) is exactly such a binary.
- Fix: do seam 1 (`stylist` to `indexer/feature_stylist`, colors to `drape`-free `coding`/`indexer`) and
  seam 9 (relation-track geometry out of `map`) before the split. They are upstreamable on their own.

### CORE-15 P2: Three build descriptions of the same core (V)
- Evidence:
  - CMake: `libs/wearable/CMakeLists.txt`, `libs/cpu_render/CMakeLists.txt`.
  - The per-lib Xcode projects (`iphone/Watch/scripts/build_core.sh:20` builds `xcode/<lib>/<lib>.xcodeproj`).
  - A hand-kept file list in `iphone/Watch/Watch.xcodeproj/project.pbxproj`: 46 refs into `libs/wearable`,
    7 into `cpu_render`, plus `descriptions/loader.cpp`, `editor/opening_hours_ui.cpp`, the `drape_frontend`
    files and `map/relation_track.cpp`.
  - It has drifted before: "`run_core_tests.sh` no longer linked" (WEARABLES_STATUS.md).
- Fix: add `xcode/wearable/wearable.xcodeproj` and `xcode/cpu_render/...` static-lib targets like the other
  libs, or generate the pbxproj list. At minimum, a CI script that compares the CMake `SRC` with the pbxproj refs.

### CORE-16 P2 (upstream): The shared routing and base changes are not in the seams list (V)
- Evidence: `git diff 328293b3 wearables --stat -- libs/` changes the following, and none of them is in
  `WEARABLES.md` "Changes to existing upstream files":
  - `routing/edge_estimator.cpp` (`RoutePreferences`: prefer flat ×3 climb penalty, prefer paved ×2 for
    `Dirty`), `routing/routing_options.*`;
  - `routing/index_router.cpp` (resets the last-route cache when preferences change; `ContainsFile` guard);
  - `routing/fake_ending.cpp` (exact junction for clamped projections);
  - `routing_common/pedestrian_model.cpp` (sac_scale path speed factors 0.3/0.65, 0.13/0.4);
  - `routing_common/vehicle_model.cpp` (surface factor from the full 3-level type);
  - `base/sunrise_sunset.*` (civil dusk).
- Why it matters: these change routes on the phone too, and upstream would need
  `routing_integration_tests`/`routing_quality_tests` runs, which CI excludes.
- Fix: list them as seams 11-16, one upstreamable commit each, with the quality-test results attached.
  Decide which ones stay fork-only.

### CORE-17 P2: Hand-rolled parsers duplicate existing ones (V)
- `overlay_placer.cpp:61-84` parses `symbols.xml` with `string_view::find` (attribute order and quoting assumed).
- `subway_layer.cpp:41-80` parses `transit_colors.txt` by hand. `drape_frontend/color_constants.cpp`
  already parses it, and the repo uses `glaze` (`libs/storage/CMakeLists.txt:75`) and `pugixml` (linked on
  the watch).
- Fix: use pugixml and glaze. For the transit colors, move the loader below `drape_frontend` as part of seam 1.

### CORE-18 P2: The JNI byte layouts have no shared schema and no round-trip test (V)
- Evidence:
  - About 11 Kotlin readers use `ByteBuffer…LITTLE_ENDIAN`: `route/Navigation.kt:77`, `Trail.kt:33,59,84`,
    `Ahead.kt:55`, `map/TileRasterizer.kt:26`, `maps/Catalog.kt:53,59`, `library/Collection.kt:74,112`,
    `route/Navigator.kt:334`.
  - The C++ writers (`WearRouter.cpp:33 RouteWriter`, `WearMap.cpp WriteDisplayList/WriteUserFrame`) refer
    to the readers only by comments ("see NavigationState.read in Kotlin").
  - The Kotlin unit tests cannot load the native library.
- Why it matters: a field added on one side shifts every later field silently. That is wrong guidance
  data with no crash.
- Fix: a version/magic byte per buffer, and a C++ test that pins each layout with golden bytes, mirrored
  by a Kotlin test over the same golden files. Or adopt FlatBuffers (already in 3party? Fable to check),
  or keep JNI objects for the low-rate calls.

### CORE-19 P2: Ownership by raw handles and order conventions (V)
- `MWMWatchRouter.mm:409,467-470` keeps `DataSource * _dataSource = &map.framework.GetDataSource()` without
  retaining `map`. It is safe today only because both objects live for the app's lifetime.
- Android: `AppSession.kt:188-195` relies on releasing the router before the renderer, and
  `RouterThread.kt:84-92` waits at most `RELEASE_WAIT_S = 2` s. A build that is not cancelled in time
  (trail lookups and composition are not cancellable) outlives the `DataSource`, and the result is a
  use-after-free.
- Fix: the router retains the map (iOS: a strong property; JNI: `shared_ptr<WearableFramework>` held by
  both). Cancel and join without a timeout before destroying the map.

### CORE-20 P2 (robustness): `RegisterMaps` has no per-file isolation (V code, I risk)
- `wearable_framework.cpp:78-113`: `RegisterMaps` → `DataSource::RegisterMap` → `CreateInfo` → `MwmValue`,
  which throws on a truncated or unreadable file (`data_source.cpp:159-179`). Nothing catches it.
- CLAUDE.md: "`Framework::RegisterAllMaps()` must survive broken map files … logged and skipped". The
  watch's startup scan is the analogue: one bad `.mwm` in the maps folder would crash the app at every launch.
- Downloads go through `.tmp` and a hash check (`MapDownloadWorker.kt:55-66`), so the risk is low.
  Maps sent from the phone and the iOS transfer path were not checked.
- Fix: a try/catch of `RootException` per file in `RegisterMaps` only, LOG and skip (allowed by policy).
  Fable: check how the phone's `RegisterAllMaps` survives today (`libs/map/framework.cpp:709-735`,
  `storage::RegisterAllLocalMaps`).

### CORE-21 P2: Test-coverage gaps (V)
- `cpu_render/tile_renderer.cpp` (835 lines, all style decisions) has 2 tests, `TileRenderer_TileRect`
  and `TileRenderer_OffsetPolyline`. Untested:
  - coastline skipping, 3D buildings, relation stripes, path-text limits;
  - the min font, background, terrain-off for vehicle styles.
  - The planned SVG golden backend (`WEARABLES.md` roadmap) does not exist.
- 6 test files hold real-map tests gated on `OMIM_ROUTE_MAP`/`OMIM_LOOP_MAP`: `guidance_simulation`,
  `personal_pace`, `route_ahead`, `route_builder` (7 tests), `route_generator`, `subway_layer`. CI does
  not set them, so they never run in CI.
- No tests for: re-registering the same country with a new version (CORE-01), the bridges'
  pure-C++ logic (CORE-03), the JNI layouts (CORE-18), concurrency (no TSan job), or memory ceilings.
- Fix:
  - an SVG or hash golden-image test per style on `minsk-pass.mwm`;
  - check in a small cut of the Carinthia map (or reuse the test data generator) so the real-map tests run in CI;
  - a TSan desktop run of `wearable_tests` with a router thread and a render thread.

### CORE-22 P3: Hillshade cost per tile (V mechanism)
- `hillshade.cpp:109-182`, called from `tile_renderer.cpp:584`:
  - per tile it computes the normals over the 1.6×1.6 read rect (`kTerrainReadScale`, `tile_renderer.cpp:53`),
    about 2.56× the tile's area;
  - it rasterizes a 256² float grid with `kShadeDownscale = 2` and a 512 px tile;
  - it iterates every cell of each intersecting raster patch and tests each triangle's bbox;
  - it returns a 256 KB RGBA image per tile. The work is redone per tile and zoom, with no caching of
    normals per terrain block.
- Fix (if measurement shows it matters): skip the shade below a zoom, cache normals per block per zoom,
  clip the patch cell ranges to the tile before iterating, and produce A8 alpha instead of RGBA (the
  shade is grey only: `pixel[0]=pixel[1]=pixel[2]`).

### CORE-23 P3: `RouteFollower` scans the whole polyline with haversine on every fix (V)
- `route_follower.cpp:169-213`: `GetDistanceToRoute` and `GetRejoinPoint` loop over all points with
  `DistanceOnEarth`, and recompute the cumulative lengths each call. That is fine for a few thousand
  points, wasteful for 200 km rides at 1 Hz.
- Fix: use the route's `FollowedPolyline` segment distances, a windowed search around the current
  iterator, and squared mercator distance scaled once per latitude.

### CORE-24 P3: `watch_core_bench` is stale (V)
- `watch_core_bench.cpp:1-5` measures the step-1 feasibility work: stylist plus geometry decoding. It
  does not measure `TileRenderer`, hillshade, `OverlayPlacer` or the user layer.
- It is not a CMake target. It is built by `build_and_run.sh` with a hand-listed `stylist.cpp`.
- Fix: bench the real pipeline per zoom (`RenderTile`, `PlaceOverlays` with a heading, `GetUserFrame`
  with N tracks) and record numbers per device in the docs. That gives CORE-07, 08, 09 and 22 a baseline.

### CORE-25 P3: Small API and code nits (V)
- `OffsetPolyline` (`tile_renderer.cpp:763-778`) reads `points[i+1]` for a 1-point input. It is public in
  the header, and the internal callers pass ≥2 points (`MakeParts` flush, `tile_renderer.cpp:519`).
  Add `ASSERT_GREATER_OR_EQUAL(points.size(), 2)`.
- `RouteBuilder::Build*` calls `m_delegate.Reset()` (`route_builder.cpp:146,297,397,434`). A `Cancel()` that
  arrives just before `Reset()` is lost. Use a generation counter or reset at the end.
- `WearableFramework::PlaceOverlays` does a list `remove` and `push_front` per tile per frame
  (`wearable_framework.cpp:451-452`). That is O(48) and fine, but an index map would be cleaner.
- `SetImperialUnits` writes `settings.ini` (`wearable_framework.cpp:274-278`) on every call. It is a
  static that changes what the whole process formats.
- `Platform()` on the watch sets `batteryMonitoringEnabled = YES` (`platform_ios.mm`, the
  `PlatformDevice` alias). It is harmless but always on.

### CORE-26 P2 (split/upstream): `android/wear` is a rewrite of an upstream module (V)
- At the merge base, `android/wear` already existed upstream: 69 files, a phone-navigation companion
  (`MainActivity.kt`, `NavigationStateSource.kt`). The branch has 359 files, and upstream CI already
  builds `:wear` (`.github/workflows/android-check.yaml:147,181`).
- Every upstream merge that touches that module will conflict. Upstreaming the watch app as `android/wear`
  would replace their app.
- Fix: decide now whether to move the fork's app to a new module (`android/watch`), or to keep upstream's
  companion as a mode. It matters for the split too.

### CORE-27 P3: Docs disagree with the code (V)
- `WEARABLES.md` §`libs/wearable` says the facade does "render and cache tiles". The core caches only
  overlays (`wearable_framework.hpp:180-181`); the tile images are cached by the platforms.
- `WEARABLES.md:40-41` "never depend on drape…" — see CORE-14.
- The seams list misses the routing and base changes (CORE-16).
- WEARABLES_STATUS.md lists 3 Swift-only policies. CORE-02 shows about 30 duplicated ones, some of them
  already divergent.

## 3. What is good: keep it

- **The `DisplayList` contract** (`display_list.hpp`): the platforms rasterize, the core only produces data,
  and text shaping stays native, so no FreeType or HarfBuzz is bundled. Labels are placed in screen space
  and stay upright. This is the right design for watches.
- **Reuse of the upstream engines, not reimplementation**: `IndexRouter`, `TrackRouter`,
  `AbsentRegionsFinder`, `RulerRouter`, `search::Engine`, `Route::MoveIterator`, `TerrainProvider`,
  `df::Stylist`. The routes match the phone's routes.
- **Guidance quality is tested**: `guidance_simulation_tests.cpp` (13 tests: noise, dropouts, detours,
  out-and-back rejoin, standing beside the route, approach, real-map walk) and `route_follower_tests.cpp`
  (11). The off-route hysteresis constants are documented with their sources (`route_follower.cpp:20-100`).
- **Error handling follows CLAUDE.md**: ASSERTs for developer invariants, `CHECK` only where it fits
  (`wearable_framework.cpp:163`, `personal_pace.cpp:64`), and try/catch only around optional resources
  (`maps_catalog.cpp:34-43`, `subway_layer.cpp:45-52`). No defensive bloat.
- **Bounded router work**: the 30 s build timeout is turned into a "not found" result (`route_builder.cpp:44-56`).
- **Memory-aware tile cache on iOS**: `os_proc_available_memory` / 4, 12..24 tiles (`MWMWatchMap.mm:33-58`).
  The label shift between placements (`MWMWatchMap.mm:685-705`). The signposts for Instruments.
- **`power_policy` as a pure function** of `PowerState` with tests, and `StationaryDetector` refusing
  "stationary" without motion data (`power_policy.hpp:85-90`). Keep that shape when you add CORE-02's sessions.
- **Seams are documented** as small upstreamable commits (`WEARABLES.md:302-330`), and `platform_ios.mm`
  is adapted with an alias rather than a forked file.
- **Clean dependency direction**: nothing in `libs/` includes `wearable`. Only the watch bridges do.

## 4. Open questions Fable can settle with a targeted read

1. CORE-01, the exact symptom after a map update. Read `libs/routing/index_graph_loader.cpp:75-170`
   (does `GraphAttrs` keep an `MwmHandle`?), `libs/routing/data_source.hpp` (`MwmDataSource::GetHandle`, `FreeHandles`)
   and `libs/indexer/mwm_set.cpp:57-110` (what happens to old handles on re-register). Is it stale data,
   a leak, or a crash?
2. CORE-07 magnitude. Are there recorded signpost numbers? Read `iphone/Watch/README.md` and
   `docs/WEARABLES.md` ("power" and "bench" sections). If not, ask the user for an Instruments trace while
   navigating heading-up.
3. CORE-13 on Android. Read `android/wear/src/main/java/app/organicmaps/wear/map/MapRenderer.kt:440-500`.
   Is the initial `old` settings object the defaults, so that a stored `transliteration=true` is applied
   after `nativeCreate`?
4. CORE-18. Is there a FlatBuffers or protobuf library in `3party/` that both CMake and Gradle can use?
   Otherwise, golden-byte tests.
5. CORE-20. Can maps arrive on iOS other than through `MapDownloader.swift` (phone transfer:
   `iphone/Maps/Core/Watch`, `WatchConnectivity` file receive) and land under a `.mwm` name before being
   verified? Read the receive handler.
6. Thread safety of `MapModel`'s main-thread use of `map` (`MapModel.swift:350-352,473,536,591,616`) while
   the render queue calls `setLargeFont`/`setStyle`. Do `ToScreen`/`FromScreen` read only immutable state?
   They read `m_renderer->GetTileSizePx()` → `m_params.m_visualScale`, which never changes, so likely
   safe. Confirm that no setter replaces `m_renderer`.
7. CORE-02 row "summary distance". Which of the two rules is intended (Swift `max(traveled, routeLen)`
   when the finish is reached, Kotlin "way, else route")? Ask the owner before unifying.

## 5. Suggested order of work

1. CORE-13 and CORE-25 (small bugs), CORE-01 (router reset and trim), CORE-04 (auto-pause timestamp in core).
2. CORE-03, then CORE-02: move the bridge logic and the policies into `libs/wearable`, with tests.
   After this, parity work stops being double work.
3. CORE-05 schemas (before more users), CORE-18 layouts and versioning.
4. Performance on measurements: CORE-24 bench first, then CORE-07, 08, 09, 10, 11, 12 and 22.
5. Before the split or upstreaming: CORE-14 (seams 1 and 9), CORE-15, CORE-16, CORE-26.
