# Wearables: references

For our own use in the fork: the projects, documents and products the watch app took ideas, rules,
constants or formulas from, and those worth looking at again. Each entry says what we took or why it
matters; the feature specs ([WEARABLES_FEATURES.md](WEARABLES_FEATURES.md)) cite them per rule. Add an
entry whenever an idea comes from outside; keep the link to the exact file or page.

## Navigation engines

- **Valhalla** — https://github.com/valhalla/valhalla, docs https://valhalla.github.io/valhalla/
  - Turn notice timing (35 s early, 10 s final, at least 40 m in a vehicle) and joining two maneuvers
    within 13 s ("Then"): route_follower's turn notices.
  - Meili map matching (HMM, σ 4.07 m, β 3, search radius, step): `map_matching.*` for the composition
    of a recorded way. https://valhalla.github.io/valhalla/contributing/architecture/meili/algorithms/,
    configuration: https://valhalla.github.io/valhalla/contributing/architecture/meili/configuration/
  - Elevation costing (climb and unpaved costs as soft preferences):
    https://valhalla.github.io/valhalla/concepts/costing/elevation-costing/
  - Mobile build: https://github.com/Rallista/valhalla-mobile (not used; for size and API reference).
- **Ferrostar** — https://github.com/stadiamaps/ferrostar, docs https://stadiamaps.github.io/ferrostar/
  - Arrival by straight-line distance, reroute backoff, the deviation detector, the GPS simulator for
    whole-route tests, the snapped arrow: route_follower, Navigator, `gps_simulator.*`.
    https://stadiamaps.github.io/ferrostar/configuring-the-navigation-controller.html
  - Only ideas are taken; its Rust core is not ported (user's decision).
- **Organic Maps phone** (this repository) — `libs/routing/routing_session.cpp`
  (`PassCheckpoints`, matching, `PositionAccumulator` for the start direction), `libs/routing/track_router.cpp`
  (turn hints along tracks), `libs/map/routing_manager.cpp`: the base the watch follows.

## Off the route (studied for step 2, December 2026)

- OsmAnd `RoutingHelper` (corridor 2 × (30 m + accuracy), 50 m accuracy for routing, recalculation pauses
  3 s ×1.5 up to 120 s, U-turn 135° for 10 s, rejoin a track ahead looking back 300 m, a road route to it
  beyond 60 m) and `VoiceRouter` (off-route voice after some 20 s, again after 60 s ×2.5, "back on route"
  within 0.3): https://github.com/osmandapp/OsmAnd/blob/master/OsmAnd/src/net/osmand/plus/routing/RoutingHelper.java,
  https://github.com/osmandapp/OsmAnd/blob/master/OsmAnd/src/net/osmand/plus/routing/VoiceRouter.java
- Organic Maps phone `RoutingSession` (`m_moveAwayCounter`: only positions that moved count, 6–11 of them):
  `libs/routing/routing_session.cpp`.
- MapLibre Navigation Android (off route beyond max(50 m, accuracy), halved near maneuvers; moving away from
  the maneuver: 3 growing distances over 50 m; no new off route within 50 m of the last reroute):
  https://github.com/maplibre/maplibre-navigation-android, iOS: https://github.com/maplibre/maplibre-navigation-ios
- Mapbox Navigation SDK v0.x/v1 (open: `LegacyRouteController`, `OffRouteDetector`; reroute sound, faster
  route checks): https://github.com/mapbox/mapbox-navigation-ios, https://github.com/mapbox/mapbox-navigation-android
- Ferrostar deviation detection (accuracy limit, off the step but on the route is not off it; reroute after
  5 s and 50 m): https://github.com/stadiamaps/ferrostar/blob/main/common/ferrostar/src/deviation_detection.rs
- GraphHopper Maps navigation branch (reroute beyond 50 m, at most every 10 s):
  https://github.com/graphhopper/graphhopper-maps
- Navit ("please turn around" after 3 reversed updates): https://github.com/navit-gps/navit/blob/trunk/navit/navigation.c
- COROS off-route alert (20 m for 10 s, repeated, can be turned off):
  https://coros.com/stories/latest-news/get-more-from-navigation
- Locus Map guidance (out-of-route distance and repeat as settings; the distance and direction of the nearest
  route point spoken): https://docs.locusmap.app/
- Valhalla Meili defaults (σ 4.07, β 3, 50 m search, 10 m interpolation; whole traces, no live mode).
- Kalman filters (Mad Location Manager, KalmanLocationManager): not used, Core Location already filters; only
  the course could be smoothed.

## Map engines on small devices

From the comparison of watch map engines (December 2026), for rendering, caching and labels:
- mapsforge / VTM: https://github.com/mapsforge/mapsforge, https://github.com/mapsforge/vtm (tile cache,
  label layer, frame buffer).
