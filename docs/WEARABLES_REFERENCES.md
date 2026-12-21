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

## Walking between GPS fixes

Candidates for [stage I](WEARABLES_PLAN.md#i-walking-between-gps-fixes), reviewed on 2026-12-21.
The [source review](wearables_research/gps_between_fixes.md) covers the watch platforms and limitations.

- PopkaStudio, [live projection](https://github.com/PopaSpinka/PopkaStudio/blob/3d0287b63732cba303c274d78e7a96fcc01fa013/firmware/PopkaWatch/gpsmap.h#L548-L569) and [two-second prediction](https://github.com/PopaSpinka/PopkaStudio/blob/3d0287b63732cba303c274d78e7a96fcc01fa013/firmware/PopkaWatch/gpsmap.h#L611-L624).
  [Route position and tangent](https://github.com/PopaSpinka/PopkaStudio/blob/3d0287b63732cba303c274d78e7a96fcc01fa013/firmware/PopkaWatch/gpsmap.h#L172-L189), [camera rotation](https://github.com/PopaSpinka/PopkaStudio/blob/3d0287b63732cba303c274d78e7a96fcc01fa013/firmware/PopkaWatch/gpsmap.h#L2379-L2398)
  and [preparing the next map image](https://github.com/PopaSpinka/PopkaStudio/blob/3d0287b63732cba303c274d78e7a96fcc01fa013/firmware/PopkaWatch/gpsmap.h#L2542-L2552) are separate from the
  [simulated drive](https://github.com/PopaSpinka/PopkaStudio/blob/3d0287b63732cba303c274d78e7a96fcc01fa013/firmware/PopkaWatch/gpsmap.h#L367-L430). See the [stage H study](wearables_research/neon_side.md) for layouts.
- Organic Maps [Extrapolator](../libs/map/extrapolation/extrapolator.hpp) and
  [RoutingManager](../libs/map/routing_manager.cpp) for a speed-only comparison on short gaps.
- OsmAnd [predictLocations](https://github.com/osmandapp/OsmAnd/blob/42957d0994d0003cd4f9a4ddb6d3615aeb87e6e9/OsmAnd/src/net/osmand/plus/routing/RoutingHelperUtils.java#L309-L350) projects travel along the route.
  MapLibre Native [LocationAnimatorCoordinator](https://github.com/maplibre/maplibre-native/blob/3541dcac6e031d277d4e0deda83be46946873d4c/platform/android/MapLibreAndroid/src/main/java/org/maplibre/android/location/LocationAnimatorCoordinator.java#L108-L166)
  animates through intermediate positions toward a timed target.
- SmartNavi schedules GPS corrections by step count in [Core.java](https://github.com/Phantast/smartnavi/blob/582f57b00357137c8b1a4d243424b9e2dc594f93/smartnaviapp/src/main/java/com/ilm/sandwich/sensors/Core.java#L473-L493).
- Tracelet estimates steps, displacement and uncertainty during GPS gaps in
  [Swift](https://github.com/Ikolvi/Tracelet/blob/0f39237096d7528a09a75f20a54e1983d6dd8a07/sdk/ios/Sources/TraceletSDK/location/DeadReckoningEngine.swift) and [Kotlin](https://github.com/Ikolvi/Tracelet/blob/0f39237096d7528a09a75f20a54e1983d6dd8a07/sdk/android/tracelet-sdk/src/main/kotlin/com/ikolvi/tracelet/sdk/location/DeadReckoningEngine.kt).
- Dead Reckoning Pro estimates scale and heading bias in [GPSCalibrator.java](https://github.com/SaturnXIII/Dead-Reckoning-Pro/blob/906bdd64c4790cdd26fcb1c62ef6c06a359cdea7/app/src/main/java/nisargpatel/deadreckoning/sensor/GPSCalibrator.java).
- PositionMe predicts on steps and checks GNSS fixes in [FusionManager.java](https://github.com/jagsnapuri/positionme-indoor-positioning/blob/main/app/src/main/java/com/openpositioning/PositionMe/positioning/FusionManager.java).

- Peilung reads live and past distance with [CMPedometer](https://github.com/excelano/peilung/blob/6538e38c0982587fd7e8cc6c9a027641f1d6c83c/Shared/Odometer/Pedometer.swift).
- MultiGait estimates step length from wrist acceleration using [Weinberg](https://github.com/DMegaritis/multigait/blob/f448ff241d11b2d360c61fc74019ad24a06dc9a3/src/multigait/SL/SL1.py),
  [Kim](https://github.com/DMegaritis/multigait/blob/f448ff241d11b2d360c61fc74019ad24a06dc9a3/src/multigait/SL/SL2.py) and [Bylemans](https://github.com/DMegaritis/multigait/blob/f448ff241d11b2d360c61fc74019ad24a06dc9a3/src/multigait/SL/SL3.py).
- Breadcrumb Trek separates device heading from travel direction in [ConstrainedCourseObserver.hpp](https://github.com/Rish2103/breadcrumb-trek/blob/656e4da6134502cf386d66eb0e37dd6410937b18/native/pdr/ConstrainedCourseObserver.hpp).
  [Step updates](https://github.com/Rish2103/breadcrumb-trek/blob/656e4da6134502cf386d66eb0e37dd6410937b18/native/pdr/PdrEngine.hpp#L123-L165), [A/B replay](https://github.com/Rish2103/breadcrumb-trek/blob/656e4da6134502cf386d66eb0e37dd6410937b18/native-tests/tests/M38ProductionPdrReplay.cpp),
  [scenario generator](https://github.com/Rish2103/breadcrumb-trek/blob/656e4da6134502cf386d66eb0e37dd6410937b18/tools/analysis/generate_m37_scenarios.py) and
  [POCO recording](https://github.com/Rish2103/breadcrumb-trek/blob/656e4da6134502cf386d66eb0e37dd6410937b18/data/poco_walk_recording_latest.csv).
- Wayfinder checks the compass against the gyroscope and magnetic field in [HeadingFusion.swift](https://github.com/dougmurray/wayfinder/blob/0c5a88499aff75631f93dfa7c604defb726a00b1/Wayfinder/Core/HeadingFusion.swift).
- Trackcycle stops and restarts location requests on changes of bearing in [DataCollectionFragment.kt](https://github.com/Elsklivet/Trackcycle/blob/b4d183bc39ba77307b8d13fe94b77498317bb2cb/app/src/main/java/com/elsklivet/trackcycle/DataCollectionFragment.kt#L674-L711).
- Bangle.js 2 limits the time spent looking for fixes in [gpssetup.js](https://github.com/espruino/BangleApps/blob/8938acebeb4a0be42bddb19f78c6bf7358678ab1/apps/gpssetup/gpssetup.js#L164-L205).

Research behind the [navigation experiments](wearables_research/gps_between_fixes.md#алгоритм-навигации-для-trilvo)

- [Lin et al., 2023](https://doi.org/10.5194/isprs-archives-XLVIII-1-W1-2023-235-2023), Table 1,
  reports whole-walk errors for Apple Watch inertial measurements combined with GNSS on two outdoor walks.
- [Lee et al., 2025](https://www.ion.org/publications/abstract.cfm?articleID=20186) separate wrist
  motion from walking direction. [Lee and Park, 2026](https://doi.org/10.33012/2026.20563) test an
  adaptive MC-EKF against a conventional extended Kalman filter on smartwatch PDR and GNSS.
- [Kwon and Cho, 2026](https://doi.org/10.1109/ICAIIC68212.2026.11454351) use walking detection,
  steps and turns to match wrist data to an urban pedestrian graph.
- [Multi-hypothesis particle filtering for PDR, 2016](https://doi.org/10.1109/IPIN.2016.7743614)
  tests graph constraints and calibration with handheld sensors.
- [Kjærgaard et al., 2011](https://doi.org/10.1145/1999995.2000025) use heading changes and estimated
  trajectory error to schedule GPS on phones. Measure energy separately on watches.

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
- A load carried on foot (the Backpack setting): Pandolf K.B., Givoni B., Goldman R.F., "Predicting energy
  expenditure with loads while standing or walking very slowly", J Appl Physiol 43(4):577-581, 1977. Its equation with
  the load less the same without it, 2 (W + L) (L / W)^2 + eta L (1.5 V^2 + 0.35 V G) W, on top of the ACSM's cost of
  the body; eta = 1.0 (treadmill or paved, as the ACSM's), downhill as level (Pandolf's equation, like the ACSM's, is
  for the level and uphill; the later downhill correction of Santee et al., USARIEM, 2003, would lower it, not used).
  `WorkoutEnergy::GetLoadKcalPerMinute`.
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
