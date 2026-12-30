# Wear OS: research and plan

The research before porting the Apple Watch app to Wear OS, done the way the watchOS port was started
(see "Feasibility results" in [WEARABLES.md](WEARABLES.md)), and the steps that follow from it.
December 2026.

## Decisions

- **The watch runs the same core as the Apple Watch.** `libs/wearable` and `libs/cpu_render` (C++)
  are built with the NDK and called through a JNI bridge in `android/`, as the watchOS app calls them
  through `iphone/Watch/WatchCoreApi`. The UI, the platform services (workouts, location, Tiles,
  the phone link) and the map backend (`android.graphics.Canvas`) are Wear OS code of their own.
  Fixes in routing, guidance and rendering reach both watches.
- **The Apple Watch app must not suffer.** Wear OS needs no change of the core so far (below). A
  change of the core for Wear OS keeps the core's behavior on watchOS or extends it behind a new
  parameter, and passes the watchOS checks: `wearable_tests`, the guidance simulations and the three
  watch sizes in the simulator, plus a Wear OS build.
- **Standalone.** The watch app works without the phone: maps on the watch, routes on the watch,
  workouts on the watch. The phone link is an addition, as on watchOS. Upstream plans a phone
  companion only ([#12030](https://github.com/organicmaps/organicmaps/issues/12030)); our Wear OS
  code stays in our own directories so that upstream merges stay easy.
- **Branches.** `wearables`, which holds the finished Apple Watch app, is the fork's own master. Wear
  OS work happens in `wearables-wearos-<topic>` branches cut from it and merged back when the watchOS
  checks pass (see "Repository workflow" in [WEARABLES.md](WEARABLES.md)).

## What exists on Android today

- (Before this plan, replaced by W1–W5.) `android/wear`: a non-standalone watch app that
  showed the phone's navigation as text: the distance to the next turn, the street, the distance and
  time left. It does not open when navigation starts on the phone, has no turn arrow, no map and no
  haptics.
- `android/sdk/wear` (`core`, `gms`) and `android/libs/wear-protocol(-gms)`: the phone publishes its
  navigation state as a Data Layer `DataMap` (`WearNavigationData`, `WearNavigationDetails`).
- Checked 2026-12-15 on a paired Pixel 9 (Android 16) and Wear OS 6 small round (384x384) emulator
  pair: a walking route in Andorra started on the phone; the watch showed 75 m, Carrer Prada
  Casadet, 1.6 km | 20 min, and 63 m, Avinguda Meritxell, 1.3 km | 17 min after simulated movement.
  The phone's companion is the Google Pixel Watch app: "Wear OS by Google" is not offered for
  Android 16.

## The core on Android

`libs/wearable` with everything it links (`cpu_render`, `routing`, `search`, `storage`, `indexer`,
`platform`, 3party) builds with NDK r29 for `arm64-v8a` and `armeabi-v7a`, Release, with no change.
`arm64-v8a` builds without warnings; `armeabi-v7a` has the six `#pragma float_control` warnings that
the phone's 32-bit build has too.

`libs/wearable/watch_core_bench` runs on Android now:
[`build_and_run_android.sh`](../libs/wearable/watch_core_bench/build_and_run_android.sh) builds the
core and the bench with the NDK, pushes it with the resources and a map over `adb` and runs it. The
app's `Platform` parts live in the phone's JNI code, so the bench brings a stub of them
(`bench_platform_android.cpp`); a watch app will bring its own, smaller than the phone's.

Wear OS 6 emulator (`sdk_gwear_arm64`, Android 16) on an M4 Pro Mac, Release, the same work as on
watchOS: read every feature of a tile, style it, decode its geometry.

| Map | Zooms | Non-empty tiles | Avg ms/tile | Max ms/tile | Peak RSS |
|---|---|---|---|---|---|
| `minsk-pass.mwm` (test map) | 12-17 | 1,710 | 0.21-0.61 | 3.6 | 27.1 MB |
| `Andorra.mwm` (3.6 MB, data 261110) | 10-17 | 46,998 | 0.07-0.80 | 3.2 | 26.5 MB |

- The test map gives the same 1,710 non-empty tiles as the watchOS simulator, at the same speed
  (0.2-1.2 ms there): the emulator, like the simulator, runs on the Mac's CPU. Device numbers are
  still to be measured; expect several times slower.
- Loading classificator and drules takes 17 ms. Peak RSS counts the clean pages of mapped `.mwm`
  files, which the watchOS footprint does not, so it reads higher than the 16-21 MB there.
- The bench stripped is 4.7 MB for `arm64-v8a` and 3.2 MB for `armeabi-v7a`, ICU included: about what
  the core adds to the watch APK per ABI.
- The Wear OS 6 emulator image is `arm64-v8a` only, so the 32-bit build links but runs only on a
  real watch, which is the build users run (see "Watch hardware").

Run it:

```
libs/wearable/watch_core_bench/build_and_run_android.sh arm64-v8a emulator-5556 \
  /path/to/Andorra.mwm 10,11,12,13,14,15,16,17
```

## Watch hardware

| Watch | SoC | RAM / storage | Screen | Wear OS shipped -> latest |
|---|---|---|---|---|
| Galaxy Watch 4, 5 (2021-22) | Exynos W920, 2x A55 1.18 GHz | 1.5 / 16 GB | round 396², 450² | 3 -> 6 |
| Galaxy Watch 6 (2023) | Exynos W930, 2x A55 1.4 GHz | 2 / 16 GB | round 432², 480² | 4 -> 6 |
| Galaxy Watch 7, 8, Ultra (2024-25) | Exynos W1000, 1x A78 + 4x A55 | 2 / 32-64 GB | round 432²-480² | 5 -> 7 |
| Galaxy Watch 9, Ultra 2 (2026) | Snapdragon Wear Elite | 2 / 32-64 GB | round 438²-498² | 7 |
| Pixel Watch 1 | Exynos 9110 | 2 / 32 GB | round | 3.5 -> 5.1 |
| Pixel Watch 2, 3 | Snapdragon SW5100, Adreno 702 | 2 / 32 GB | round 450²-456² | 4-5 -> 7 |
| Pixel Watch 4 (2025) | Snapdragon W5 Gen 2, 4x A53 | 2 / 32 GB | round 456² | 6 |
| OnePlus Watch 2, 3; TicWatch Pro 5; Xiaomi Watch 2 Pro | Snapdragon W5(+) Gen 1, 4x A53 | 2 / 32 GB | round 466² | 3.5-5 |

Sources: manufacturers' and Wikipedia spec pages, collected in
[WEARABLES_REFERENCES.md](WEARABLES_REFERENCES.md#wear-os-platform). Every current watch is round;
2 GB of RAM is the norm, 1.5 GB the floor (Galaxy Watch 4 and 5).

- **The watches run a 32-bit userspace.** The CPUs and kernels are 64-bit, but Pixel Watch 3 and 4
  and Galaxy Watch 4, 8 and Ultra 2 report `ro.product.cpu.abilist` = `armeabi-v7a,armeabi` and
  refuse `arm64-v8a`-only APKs (developer reports, no official list; check every test watch with
  `adb shell getprop ro.product.cpu.abilist`). So `armeabi-v7a` is the ABI our users run, as
  `arm64_32` is on older Apple Watches: 32-bit pointers, the `uint64_t`-to-`size_t` narrowing noted
  for watchOS, and a 32-bit address space for memory-mapped maps (fine for a few regions of a few
  hundred MB).
- **The emulators are 64-bit only** (Wear OS 4 and later images: `arm64-v8a`, `x86_64`). The 32-bit
  build is checked only on a real watch.
- **Memory.** The watch CDD guarantees a Java heap of 48 MB at about 320 dpi; native memory (the
  core) is bounded only by the low-memory killer on 1.5-2 GB watches. Wear OS 7.1 (API 37.2) adds
  `<memory-budget android:feature="watch">`, a soft resident limit; Google's example budget is 48 MB.
  The core's 20-30 MB fits; tile caches must stay bounded as on watchOS.
- **GPU.** Adreno 702 has OpenGL ES 3.1 and Vulkan 1.0; the Mali-G68 of the Exynos watches is not
  documented for apps. Google's power guidance names the screen, high CPU and GPS as the big costs
  and asks for few animations and short batched work.
- **Versions.** Wear OS 3/3.5 = API 30, 4 = 33, 5 = 34, 5.1 = 35, 6 = 36, 7 = 37, 7.1 = 37.2. Galaxy
  Watch 4 and later are on Wear OS 6 or 7; Pixel Watch 1 stops at 5.1; TicWatch and Xiaomi stay on
  3.5-4. Google publishes no version shares. A sensible `minSdk` is 30 (Wear OS 3), the floor of
  Wear OS on Play.

## Rendering: `cpu_render` on Canvas, not `drape`

Wear OS gives apps OpenGL ES, so the phone's `drape` could draw the map, which [WEARABLES.md](WEARABLES.md)
noted as the first thing to try. With the shared core it is not:

- `cpu_render` already draws the watch map of the Apple Watch: its styles for small screens, label
  placement per frame, thinner route lines, the outdoors and dark styles, terrain. `drape` would be a
  second watch renderer to tune and keep in step, against the "one renderer for all watches" goal.
- `cpu_render` produces a `DisplayList`; the Wear OS backend replays it on `android.graphics.Canvas`
  (paths, `Paint`, `StaticLayout` for text), about the size of the CoreGraphics backend. Frames are
  drawn only when something changes, which suits the watch's power budget better than a GL context
  kept alive.
- `drape` brings `map`, the GL context, shaders and its threads: more memory and battery on a watch,
  and the `map` dependency that `libs/wearable` avoids by design.

`drape` stays the fallback if Canvas turns out too slow on real watches; the first device
measurements decide (step W1).

## Apple Watch features and their Wear OS counterparts

| Apple Watch (done) | Wear OS | Notes |
|---|---|---|
| SwiftUI screens | Compose for Wear OS, Material 3 (`AppScaffold`, `ScreenScaffold`, `SwipeDismissableNavHost`, `TransformingLazyColumn`, `EdgeButton`) | 192 dp round screens must fit (Play quality WO-V16) |
| Map drawn with CoreGraphics | `cpu_render` `DisplayList` replayed on `Canvas` in a `View`/`AndroidView` | no Wear guidance for map views; the map screen is exempt from swipe-to-dismiss but needs a close action (WO-V3) |
| Digital Crown zoom | `Modifier.onRotaryScrollEvent` (crown, physical and touch bezel) | |
| Core Location | `FusedLocationProviderClient` (watch GPS or the phone's), `FEATURE_LOCATION_GPS` check, `onLocationAvailability` | foreground service type `location` while navigating |
| HKWorkoutSession, metrics, auto-pause, laps | Health Services `ExerciseClient` (`prepareExerciseAsync`, `ExerciseConfig`, `ExerciseUpdate`, `ActiveDurationCheckpoint`, laps, auto-pause) | one exercise at a time across all apps; foreground service `health\|location`; `READ_HEART_RATE` on Wear OS 6 |
| The workout and its route in Health | Health Connect `ExerciseSessionRecord` with `ExerciseRoute` | not given to apps on the watch: the workout is sent to the phone app and written there (W4.3) |
| Navigation as a workout with the wrist down (Always On) | always-on by default for apps targeting API 36 (Wear OS 6+); Compose `AmbientModeManager`, `AmbientTickEffect` (about once a minute) | 85% black, `--` for stale values, burn-in margins; matches the watchOS Always On screen |
| Live activity of the navigation | `OngoingActivity` (`CATEGORY_NAVIGATION`/`CATEGORY_WORKOUT`, `Status`) on Wear OS 5-6, Live Updates (`ProgressStyle`, `setShortCriticalText`) on Wear OS 7 | required for long tasks (WO-V4); keeps the app from returning to the watch face |
| Smart Stack, complications | Tiles (ProtoLayout Material 3) and Wear Widgets (Wear OS 7, Glance), complications (`SuspendingComplicationDataSourceService`, at most every 5 min) | Galaxy Watch shows widgets on Wear OS 7, Pixel Watch tiles |
| Taps on the wrist before turns | `Vibrator`, `VibrationEffect` compositions | |
| Voice notices | `TextToSpeech` (Wear OS 4+ engine, 7 preloaded languages, about 10 s cold start) | warm up at navigation start; background audio needs a while-in-use foreground service on Wear OS 7 |
| Maps downloaded on the watch (`URLSession` in the background) | WorkManager with `UNMETERED`, `ConnectivityManager.requestNetwork(TRANSPORT_WIFI)` + `bindProcessToNetwork`, foreground service `dataSync` | over the phone's Bluetooth proxy about 4 KB/s: a map needs Wi-Fi or LTE; send the user to the Wi-Fi settings when none comes |
| WatchConnectivity | Data Layer: `DataClient` (state, assets over 100 KB), `MessageClient` (under 100 KB, no retry), `ChannelClient` (files), `CapabilityClient` | Android phones only; a Wear OS watch paired to an iPhone works standalone only |
| App Store watch app embedded in the iPhone app | separate watch APK with the phone's package name and signing key (WO-G7) | already so in `android/wear` |

Sources: the Android developer docs for each API, the Wear OS quality guidelines and the Wear OS 6
and 7 release notes; links in [WEARABLES_REFERENCES.md](WEARABLES_REFERENCES.md#wear-os-platform).

## Play requirements with dates

- From 31 August 2026 new apps and updates for Wear OS target API 35 or higher.
- From 15 September 2026 Wear OS apps with native code must ship `arm64-v8a` in addition to
  `armeabi-v7a`; Play keeps delivering to 32-bit watches. Both ABIs of the core build.
- The standalone flag decides whether Play shows the app on watches without a paired phone.

## Other Wear OS map apps

| App | Standalone | Maps on the watch | Routing on the watch |
|---|---|---|---|
| Google Maps | partly | synced from the phone | offline driving only; walking and cycling online |
| Komoot (relaunched October 2026) | yes | a corridor along the route (as on its Apple Watch app) | back to the planned route |
| Strava | records alone, needs an Android phone | not confirmed | subscribers only |
| AllTrails | no | paid tier | phone |
| Locus Map | no | from the phone over Bluetooth | phone |
| Outdooractive | not known | position only | phone |
| OsmAnd | no Wear OS app | | |
| WristNav, GlanceMap (indie) | yes | Mapsforge vector maps | BRouter on the watch |
| Gaia GPS, Bergfex, Footpath | Apple Watch only | | |

What their users complain about: battery drain while navigating and the screen going off (Google
Maps on Galaxy Watch), dependence on the phone (Google Maps on LTE watches, Locus, AllTrails), GPS
tracks that wander, map downloads of gigabytes that fail, controls cut on round screens, paywalls.
Organic Maps' own users ask for an arrow to the trail, a buzz off the route, the next water or hut,
and navigation when the phone is dead
([discussion #3273](https://github.com/orgs/organicmaps/discussions/3273)).

What nobody does well, and the Apple Watch app already does: free whole-region offline vector maps
with walking and cycling routing and rerouting on the watch; what lies ahead on the route; workouts
and the map in one app (Wear OS runs one exercise at a time); battery-aware navigation with a simple
always-on screen and taps only at turns; small per-region maps downloaded by the watch.

## Open questions

1. Speed of feature reading and Canvas drawing on real watches, in their 32-bit userspace (step W1).
2. Health Connect on the watch: documented only for phones, and not given to apps on the watch (W4.3).
3. `DownloadManager` on Wear OS: not documented; plan an HTTP client under WorkManager.
4. Whether `drape` is needed at all (only if W1 shows Canvas too slow).

## Steps

The Apple Watch app's features in the order they are ported (the user's order, December 2026): the map, maps on
the watch, routes and navigation, workouts, the phone link, then the glanceables. Each step names the watchOS
screens it brings (`iphone/Watch/WatchApp`); "done" marks what is merged into `wearables`.

How every step goes:

- A branch `wearables-wearos-<topic>` from `wearables`; intermediate commits are fine there; merged with
  `--no-ff` when the step is done and checked.
- The behavior of the watchOS app and its spec in [WEARABLES_FEATURES.md](WEARABLES_FEATURES.md); the core
  through JNI, unchanged or extended with tests and the watchOS checks.
- The watchOS app's strings, tagged `android-wear` (`data/strings/strings.txt`), new ones for both apps.
- Checked on the three round Wear OS emulators: small (384 px, 192 dp), large (454 px, 227 dp) and extra large
  (480 px, 240 dp), with Andorra and `simulate_walk.sh` where positions matter. The phone only where the step is
  about it (W5).
- The look: black screens, the map first; on the map only small buttons near the rim (32 dp circles in 48 dp
  targets) and panels that leave most of it seen; lists of Material 3 rows with the system's edge
  transformations; a screen's main action as Material 3's edge button at the bottom, as the watchOS app's bottom
  bar; the watchOS app's colors for the position, routes and marks; nothing cut by the round screen.

**W1. The map**

- W1.1 done: the core on the watch, the map screen (tiles, labels, pan, crown, double tap).
- W1.2 done: the position, the compass and the map along it, the smooth movement, GPS by the power plan.
- W1.3 done: the menu, Layers, the map's settings.
- W1.4 done: a place. A tap drops a pin, on the object when right on its icon; a long tap, with its ring, selects
  the nearest object and brings it to the middle (`MapScreen`'s `LongPress`). `PlaceCard` at the bottom,
  `PlaceScreen` with what the phone's place page tells (`wearable::GetPlaceInfo`: type, opening hours and the week,
  phones, details, descriptions, coordinates in the phone's formats, elevation), saving it with the heart (My
  places, [map marks](WEARABLES_FEATURES.md#map-marks)). Wear OS has no share sheet: sharing came through the
  phone with W5.1; the route buttons came with routes (W3.2).
- W1.5 done: the edge of the maps. The regions of the country maps on the watch filled zoomed out and their outer
  edge dashed at every zoom (`MapsCatalog::GetBorders` into `UserLayer::SetRegions`), "You haven't downloaded any
  maps" without them, a card with the name and size of the map from zoom 10
  when it is not on the watch, closed for the session by its cross; its download button and the long tap on a
  region zoomed out came with W2.1.

**W2. Maps on the watch**

- W2.1 done: `MapsScreen` (Settings, Download Maps) and `DownloadScreen`: the maps on the watch with their sizes,
  deletion with a confirmation; the catalog by countries and regions, the map here, Download All of a country,
  search in the names of 42 languages by the system's input (typed or dictated); downloads by the watch (WorkManager,
  a `dataSync` foreground service, over Wi-Fi or the watch's mobile data asked for while they run, the hash
  checked, the next server on failure), the world maps with the first map, the progress in the lists and on the
  missing map's card; the setting "Maps over mobile data".
- W2.2 done: updates and terrain. A map older than the catalog's data version is outdated (its version from the
  core, `GetMapVersions`): "Outdated" on its row, a tap downloads it again, the new file replaces the old one and is
  registered anew. "Update All" with its size downloads the outdated maps, missing world maps and the missing terrain
  of every map; "Update Maps" under Download Maps in the settings tells there is some. The terrain blocks of a map
  (`MapsCatalog::GetTerrainBlocks`) come with it and go to `terrain/<version>/<id>.twm` as on the phone; deleting a
  map deletes the blocks no other map needs. The Layers screen shows the terrain being downloaded and, when some
  is missing, Update Maps.

**W3. Routes and navigation**

- W3.1 done: `SearchScreen` and `SearchResultsScreen`: places by a name, an address, coordinates or a category
  (`place_search`), typed or dictated in the system's input; the last ten queries; the phone's categories with its
  icons; results ranked around the map's center with their kind, address, distance and "Closed"; a result opens
  the place on the map with its card and page (W1.4). Found on the way: `PlaceSearch` gave the country info no
  affiliations, so a query with a region's name, as "Papa" finding the town of Pápa in the World map, crashed the
  search on both watches (an assertion in Debug, a null pointer in Release); it reads them from `countries.json` now
  (`PlaceSearch_RegionName`).
- W3.2 done: routes are planned on the watch. `WearRouter` (JNI) wraps the core's `route_builder`: on foot, by
  bicycle, by car, by public transport and the ruler, through stops, from the position or a chosen start with the
  approach to it, with the heights, the surfaces and the kinds of ways. `Navigator` builds on
  its own thread, one route at a time; a new one cancels the one before. The place page has "from here", "to here",
  a stop and the next destination; the map shows the route with its letters and flag, fitted above the bar, and a
  card asks for the missing end of a route with the search at hand. `RouteOverviewScreen` has the way of travel,
  the time, the arrival and the light then, a row of round buttons (Cancel, Reverse, Show on Map, Start), the points to
  move and remove, the height profile, the surfaces. A route without its maps opens `MissingMapsScreen`, which closes
  itself once they are downloaded and the route is built; a ruler over missing maps offers them in the overview. The
  roads to avoid and the preferred ways are in the settings and hold from the next build, as on the Apple Watch.
  Routes along tracks and trails come with W3.7. Found on the way: a long tap near a route's point took its letter for
  a place of the map named "A" on both watches; the letters are no targets of a tap now (`Overlay::m_isTarget`,
  `OverlayPlacer_LabelsThatAreNoTargets`).
- W3.3 done: the navigation. The green start of the planned route turns the map along the way with the position low
  and zooms it by the speed; moved by the finger, the map comes back after 10 s, and the position button keeps it
  north up. The next turn and the numbers are in the panel at the left (`SidePanelView`, of the core's `GetSidePanel`),
  whose edge is the way done; one notice at a time is told beside it (`OutingNotice`, by `GetNotice`), and a tap on the
  panel opens the outing's cards. What is planned is in `MapCard`, a lens along the round screen's rim with the start by the rim
  beside it; the cross is at the top right. Behind it `NavigationScreen` has the distance, the time, the arrival, the time to the
  sunset, the stop (asked about first, by the setting) and the heights with the position; Back leads there, not out
  of the app. `TurnTaps` tells the side of a turn by its rhythm: left two pairs of taps, right a steady row. The user
  is the arrow where they go; without an outing a dot with the arrow's tip beside it where the watch looks
  ([the position's mark](WEARABLES_FEATURES.md#compass-button-and-map-orientation), for both platforms). The surfaces and the ways of a route are one colored
  bar each, as on watchOS.
- W3.4 done: the guidance. `Guide` sends each position to the core's `Guidance` on the router's thread: the position
  [on the route](WEARABLES_FEATURES.md#position-on-the-route), the [wrong way](WEARABLES_FEATURES.md#wrong-way),
  [off the route](WEARABLES_FEATURES.md#off-the-route) with the way back to it,
  [rerouting](WEARABLES_FEATURES.md#rerouting) with Navigator.swift's pauses,
  [stops and the arrival](WEARABLES_FEATURES.md#arrival-stops-and-loops), the
  [approach to the start](WEARABLES_FEATURES.md#approach-to-the-start), the pace learned on the way. Places do not
  change the route being followed; its stops can be taken out. Walked on the emulators with `simulate_walk.sh` along
  the router's own line. Loops come with W3.7. Found on the way: a route built from a region whose map is not on the
  watch stopped the app (an assertion in Debug, undefined in Release) on both watches, as the router took the phone's
  full list of maps for granted; it asks for the maps now (`RouteBuilder_StartWithoutItsMap`).
- W3.5 done: the navigation goes on with the wrist down and behind the watch face. `AppSession` keeps the map, its
  state and the navigation in the process, not in the activity: one made anew (the system's choice, another text
  size) shows the same navigation. `NavigationService` (a foreground service of the location type) keeps the positions
  coming, the router's thread keeps the watch awake only while it works. The Ongoing Activity has the next turn's sign
  on the watch face and leads back to the map; the notification it needs is asked for once, as the first navigation
  starts. [`AlwaysOnScreen`](WEARABLES_FEATURES.md#always-on) is over every screen with the wrist down. The power plan
  knows the navigation, a list over the map and the GPS accuracy of the settings; on a rest with the wrist down the GPS
  looks every 15 s (`RestDetector`: the significant motion sensor, which needs no permission, and the core's
  `StationaryDetector`). Left: Live Updates of Wear OS 7; the rest and the battery on a
  real watch, as the emulators have no motion sensor.
- W3.6 done: [voice instructions](WEARABLES_FEATURES.md#voice-instructions) and [Ahead](WEARABLES_FEATURES.md#ahead).
  `VoiceGuide` says the core's `VoiceNotices` with the system's speech, warmed up as a navigation begins (it takes
  seconds) and let go a minute after it, other audio ducked meanwhile; a language the watch has no voice for is spoken
  in English. The voice is turned on and off in the settings only. What matters most
  ahead is on `NavigationScreen`, all of it on `AheadScreen`; a tap shows a place on the map, which comes back after
  10 s; a place near is told over the map and on the dimmed screen. Found on the way: the core's units and number
  separators were English in every language on the watch (`WearStrings`); on the Apple Watch "You have arrived" was
  silenced as the navigation ended, and is said after it now.
- W3.7 done: trails, round trips and the way back. `TrailsScreen` (Menu, Routes) has the trails around with their
  shape, length, difficulty and distance, `TrailScreen` one of them with its heights; a long tap on a trail drawn on
  the map shows it in its color with its card along the rim, others under the finger flipped through, and
  follows it from the tapped point. [Round trips](WEARABLES_FEATURES.md#round-trip-variants) are looked for on
  `LoopScreen`. `Navigator.Course` tells what a route goes by: the roads, a trail or a track; the latter are followed,
  not built again, with the way back to them. Navigating farther than 50 m from its beginning,
  [back to start](WEARABLES_FEATURES.md#back-to-start) the way done (`WayDone`, the core's `WorkoutRouteFilter`) or by
  the shortest route; the arrival tells the way measured. Tracks of the phone come with W5, a workout's way
  with W4.
- After W3.7, as the user asked: the next turn is told larger only shortly before it (60 m on foot, 150 m by bicycle:
  some half a minute) and for 8 s with the voice; since stage H in the side panel, always there. Labels and titles never wrap: they run along their line
  (`Modifier.marquee()`), since 2026-12-30 once round.

**W4. Workouts**

- W4.1 done: workouts. `StartWorkoutScreen` (Menu, Record Track) records a walk, a ride or a drive without a route;
  each navigation is a workout too, one goes on through routes taken on it, and with an approach it begins at the
  route's start. `Workout` keeps its time, its way by the app's positions and its samples (`Recorder`);
  `WorkoutSensors` has the heart rate, the steps and the calories from an exercise of Health Services (not driving),
  each only with its access, asked for after the app's note as the first workout starts and again from the workout's
  screen. A navigation leaves another app's exercise running, a recording ends it, as the watch runs one at a time.
  The calories are with those of the body at rest, the only ones Health Services counts: called so, not the active
  energy of watchOS. `WorkoutBar` is the lens at the bottom of the map; the
  [metric pages](WEARABLES_FEATURES.md#metric-pages) are one list on `NavigationScreen`, with the first page on top and
  the stop right under it. Found on the way: a command of Health Services answers null when it is done.
- W4.2 done: [auto-pause, laps, short workouts](WEARABLES_FEATURES.md#auto-pause-laps-short-workouts), back at the
  start, the summaries. `WorkoutEvents` has the core's rules (`EventsNative`), `WorkoutClock` the moving time. A workout
  ends with its `WorkoutSummaryScreen`: totals (only those known), the heart rate in the zones' colors, speed and
  heights (`WorkoutCharts`, drawn on a Canvas: no chart library), the zones, the surfaces and ways matched to the roads
  (`WearRouter::GetTrackComposition`), laps and splits. `WorkoutHistory` keeps the last 30, a JSON file each;
  `WorkoutsScreen` (Menu, Workouts) lists them with their shapes, and the way of one is shown on the map with
  its card and followed from its end nearer to the user. Saving a way as a track comes with the tracks (W5).
  Found on the way: an exercise of Health Services outlives a process that is gone, and the next one went on with its
  steps and calories; ours is ended first now.
- W4.3 done: the [workout's route](WEARABLES_FEATURES.md#workout-route) in Health Connect, through the phone. On Wear
  OS 6 the watch has Health Connect's service and its permission screens, but apps get no `HealthConnectManager` (null,
  tried on the emulator with the permissions granted). Health Connect in the watch's settings, off by default, opens
  the system's question on the phone (`HealthLink`, `RemoteActivityHelper`, `HealthAccessActivity`); a refusal turns it
  off again. A workout on foot or by bicycle is sent as it ends (`WearWorkout`, an item of the Data Layer with an
  asset), waits for a phone that is away or not allowed yet, and is written there with the app closed
  (`WatchWorkoutService`, `WatchWorkouts`, `HealthRecords`): the session with its way and pauses, the distance, the
  ascent, the steps, the calories and the heart rate. The platform's own API, Android 14 and later, no library; the
  permissions only in the variants with the watch link (Google debug and beta), which the APK's permission check knows.
  Left: telling that the phone is too old; a workout deleted on the watch stays in Health Connect, as on iOS. Before
  the release: the data types declared in the Play Console. Found on the way: a workout started after standing lost up
  to minutes, as its first position was from before the start and the auto-pause counted from it.
- W4.4 done: [hands-free shortcuts](WEARABLES_FEATURES.md#hands-free-shortcuts), and
  [ready to go](WEARABLES_FEATURES.md#ready-to-go) checked as a whole: its parts came with W1.5 (the edge of the maps),
  W3.2 (the maps a route needs) and the accesses' notes (no note for rests: the significant motion sensor needs no
  access). `rememberMainAction` gives the screen's main action to the double pinch of Wear OS 7 (Compose's one-handed
  gestures, with the system's hint on the button) and to the watch's first extra button (`KEYCODE_STEM_1`, where it has
  one, the app in front); a list without one is scrolled by the pinch. That button held, or the second one, records the
  way, and during any workout marks the place. Voice is left out: Wear OS supports apps' voice actions only in China.
  Wear OS 7.1 has an emulator now (`OM_Wear_7`), where the pinch is sent by
  `adb shell cmd IWearGestureService gesture DoublePinch`; found there: the hint asked for where no icon holds it ended
  the app. Its Live Updates can be tried now (left from W3.5). Starting a recording with the app closed comes with the
  Tile (W6).

**W5. The phone link**

- W5.1 done: bookmarks and tracks from the phone, as [bookmark lists](WEARABLES_FEATURES.md#bookmark-lists)
  tells. `BookmarksScreen`, `CollectionScreen`, `BookmarkScreen`, `TrackScreen`, `PhoneBookmarksScreen`; the phone
  gives a list as the KML its Share writes, the watch reads it with the core (`kml` linked into the wear library),
  so GPX and KML files opened on the phone come as their lists. My places hold the hearts (the old `my_places.json`
  moved into them) and a free recording saved from its summary. The lists' bookmarks and tracks on the map, the
  names' placement as the phone's setting, the shown lists' bookmarks ahead on a route. Sharing the position and a
  place opens the phone's share sheet (Wear OS has none) with the phone's link (`ge0`). The phone's list menu has
  "Send to watch" in the variants with the link (`WearBridge.canSendToWatch`). The watch sends nothing of its own
  to the phone, as the watchOS app does not either.
- W5.2 done: the phone's route and navigation on the watch's map and maps sent from the phone, as
  [the phone's route](WEARABLES_FEATURES.md#the-phones-route) tells. The phone's state item carries its route
  (simplified to 1 m, from `nativeGetRouteJunctionPoints`), told by a process-wide `RoutingController.RouteListener`
  of the SDK; its details the next turn in the core's order and meters, so the watch shows them with its own sign
  and panel. `PhoneRoute` listens while the app is in front (the old `MainActivity` and its text are gone);
  `PhoneMapsScreen` lists the phone's maps (`WearMaps` requests), the phone sends each file over a `ChannelClient`
  channel, the watch registers it as one downloaded, its world maps and terrain from the servers. The app is
  standalone now (`com.google.android.wearable.standalone=true`).

**W6. Glanceables**: a Tile (a Widget on Wear OS 7) with the next turn and what is left, complications.

**W7. Before release**: baseline and startup profiles, the speed of a release build on real watches (32-bit),
battery per hour of navigation, the app's icon and store listing.

- R8 done (2026-12-30): the Release build is shrunk, code and resources, as the phone's: the APK 63.7 → 34.5 MB, its
  code 33.1 → 4.2 MB. `android/wear/proguard-rules.pro` keeps what C++ calls by name: a new `GetMethodID` needs a rule
  there, and `ReleaseRulesTest` fails without it. `res/raw/keep.xml` keeps all strings: the core asks for types, units
  and categories by name, and without it the watch shows their keys, with no error. Our class names stay readable in
  logs and stack traces; for the rest, and for line numbers, `build/outputs/mapping/googleRelease/mapping.txt`, which
  the App Bundle carries to Play. A change of either file is to be checked on a Release build: Debug is not shrunk.

## Parity with the Apple Watch app

Everything the watchOS app does (the roadmap in [WEARABLES.md](WEARABLES.md), the plan's progress in
[WEARABLES_PLAN.md](WEARABLES_PLAN.md), the specs in [WEARABLES_FEATURES.md](WEARABLES_FEATURES.md)), with the
Wear OS step that brings it, in that order. Each is done when it behaves as its spec says and passes its
regression checks on the three emulator sizes.

| Step | Apple Watch feature | Wear OS |
|---|---|---|
| W1 | The map: tiles, labels, icons, pan, crown zoom, double tap, coarser tiles until new ones | done |
| W1 | The position: dot and arrow, the map following it, back to the position | done |
| W1 | [Compass button and map orientation](WEARABLES_FEATURES.md#compass-button-and-map-orientation), the compass's beam | done; a dot with the look's beam, navigating too (the user's choice for both platforms); the Compass setting with the settings |
| W1 | [Smooth movement](WEARABLES_FEATURES.md#smooth-movement): gliding position and turns, frames moved between composed ones | done |
| W1 | GPS and compass by the core's power plan (`power_policy`), the note before the location access, no map with the wrist down | done; the rest detector (W3.5) |
| W1 | Styles: default and outdoors, light, dark, by the sun; hiking and cycling trails; terrain; subway | done (the Layers screen); terrain shows once its files come with W2 |
| W1 | Settings of the map: 3D buildings, large font, transliteration, units, zoom buttons, bookmark names, auto zoom, compass, GPS mode | done: appearance, units, zoom buttons, 3D buildings, compass, large font, transliteration, the version; auto zoom (W3.3), mobile data (W2); bookmark names with W5, GPS mode (W3.5) |
| W1 | A place by a tap or a long tap, its page, a route there, sharing; [map marks](WEARABLES_FEATURES.md#map-marks) | done: the pin, the long tap's ring, the card, the page, the heart and its marks, the route buttons (W3.2); sharing through the phone with W5 |
| W2 | Maps downloaded by the watch: catalog, search in 42 languages, WorldCoasts with the first, updates, deletion; terrain blocks; the edge of the maps at every zoom | done: the catalog, search, downloads, deletion, the world maps (W2.1), updates and terrain (W2.2), the edge of the maps (W1.5) |
| W2 | The maps a route needs, Download All, the route built when they arrive |done (W3.2) |
| W3 | Routes on the watch on foot and by bicycle (and the ruler), routes through stops, roads to avoid; search of places | done: search (W3.1), routes (W3.2); the car (B6) and public transport (C10) gone from both |
| W3 | [Turn notices](WEARABLES_FEATURES.md#turn-notices), ["Then"](WEARABLES_FEATURES.md#then-turn), taps on the wrist, [route chevrons](WEARABLES_FEATURES.md#route-chevrons) |done (W3.3) |
| W3 | [Position on the route](WEARABLES_FEATURES.md#position-on-the-route), [wrong way](WEARABLES_FEATURES.md#wrong-way), [off the route](WEARABLES_FEATURES.md#off-the-route), [rerouting](WEARABLES_FEATURES.md#rerouting) |done (W3.4) |
| W3 | [Arrival, stops and loops](WEARABLES_FEATURES.md#arrival-stops-and-loops), [stops while navigating](WEARABLES_FEATURES.md#stops-while-navigating), [approach to the start](WEARABLES_FEATURES.md#approach-to-the-start) |done (W3.4, the loops W3.7) |
| W3 | [Tracks and trails](WEARABLES_FEATURES.md#tracks-and-trails), [back to start](WEARABLES_FEATURES.md#back-to-start), [round trip variants](WEARABLES_FEATURES.md#round-trip-variants) |done (W3.7); the phone's tracks with W5 |
| W3 | Route overview, elevation profiles, [Ahead](WEARABLES_FEATURES.md#ahead), [personal time](WEARABLES_FEATURES.md#personal-time-on-the-route), [finish after sunset](WEARABLES_FEATURES.md#finish-after-sunset) | done: the overview, the profile, the finish after sunset (W3.2); the personal time, learned on the way (W3.4); Ahead (W3.6) |
| W3 | [Always On](WEARABLES_FEATURES.md#always-on) (Ongoing Activity), [ready to go](WEARABLES_FEATURES.md#ready-to-go), [hands-free shortcuts](WEARABLES_FEATURES.md#hands-free-shortcuts), [voice instructions](WEARABLES_FEATURES.md#voice-instructions) |done (W3.5, W3.6, W4.4) |
| W4 | Workouts: [metric pages](WEARABLES_FEATURES.md#metric-pages), [auto-pause, laps, short workouts](WEARABLES_FEATURES.md#auto-pause-laps-short-workouts), energy, summary with charts and splits, the last 30, without a route as a walk or a ride, the kind deciding the pages and the Health kind |done (W4.1, W4.2); the energy is with that at rest |
| W4 | [Workout route](WEARABLES_FEATURES.md#workout-route) saved to health data |done (W4.3), in Health Connect on an Android 14 phone |
| W5 | Phone link: the phone's route and navigation (on foot and by bicycle only, C10), maps, bookmarks and tracks, a list or GPX sent from the phone | |
| W6 | Complications and the Smart Stack: a Tile or Widget, complications | |
| — | [Where the user looks and goes](WEARABLES_PLAN.md#step-19-where-the-user-looks-and-where-the-user-goes): the small arrow of the way beside the beam | with the Apple Watch, in one step |
| — | [GPS simulator](WEARABLES_FEATURES.md#gps-simulator) for the emulators | done (`simulate_walk.sh`) |

## The map on the watch

`MapActivity` is the app's only screen: the watch's maps drawn by the watch's core, as on watchOS. When
the phone navigates as the app opens, the phone's route is shown on the map, as its separate navigation
screen came first before W5.2.

- **Native.** `android/wear/src/main/cpp`: `WearMap` keeps what `MWMWatchMap` keeps on watchOS (the
  framework, the labels of the last frame and their move with the map for 150 ms before they are placed
  again) and hands tiles and labels to Kotlin as little-endian byte buffers, one JNI call per tile and
  one per frame's labels. `WearPlatform` gives the core paths (resources from the APK, maps in the app's
  `files/maps`), logcat and the language; the ICU data is unpacked from the APK at start.
- **Drawing.** `MapRenderer` owns a render thread with its own `Looper`, as the watchOS app's render queue
  ("Smooth movement" in [WEARABLES_FEATURES.md](WEARABLES_FEATURES.md#smooth-movement)): a frame of the screen
  and 48 dp around it is composed now and then (at most 15 a second while the map moves) and recorded into a
  `RenderNode`; at each vsync while anything moves the last frame is replayed on the surface's hardware canvas
  (`lockHardwareCanvas`), moved, turned and scaled to the camera, the position drawn over it; nothing is drawn
  while nothing changes. A new frame comes when the moved one leaves less than half its margin, when the zoom
  changes, when tiles arrive, 0.2 s after labels moved, and at rest when turned or scaled. Tiles are rasterized
  once with a software `Canvas` into 512 px bitmaps kept in an LRU of 24, the nearest missing ones first, in
  batches of 100 ms; until then a coarser cached tile is stretched over them. Frames, labels and tiles are
  `android.os.Trace` sections for Perfetto.
- **Position.** `MapModel` (the UI thread) is `MapModel.swift`'s position: the map follows the first position
  unless a camera was kept, the button brings it back gliding (7 screens a second, 0.35-1.5 s) and turns it
  along the compass and back north up, on an outing the arrow takes the GPS's course or that of the last
  positions, a dot with the arrow's tip by the compass otherwise; the position and the turns glide (τ 0.3 s and 0.12 s).
  Positions come from the fused provider of Play services (the watch's GPS, or the phone's for watches without
  one), the platform's GPS without Play services; the compass from the rotation vector. What runs follows the core's
  `GetPowerPlan` (through JNI): ten meters every 10 m on the map, nothing with the wrist down (Always On through
  `AmbientLifecycleObserver`, which also stops the map, as on watchOS). The app's note comes before the system
  asks for the location, with the watchOS app's strings (tagged `android-wear`).
- **Input.** Dragging moves the map, a double tap toggles two zooms (16 and 13), the crown or bezel zooms by a quarter level per
  step with a tick every half level. A tap drops the pin; a long tap shows a green ring filling around the
  finger for a second, then selects (as `LongPress` on watchOS: the platform's 0.4 s long press is off). The map screen has no swipe-to-dismiss, which panning screens may
  leave off (WO-V3); the app is left with the watch's button. Every other screen is closed by a swipe to the right: from
  Wear OS 6 on it is the system's gesture, which the window gets only without `windowSwipeToDismiss=false`
  (`values-v36/styles.xml`) and leaves to a view that scrolls (`MapSurfaceView.canScrollHorizontally`); before,
  `SwipeDismissableNavHost` takes it itself and the flag stays.
- **A place.** The labels of the last frame answer a tap (`WearMap::PlaceAt`, as `placeAtPoint`, in the frame's
  pixels), its object's page comes from `wearable::GetPlaceInfo` in one buffer, the hours from the core's
  `GetOpeningHoursStatus` and `GetWeekSchedule`. Type names (`GetLocalizedTypeName`) come from the app's
  `types_strings.xml`, generated as the phone SDK's, through a Java call from `WearPlatform` (`WearStrings`).
  The user's marks (the hearts of My places, the selection's halo) are `wearable::UserLayer`'s frame, drawn on
  the composed frame under the labels (`UserPainter`, as `DrawUserFrame`); the pin goes over the map at the
  screen's rate, as the position. My places are a JSON file of the app (`MyPlaces`) until the phone link.
- **The edge of the maps.** `WearMap` reads the catalog (`wearable::MapsCatalog`: `countries.json`,
  `packed_polygons.bin` uncompressed in the APK as on the phone, `twm_grid.json`, `countries-strings`, the Apple
  Watch app's resources) on the render thread when the maps are registered, and sets the regions of the
  registered country maps; the map in the middle is looked up 0.4 s after the camera rests, as `AppModel` does
  (`CameraRest`: only another place or zoom starts the wait again, not a turn of the arrow).
  The catalog is one for the process (`WearCatalog`, under a lock), shared by the map and the downloads.
- **Downloads.** `MapDownloadWorker` is a WorkManager worker per map (one unique work, so never twice at once): it
  sets up the core itself (`WearCore`), as the system may run it with no screen open, runs as a `dataSync`
  foreground service with a notification, asks `ConnectivityManager` for Wi-Fi (and cellular with the setting) for
  10 s, as Wear OS gives apps the phone's Bluetooth link otherwise, takes the servers from the meta server, checks
  the file's size and BLAKE3 hash with the catalog and moves it to the maps; the app registers it at once
  (`WearMap::RegisterMap`, the regions follow). The screens see the downloads through WorkManager's work infos.
  Terrain blocks are downloads too ("terrain/N45E012", as on watchOS), checked with their own hash and registered
  by scanning the terrain directory. A newer map is moved over the old file while the app may read it: on Linux the
  open file stays readable until the app forgets it and registers the new one.
- **Search.** `WearMap` makes `wearable::PlaceSearch` on the first search (the categories, `categories.txt` and
  `editor.config` come with the app as on watchOS) and tells it when maps change. Results come on the engine's
  thread: `WearSearchJni.cpp` passes them to the latest search's listener, the screens get them on the main thread.
  Native threads that call into Java (results, localized type names) are attached until they end.
- **Size on small watches.** Material 3 for Wear OS keeps its sizes in dp, so that on the 192 dp watch its buttons
  and text took much more of the screen than on the 227 dp one. The screens are drawn with the density scaled by
  the screen's width against 227 dp (never above it), so that a small watch shows the same layout smaller, as
  watchOS draws the 40 mm watch smaller than the 45 mm one. Titles of rows run along one line rather than wrap, as
  the watchOS app's `MarqueeText` (`Modifier.basicMarquee`).
- **State.** The camera is kept between launches (WO-V5); cached tiles are freed when the screen is hidden.
- **Screens.** Compose for Wear OS, Material 3 (`android/wear/.../wear/ui`): `AppScaffold` with the system
  clock, `SwipeDismissableNavHost` (the map first; the others go back by the system's back gesture or button),
  the map as an `AndroidView` of its `SurfaceView`, the crown by `onRotaryScrollEvent`. The menu (Layers,
  Settings; the watchOS menu's other rows come with their steps), the Layers (Outdoors, Terrain, Hiking, Cycling,
  Subway, the phone's five) and the Settings (appearance and units on screens of their own, the zoom buttons, 3D
  buildings, the compass with its hint, large font, transliteration, the version), all with the watchOS app's
  strings and defaults. Lists are `TransformingLazyColumn`s with Material 3's surface transformations, so rows
  shrink toward the round screen's edges as in the system's lists. The map's buttons are 32 dp circles in 48 dp
  targets at 45 degrees inside the screen: the menu at the top left, the position at the top right, + and - on
  the right with the setting. Compose is 1.12 (1.13 asks for compileSdk 37.1); ktlint and detekt take
  Composable function names. `minSdk` is 30 (Wear OS 3, the oldest on Play; `RenderNode` needs 29).
- **Text size.** The emulators are all 320 dpi, so text has the same physical size on every watch; the small
  round one (192 dp) shows less of it. The lists' text is Material 3's type scale, the same as the system's
  Settings on the same screen (checked side by side), and follows the user's font size. Map labels are the
  core's at the screen's density, as on watchOS (the 40 mm and 49 mm Apple Watches draw them alike).
- **Start.** With Compose the debug build opens in about 1 s on the emulator (0.5 s before); baseline and startup
  profiles come before release.
- **Checked** on the Wear OS 6 emulators (round 384, 454 and 480 px: 192, 227 and 240 dp) with Andorra: the
  town, its roads, rivers, paths, icons and labels, also along lines, as on the Apple Watch; a place by a tap
  and a long tap, its card and page, saving and removing it; the region of Andorra zoomed out, the card of
  Lleida Province across its border, the hint without country maps; Liechtenstein and Monaco downloaded from the
  servers (Monaco with World and WorldCoasts), search, Spain's screen from its region, a map deleted; the terrain
  of Andorra and Liechtenstein by Update All, contour lines and hill shading, Liechtenstein's block deleted with it
  and downloaded again with the map. A real outdated map is not checked: the servers keep only the current data.
  Debug build; speed is for real watches and a release build to tell.
- **Known:** with no camera kept, the map opens at the middle of the maps' header bounds, which for
  Andorra lies just outside the country (the watchOS app does the same).

Copy maps onto a watch or emulator with
`android/wear/scripts/copy_maps_to_watch.sh <adb serial> data/World.mwm data/WorldCoasts.mwm <Country>.mwm`;
walk an emulator with `android/wear/scripts/simulate_walk.sh` (see "GPS simulator" in the specs). A watch paired with
the phone emulator gets no positions of its own from the fused provider: open the app with `--ez platformGps true`.