- MapLibre Native: https://github.com/maplibre/maplibre-native (tile pyramid, collision index).
- libosmscout: https://github.com/Framstag/libosmscout (label layouter, tiled renderer).
- OsmAnd core: https://github.com/osmandapp/OsmAnd-core (symbols stage).
- Navit: https://github.com/navit-gps/navit (transform, graphics).
- Moving the last image instead of drawing anew (smooth movement): Leaflet's tiles moved by CSS transforms,
  https://github.com/Leaflet/Leaflet (GridLayer, `keepBuffer`); the phone's camera animations,
  `libs/drape_frontend/animation_constants.hpp`. GPUs emulated on the CPU, ruled out (need a JIT):
  SwiftShader https://github.com/google/swiftshader, Mesa llvmpipe https://docs.mesa3d.org/drivers/llvmpipe.html.
- Watch apps with code: OpenHikes https://github.com/ZsomborRajki/OpenHikes (tile memory budget),
  WatchMap https://github.com/RobertSasak/WatchMap, PebbleMaps https://github.com/TomBolger/PebbleMaps.

## Always On and ambient

From the study of the dimmed screens of watch navigation and workout apps (December 2026):
- Apple: https://developer.apple.com/documentation/watchos-apps/designing-your-app-for-the-always-on-state,
  https://developer.apple.com/design/human-interface-guidelines/always-on, WWDC21 10002 and 10009
  (https://developer.apple.com/videos/play/wwdc2021/10009/, the workout sample's `MetricsTimelineSchedule`:
  each second with the wrist down); the dimmed screen updated only by a timeline:
  https://developer.apple.com/forums/thread/712064.
- Wear OS: https://developer.android.com/training/wearables/always-on,
  https://developer.android.com/training/wearables/design/ongoing-activities; samples
  https://github.com/android/health-samples/tree/main/health-services/ExerciseSampleCompose and AlwaysOnKotlin
  (https://github.com/android/wear-os-samples/blob/988bd322a8347ac161b9c85ec356dfa1745ebf8c/AlwaysOnKotlin/compose/src/main/java/com/example/android/wearable/wear/alwayson/MainActivity.kt).
- Apps with code: GlanceMap https://github.com/GlanceMap/GlanceMap (ambient: a clock, guidance going on),
  trailwatch https://github.com/georgevgs/trailwatch (simplified map with the wrist down).
- Sports watches: https://the5krunner.com/2021/06/14/always-on-sports-displays-get-clever-on-gps-watches/.

## Formulas and grades

- Active energy: Keytel L.R. et al., J Sports Sci 23(3), 2005 (by heart rate); ACSM's Guidelines for
  Exercise Testing and Prescription, 11th ed., 2021 (walking, running); Ainsworth B.E. et al., Compendium
  of Physical Activities, Med Sci Sports Exerc 43(8), 2011 (cycling): `workout_energy.*`.
- Maximum heart rate by age: Tanaka H. et al., J Am Coll Cardiol 37(1), 2001 (208 − 0.7 × age): the heart
  rate zones.
- Hike difficulty: U.S. National Park Service hiking difficulty rating (Shenandoah National Park, length
  and ascent): trails' grades in `elevation_profile.*`.
- Ride difficulty: British Cycling grading of sportives (2013, length × climb): `elevation_profile.*`.
- Map matching: Newson P., Krumm J., "Hidden Markov Map Matching Through Noise and Sparseness",
  ACM SIGSPATIAL 2009 (the model Meili follows).

## Apple platform

- Human Interface Guidelines, Workouts: https://developer.apple.com/design/human-interface-guidelines/workouts
- Running workout sessions: https://developer.apple.com/documentation/healthkit/running-workout-sessions
- HKWorkoutRouteBuilder (the workout's route): https://developer.apple.com/documentation/healthkit/hkworkoutroutebuilder
- Location: desired accuracy, distance filter, activity type, background updates, heading:
  https://developer.apple.com/documentation/corelocation/getting-heading-and-course-information,
  https://developer.apple.com/documentation/corelocation/cllocationmanager/distancefilter
- Always On: https://developer.apple.com/documentation/watchos-apps/designing-your-app-for-the-always-on-state
- Power: https://developer.apple.com/documentation/xcode/measuring-your-app-s-power-use-with-power-profiler.md
- WWDC on workout apps and the Smart Stack: https://developer.apple.com/videos/play/wwdc2023/10023/,
  https://developer.apple.com/videos/play/wwdc2024/10205/, https://developer.apple.com/videos/play/wwdc2025/334/

## Wear OS platform

- Always On: https://developer.android.com/training/wearables/always-on
- Power: https://developer.android.com/training/wearables/apps/power

Studied for the Wear OS research (December 2026, [WEARABLES_WEAROS.md](WEARABLES_WEAROS.md)):

- Standalone apps (the manifest flag, phone detection): https://developer.android.com/training/wearables/apps/standalone-apps
- App quality (swipe to dismiss, Ongoing Activity for long tasks, 192 dp round screens, same package and key as the phone app): https://developer.android.com/docs/quality-guidelines/wear-app-quality
- Target API (35 from 31 August 2026): https://developer.android.com/google/play/requirements/target-sdk
- 64-bit requirement from 15 September 2026, 32-bit still delivered: https://developer.android.com/blog/posts/get-your-wear-os-apps-ready-for-the-64-bit-requirement
- 32-bit userspace of current watches (developer reports): Pixel Watch 4 https://github.com/JddAndrewLauren/hummingbird/pull/810,
  Pixel Watch 3 https://github.com/jpcottin/VulkanBreakoutWear/pull/3, Galaxy Watch 8 https://github.com/MocLG/Time-My-Galaxy/issues/17,
  Galaxy Watch Ultra 2 https://github.com/mcdax/wristcards/pull/23
- Emulator images (64-bit only since Wear OS 4): https://developer.android.com/training/wearables/get-started/emulator
- Watch heap minimums and hardware minimums: Android 16 CDD §2.4, §3.7 https://source.android.com/docs/compatibility/16/android-16-cdd
- Memory budgets (Wear OS 7.1): https://developer.android.com/topic/performance/memory/app-memory-budgets
- Watch specs: Galaxy Watch 4-9 and Pixel Watch 1-4 on Wikipedia (https://en.wikipedia.org/wiki/Samsung_Galaxy_Watch_8,
  https://en.wikipedia.org/wiki/Pixel_Watch_4 and the neighbouring pages), Snapdragon W5 https://www.cnx-software.com/2022/07/20/qualcomm-snapdragon-w5-and-w5-wearables-platforms-promise-higher-efficiency-and-performance/
- Versions: Wear OS 6 https://developer.android.com/training/wearables/versions/6/changes, Wear OS 7
  https://developer.android.com/training/wearables/versions/7/changes, what's new in Wear OS 7
  https://android-developers.googleblog.com/2026/05/whats-new-wear-os-7.html
- Location on the watch: https://developer.android.com/training/wearables/apps/location-detection;
  foreground service types: https://developer.android.com/develop/background-work/services/fgs/service-types
- Health Services exercises: https://developer.android.com/health-and-fitness/guides/health-services/active-data;
  Health Connect exercise routes: https://developer.android.com/health-and-fitness/health-connect/features/exercise-routes
- Ongoing Activity: https://developer.android.com/training/wearables/notifications/ongoing-activity;
  Live Updates: https://developer.android.com/training/wearables/notifications/live-updates
- Tiles: https://developer.android.com/training/wearables/tiles/get_started; Widgets: https://developer.android.com/training/wearables/widgets/migration;
  complications: https://developer.android.com/training/wearables/complications/exposing-data
- Network on the watch (Wi-Fi requests for big downloads): https://developer.android.com/training/wearables/data/network-communication;
  Data Layer clients and limits: https://developer.android.com/training/wearables/data/client-types
- Compose for Wear OS: https://developer.android.com/training/wearables/compose; rotary input:
  https://developer.android.com/training/wearables/compose/rotary-input
- Text to speech on the watch: https://android-developers.googleblog.com/2024/03/introducing-new-text-to-speech-engine-wear-os.html
- Wear OS map apps: Komoot https://www.bike-magazin.de/en/workshop/bike-computer/komoot-on-your-smartwatch-new-app-for-wear-os-android/,
  Google Maps offline on the watch https://support.google.com/wearos/answer/6056852, AllTrails
  https://support.alltrails.com/hc/en-us/articles/37215507920148-Downloading-and-using-the-AllTrails-Wear-OS-watch-app,
  Locus https://docs.locusmap.app/doku.php/manual:user_guide:add-ons:wearforlocus, Strava
  https://the5krunner.com/2026/11/30/quick-read-strava-wear-os/, WristNav https://boothy91.github.io/wrist-nav-site,
  GlanceMap https://github.com/GlanceMap, OsmAnd's stalled Wear layout https://www.github.com/osmandapp/OsmAnd/discussions/18502
- What Organic Maps users want on a watch: https://github.com/orgs/organicmaps/discussions/3273;
  upstream's companion plan: https://github.com/organicmaps/organicmaps/issues/12030

## Watch apps and devices to compare with

- WorkOutDoors (the most configurable Apple Watch map app; compass to the route when off it):
  https://apps.apple.com/us/app/workoutdoors/id1241909999
- Footpath (spoken turns, metrics changed by a long press, beside another workout):
  https://footpathapp.com/user-guide/apple-watch/
- Cartograph Maps (offline routing on the watch with BRouter): https://apps.apple.com/us/app/cartograph-maps-3/id1588186796
- WristTopo (climb alerts, Backtrack, published battery figures):
  https://apps.apple.com/us/app/wristtopo-maps-for-watch/id6739765329
- Gaia GPS on the watch: https://help.gaiagps.com/hc/en-us/articles/360058372613-Gaia-GPS-on-Apple-Watch
- komoot and Strava offline routes on the watch (2026): https://the5krunner.com/2026/01/26/komoot-apple-watch-app-review/,
  https://9to5mac.com/2026/01/28/apple-watch-offline-map-routes-debut-for-strava-and-komoot-apps/
- Apple Backtrack: https://support.apple.com/guide/watch/use-backtrack-to-retrace-your-steps-apd25bfcec3f/watchos
- GraphHopper round trips (`round_trip.distance`, `round_trip.seed`, a heading for the direction):
  https://docs.graphhopper.com
- Garmin back to start and navigation: https://the5krunner.com/garmin-features/navigation/back-to-start/
- COROS navigation (off route after 20 m for 10 s, repeated): https://coros.com/stories/latest-news/get-more-from-navigation
- Users on Garmin off-course alerts (why they turn them off):
  https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-7-series/286482/trail-run---routes---off-course-alerts-even-when-toggled-off/1613724
