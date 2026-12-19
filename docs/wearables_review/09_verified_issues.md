# 09. Verified issues: a skeptic's pass over reviews 01-08

Scope: every P0 and P1 finding of `01_core_architecture.md` … `08_engineering_release.md`, merged by root cause
and re-checked in the code on `wearables` at `8f941b8e` (2026-12-19). Read-only: nothing was built or run, except
two read-only commands (`git merge-base`, `tools/python/validate_translation_keys.py`) and one `gh api` read.
Paths are repo-relative. `W/` = `android/wear/src/main/java/app/organicmaps/wear/`,
`C/` = `android/wear/src/main/cpp/app/organicmaps/wear/core/`.

Verdicts: **CONFIRMED** (code says so), **PARTLY** (mechanism right, a stated fact or the impact wrong),
**REFUTED**, **UNVERIFIABLE** (needs a device or a store reviewer). Severity uses the brief's scale. Findings
that only block a store release (no runtime defect) are marked **RG** (release gate) and capped at P1: they are
not crashes, data loss or wrong guidance. Effort: S < 1 day, M 1-5 days, L > 1 week.

## 0. Facts the reviewers disagree on (settled)

| Topic | Claims | Settled |
|---|---|---|
| Merge base | Brief, 01, 07: `328293b3`; 08: `git merge-base wearables master` = `5ebf4f9b` | Both commands are right about different refs. Local `master` is stale (`5ebf4f9b`, 2026-12-02). `git merge-base wearables origin/master` = `328293b3` (2026-12-17); 9 upstream commits are not merged yet. Use `328293b3` and `origin/master`. |
| Size of the branch | Brief "~450 commits" | 401 commits on top of `328293b3`, of which 362 are not merges (`git rev-list --count`). |
| Line counts | 01: wearable ~6.5k + 4.3k tests; 04: Kotlin 14.5k in 95 files; 08: 7.2k + 4.5k, Kotlin 17.2k in 96 files | `wc -l` (blank lines and comments included): `libs/wearable` 7193, tests 4494 (165 `UNIT_TEST`s), Kotlin 17177 in 96 files, Swift 11097, ObjC++ bridge 4097, Wear JNI 3469. The lower numbers are probably non-blank counts. |
| watchOS `DEVELOPMENT_TEAM` | 03 IOS-21: "personal"; 08 ENG-02: upstream's | It is upstream's: `9Z6432XD7L` in `iphone/Watch/Watch.xcodeproj/project.pbxproj:2046,2089` is the same as in `iphone/Maps/Maps.xcodeproj/project.pbxproj:5691`. |
| Auto-pause flapping period | 05 PWR-01: "every ~17 s" | It flaps once per GPS fix: every 20 m / v, so every 20 s at 1 m/s. The pause comes 15-17 s after a fix and the resume at the next fix. |
| Pause back-dating | 01 CORE-04: "a bike pause is back-dated 5 s too late on Android" | Wrong while the CPU is awake: `Tick` fires at last fix + 10-12 s, and `min(now, last + 15 s)` is then `now`, the same as iOS. The 5 s error happens only when the non-wakeup `Handler` (`W/route/WorkoutEvents.kt:53`) ran after the CPU slept past last + 15 s. See V-28. |
| GPS mode "Saving" | 02 ALG-25, 05 PWR-03 | They agree. Wear maps Browse and Saving to `PRIORITY_HIGH_ACCURACY` at 1 s. |

## 1. Merged issues

Sorted by final severity. "src" lists the reviewer IDs merged into each row.

| V | Title | src | Verdict | Final sev | Deciding evidence | Fix (one line) | Eff |
|---|---|---|---|---|---|---|---|
| V-01 | No recovery after a crash, jetsam, LMK or dead battery: the workout, its track, the summary and the Health record are lost | IOS-01, WEAR-03, PWR-06 | CONFIRMED | **P0** | `iphone/Watch/WatchApp/OrganicMapsWatchApp.swift:30-31`: the delegate has only `handle(_ backgroundTasks:)`; `Navigator.swift:817` `summary.save()` runs only at the end; `W/route/NavigationService.kt:23` `START_NOT_STICKY`; `W/route/Navigator.kt:250` saves the history only on finish | Append-only journal (samples, lat/lons, pauses, type, route ids) every 30-60 s; on launch offer Resume/Save/Discard; iOS `handleActiveWorkoutRecovery` + `recoverActiveWorkoutSession`; Wear: adopt `OWNED_EXERCISE_IN_PROGRESS` | L |
| V-02 | Wear: the FGS starts with type `location` even without a location grant, so it crashes on Wear OS 5+ (API 34) | WEAR-01 | CONFIRMED | **P0** | `W/route/NavigationService.kt:30-31` returns `FOREGROUND_SERVICE_TYPE_LOCATION` unconditionally; `W/AppSession.kt:167` `recordOrMark()` → `startWorkout` with no permission check (STEM_2 / long STEM_1); targetSdk 36 (`android/gradle.properties:2`) | If `ACCESS_FINE/COARSE_LOCATION` is not granted, do not start: show the location access note. Robolectric test of `types()` | S |
| V-03 | One bad `.mwm` crashes the app on every start (both watches) | WEAR-02 | CONFIRMED | **P0** (rare trigger) | `libs/wearable/wearable_framework.cpp:93` `m_dataSource->RegisterMap(...)` has no try/catch, and `MwmSet::RegisterImpl` does not catch either; the phone catches it (`libs/map/features_fetcher.cpp:58-62`); no catch in `C/WearMapJni.cpp:124-127,367-370` or `iphone/Watch/WatchCoreApi/MWMWatchMap.mm:297-311` | `try/catch (RootException)` in `WearableFramework::RegisterMap`, log, return false; test with a truncated mwm | S |
| V-04 | A failed approach rebuild deletes the approach in the core; the user is then "off route" and gets rerouted straight to the finish, skipping start A | IOS-04 | CONFIRMED on **both** platforms | P1 | `MWMWatchRouter.mm:677` and `C/WearRouter.cpp:362` call `SetApproach` whatever the code is; `libs/wearable/route_builder.cpp:266` `approach.reset()`; `guidance.cpp:28-31` drops `m_approach` on null; `Navigator.swift:1328-1330` keeps the drawn approach on failure | Call `SetApproach` only when `code == NoError`; then move "rebuild the approach" into core guidance | S |
| V-05 | Auto-pause flaps (pause plus resume, two haptics) on each fix in GPS "Saving" (20 m) or LPM/hot (10 m) for slow walkers and slow riders | PWR-01 | CONFIRMED | P1 | `libs/wearable/power_policy.cpp:19,51` (20 m), `:16,56` (10 m); `workout_events.cpp:16,21` silent 15 s (10 s bike); resume at `:62` once 15 m from the anchor | Pass the plan's distance filter to `AutoPause`: silent = max(base, filter / stopSpeed · k); re-arm on plan change; test "Saving, 1 m/s walk, no pause" | S |
| V-06 | iOS: car navigation and "Drive" recordings are saved to Health as `.other` workouts, every walk as `.hiking`, and HR runs at workout rate in the car | IOS-03, PROD-02, PROD-11, PWR-05 | CONFIRMED | P1 | `iphone/Watch/WatchApp/WorkoutSession.swift:96-99` `default: .other`; `Navigator.swift:735` starts it for every type; `WorkoutSession.swift:221` `finishWorkout` saves it; Wear skips the car (`W/route/WorkoutSensors.kt:213`) | Car: no `HKWorkoutSession` (or `discardWorkout`); map walk/hike/ride from `workoutKind` through one core table | S |
| V-07 | iOS ignores the HK session's state changes: one ended by the system or another app goes unnoticed, and `start()` stays a no-op until relaunch | IOS-02 | CONFIRMED (code); field frequency unverifiable | P1 | `WorkoutSession.swift:298-299` `didChangeTo` is empty; `:93` `guard session == nil` | Handle `.ended`/`.stopped`/failure: save the builder, set `session = nil`, show a banner | S |
| V-08 | Guidance shares one serial queue with loops, trails, lines and elevation: a loop search freezes turn taps and off-route, and `cancelLoops` cancels reroutes | IOS-05, CORE-10 | CONFIRMED (structure; durations unmeasured) | P1 | `Navigator.swift:509,519` loops/trails on `queue`; `:1071-1073` drops positions while busy (`!isUpdating`); `MWMWatchRouter.mm:735-738` one shared `Cancel()`; Wear `RouterThread` is a single executor too | Two `RouteBuilder`s on two queues (guidance / planning), or block Loop/Trails while navigating | M |
| V-09 | Wear: possible use-after-free. After the 2 s timeout, `WearMap` (and its DataSource) is destroyed while a router job still reads it | WEAR-08 | CONFIRMED (mechanism); frequency unverifiable | P1 | `W/route/RouterThread.kt:85-92` `awaitTermination(2 s)`, no cancel first (`W/route/Navigator.kt:501-504`); `W/AppSession.kt:193-194` then `renderer.release()` → `nativeDestroy` | `nativeCancel` first, destroy `WearMap` from the router thread after the router is gone, or join without a timeout | S |
| V-10 | Wear distance has no jitter gate and grows while paused; it differs from watchOS's HK distance | ALG-02 | CONFIRMED | P1 | `libs/wearable/workout_route.cpp:60-63` adds every reachable step; `W/route/Workout.kt:125` `way.add` even when paused (only laps check `isPaused`, `:129`) | Add a step only past max(3 m, 0.5·A) from the last counted fix; take a `paused` flag | S |
| V-11 | Altitude: Wear splices ellipsoid GPS heights with sea-level DEM heights; both apps splice GPS and DEM; no barometer anywhere; a 5 m dead band on GPS noise | ALG-01 | CONFIRMED | P1 | `W/route/Workout.kt:124,128` `location.altitude` (WGS84 ellipsoid on Android) `?: routeAltitude()`; `Navigator.swift:986-990` the same splice; no `CMAltimeter`/`TYPE_PRESSURE` (grep) | One source per workout: barometer relative + one anchor; Wear `getMslAltitudeMeters`/`AltitudeConverter`; dead band by source | M |
| V-12 | Current speed/pace: stale at stops (refreshed only by new samples), missing above ~16.7 m/s (20 samples × 25 m < 30 s) | ALG-07 | CONFIRMED | P1 | `Navigator.swift:974,977` `guard samples.count != liveSamplesCount`, `suffix(20)`; `WorkoutSummary.swift:318-319` 5 s / 25 m; `workout_metrics.cpp:185-188`; `W/route/Recorder.kt:30,35` | Time-indexed (t, d) window evaluated on the 1 s tick at `now`; prefer the Doppler speed with an EMA | M |
| V-13 | Wear "Browse" and "Battery saving" run full GNSS at 1 s; only delivery is filtered | PWR-03 | CONFIRMED (code); the saving size is unmeasured | P1 | `W/map/MapModel.kt:710` `isFine = … plan.location != COARSE`; `:807` `INTERVAL_MS = 1000L`; `W/map/LocationSource.kt:61-62` HIGH_ACCURACY | Browse: 2-3 s interval; Saving: 5-10 s plus `setMaxUpdateDelayMillis` batching; measure GNSS time | S |
| V-14 | Wear ambient: the whole screen tree stays composed under the black overlay; 1 s tickers and marquees keep running | WEAR-10, PWR-04 | CONFIRMED (code); frames reaching the panel unmeasured | P1 | `W/ui/WearApp.kt:39-41` `Screens(state)` plus the overlay; `W/ui/MetricTiles.kt:45-52` `rememberSecond` loops `delay(1000)` | Do not compose `Screens` in ambient (hoist the NavController), or a `LocalAmbient` that stops the tickers | S |
| V-15 | Getting maps is fragile: Wear falls back to the BT proxy, no Range resume, no free-space check; phone→watch transfers have no failure/size/hash/progress; iOS `pendingMaps` can stick | WEAR-05, WEAR-17, IOS-07, PROD-08 | CONFIRMED; the double `unregisterNetworkCallback` crash is UNVERIFIABLE | P1 | `W/maps/MapDownloadWorker.kt:56-65` (`network.network` may be null, `temp.delete()` in `finally`); `W/maps/PhoneMaps.kt:44-55` no size/hash; `iphone/Maps/Core/Watch/WatchService.swift:150` `return [:]`, `:259-261` only logs; no `StatFs`/`volumeAvailableCapacity` (grep) | Size + hash in the transfer answer and check before install (this also closes V-03's main trigger); `StatFs` check; resume; no-Wi-Fi → settings intent; transfer-failed message | M |
| V-16 | Battery never read; no power log or budget; %/h unknown on every watch | PWR-07, PROD-04, PWR-06 (battery part) | CONFIRMED (absence) | P1 | no `batteryLevel`/`BatteryManager`/`ACTION_BATTERY_CHANGED` in `iphone/Watch` or `android/wear/src` (grep); `C/WearPlatform.cpp` `GetBatteryLevel()` returns 100 | Per-minute log of fixes/frames/compass events/battery %, then the 60-min protocol per device; end and save at ≤5 % | M |
| V-17 | No GPS state (acquiring / lost / denied); guidance freezes silently on the last distance | UX-07, WEAR-40 | CONFIRMED (absence) | P1 | `W/map/LocationSource.kt:68-73` overrides only `onLocationResult`; no fix-age state in `MapModel.swift` / `W/map/MapModel.kt` (grep) | Fix-age/accuracy state on the position button and a "Waiting for GPS…" row instead of the modal | M |
| V-18 | No manual Pause in either app | UX-06 | CONFIRMED | P1 (product) | `Navigator.swift:655` `workout.pause()` only from auto-pause; Wear `WorkoutClock.pause` only from events (`W/route/Workout.kt:212`) | Pause/Resume as the first control; reuse the auto-pause path | M |
| V-19 | watchOS contrast: white text on yellow, orange, cyan and green banners; the Always On turn sign is dark green on black (3.6:1) | UX-01, UX-02 | CONFIRMED | P1 | `NavigationViews.swift:74,78` `.foregroundStyle(.white)` on `color`; `:211` + `:1740` `navigationPanel = (0.12, 0.45, 0.24)` | Port Wear's dark guidance fills and bright AOD colours (`W/ui/NavigationBars.kt:266-272`, `AlwaysOnScreen.kt:240`) | S |
| V-20 | Never run on a real watch: the armeabi-v7a (the only Wear ABI on current watches) and arm64_32 builds have never executed | PROD-01 | CONFIRMED (per the project's docs) | P1·RG, first in order | `docs/WEARABLES_STATUS.md:57-59`; `docs/WEARABLES_WEAROS.md:95-103` | A device lab (SE 2, Series, Ultra; Galaxy Watch 4/5, Pixel Watch 3) and a 10-step smoke list | L |
| V-21 | No CI has ever run on watch code | ENG-01, IOS-10 (CI part) | CONFIRMED | P0→**P1·RG** | `gh api repos/a-nasstrom/organicmaps/actions/permissions` → `{"enabled":false}`; `.github/workflows/build-cmake.yaml:5-7` push only on `master` | Enable Actions; add `wearables` to `on.push.branches`, or open topic branches as PRs into `wearables`; add an `OMapsWatch` watchOS build | S |
| V-22 | iOS release identity: upstream team and bundle IDs, fastlane does not know the watch, no watch AppIcon, no watch privacy manifest, version 1.0/1 hard-coded | ENG-02, ENG-03, PROD-05, PROD-06, IOS-21 | CONFIRMED (manifest-per-bundle rule: medium confidence) | P0→**P1·RG** | `Watch.xcodeproj/project.pbxproj:2046,2069,2112` (`9Z6432XD7L`, `app.organicmaps.watchkitapp`); `Images.xcassets` has 4 imagesets, no AppIcon; only `iphone/Maps/PrivacyInfo.xcprivacy` | One fork xcconfig (team, bundle prefix, name) for every target; AppIcon; `PrivacyInfo.xcprivacy` in the watch target | M |
| V-23 | Android release readiness: `app.organicmaps` id and key, no R8 (31.6 MB dex), phone link only in Google debug/beta, version mismatch looks like "not connected" | ENG-04, WEAR-09, WEAR-14 | CONFIRMED | P1·RG | `android/app/build.gradle:216-219` (`googleDebug`/`googleBeta` only, same as upstream `328293b3`); `WearNavigationDataMapCodec.kt:22` `!= VERSION` → null | Own appId/key; R8 with keep rules for JNI up-calls (`WearStrings`, `TextMeasurer.measure`, …); a version capability that says "update X" | M |
| V-24 | No OpenStreetMap attribution and no license texts on either watch | PROD-03 | CONFIRMED (absence) | P1·RG | grep `openstreetmap\|©\|copyright` over `iphone/Watch/WatchApp/*.swift`, `W/`, `android/wear/src/main/res/values/` finds no attribution (only a type string) | "© OpenStreetMap" on the map plus an About/licenses screen built from `data/copyright.html` | S |
| V-25 | Store health/FGS/Health Connect declarations not prepared | PROD-07 | UNVERIFIABLE (store policy, not code) | P1·RG | `android/wear/src/main/AndroidManifest.xml:16-35,74,78` declare the sensitive permissions and FGS types | Privacy policy, Data safety, HC and FGS declarations with demo videos | S |
| V-26 | What the watch records does not reach the phone as a track | IOS-08 | PARTLY | P1 (product) | iOS: every `WatchProtocol.Kind` (`iphone/Watch/Shared/WatchProtocol.swift:18-36`) is phone→watch or a watch request. Wear **does** send workouts with their route to Health Connect (`WearHealthData.PATH_WORKOUTS`), but not to OM as a track/GPX | `track.push` (GPX/KML) watch→phone on both, imported into a "From watch" list | M |
| V-27 | Policy written twice (Swift + Kotlin) and the bridge logic written twice (ObjC++ + JNI C++) | CORE-02, CORE-03, IOS-12, PROD-14 | CONFIRMED | P1→**P2** (root cause of V-04, V-28, V-30, V-32; not a defect by itself) | `C/WearRouter.hpp:45` "What MWMWatchRouter does on watchOS"; `kLabelsIntervalSeconds = 0.15` in `MWMWatchMap.mm:62` and `C/WearMap.cpp:28`; `W/route/WorkoutSummary.kt:61-62` copies `kShortWorkoutMeters` | Promote `WearRouter`/`WearMap` logic into `libs/wearable`; core `NavigationSession`/`WorkoutSession` driven by `Tick(now)` | L |
| V-28 | Auto-pause timing: the slow 8 s and the silent 15 s count as moving; resume metres are added with no time; Kotlin hard-codes 15 s; the iOS ticker wakes every 2 s | ALG-06, CORE-04, PWR-08 | PARTLY (CORE-04's magnitude wrong, see §0) | P1→**P2** | `workout_events.cpp:49-57` pauses at the decision fix; `Navigator.swift:619-620` `.now`; `W/route/WorkoutEvents.kt:53,136` `SILENT_MS = 15_000L` | `AutoPause` returns the event with its effective time (`m_slowSince` / last fix); delete `SILENT_MS`; sleep until the deadline | S |
| V-29 | Energy is "active" on watchOS and "total" on Wear under the same label | ALG-03 | CONFIRMED | P1→**P2** (a label, the value is right for what it is) | `W/route/WorkoutSensors.kt:162` `CALORIES_TOTAL`; `WorkoutSession.swift:288` `activeEnergyBurned` | Label Wear "Total calories", or subtract 1 kcal/kg/h with a weight setting | S |
| V-30 | Max HR "Auto" is Tanaka on watchOS and "zones off" on Wear; history recomputes zones with today's max | ALG-04, CORE-06 | CONFIRMED | P1→**P2** (parity) | `W/ui/MetricTiles.kt:147-149` `takeIf { maximum > 0 }`; `WorkoutSession.swift:45-46` falls back to the age | Ask for the birth year once on Wear; store the max HR used with each workout | S |
| V-31 | Arrival/sunset: the start check drops the approach time; rests are not in the ETA; no margin | ALG-05 | PARTLY: the approach drop is a bug; the rest that is left is a model choice | P2 | `Navigator.swift:692-695` sets `phase = .navigating` before `checkDaylight(force: true)`, then `:907` adds `approachTimeSeconds` only in `.preview` | Check before the phase change, or always add the approach; learn a stop ratio in `PersonalPace` later | S |
| V-32 | iOS shows the full turn panel all the time; Wear only 60/150/400 m before the turn | IOS-09 | CONFIRMED | P1→**P2** (parity/UX) | `MapScreen.swift:248-249` `TurnPanel` whenever `distanceToTurn != nil`; `W/route/Route.kt:24-30` | Core `turn_notice` helper {full, compact, hidden} used by both | S |
| V-33 | Wear never re-plans when Battery Saver or the thermal state changes | PWR-02, WEAR-16 | CONFIRMED | P1→**P2** (the LPM row changes only the filter, compass and fps, not the GNSS duty, V-13) | no `ACTION_POWER_SAVE_MODE_CHANGED` / `addThermalStatusListener` in `android/wear` (grep); `W/map/MapModel.kt:689-692` reads them only in `updatePower` | Register both, call `updatePower()` | S |
| V-34 | The catalog mutex is held during the BLAKE3 of a whole map, which stalls the render thread | WEAR-06 | CONFIRMED | P1→**P2** (jank at download end) | `C/WearCatalog.hpp:17-18`; `C/WearCatalogJni.cpp:150` `CheckFile` inside `With`; `libs/wearable/maps_catalog.cpp:188` hashes; `C/WearMap.cpp:527,539` render thread | Read the expected size/hash under the lock, hash outside it | S |
| V-35 | Wear main thread waits on an unbounded latch for the surface, and up to 2 s in `onDestroy` | WEAR-07 | CONFIRMED (ANR risk unmeasured) | P1→**P2** | `W/map/MapRenderer.kt:185-197` `done.await()`; `W/route/RouterThread.kt:91` | Wait only on `surfaceDestroyed`; release the router asynchronously (with V-09) | S |
| V-36 | Infinite marquee on every overflowing label | WEAR-11, IOS-19 | CONFIRMED | P1→**P2** (frames only while bright; the user wants a marquee) | `W/ui/ListRows.kt:59` `iterations = Int.MAX_VALUE` | 2-3 iterations, restart on change or tap; never in ambient | S |
| V-37 | Wear access notes tear down the NavHost and the map surface mid-session | WEAR-12 | CONFIRMED | P1→**P2** (state loss, no data loss) | `W/ui/WearApp.kt:63-79` `return@AppScaffold` before `rememberSwipeDismissableNavController()` (`:80`) | Notes as an overlay or a nav destination | S |
| V-38 | Text and targets: Wear density × 0.85 on 192 dp (48 dp targets → ~41 dp, font scale overridden), small Wear metric values, watchOS ignores Dynamic Type | WEAR-13, UX-05, UX-04, UX-08 | CONFIRMED | P1→**P2** (a11y/quality; the look is the user's choice) | `W/ui/WearApp.kt:54-55` `Density(density * scale, …)`; `NavigationViews.swift:73` `.system(size: 13)` and similar | Scale the app's own constants and type, keep 48 dp / 44 pt hit areas, `@ScaledMetric` | M |
| V-39 | The phone's route travels inline in the state DataItem (100 KB cap); a long route also loses `mode = NAVIGATION` | WEAR-04 | CONFIRMED | P1→**P2** (needs >~12k points after 1 m DP: car-length routes; car mode is to be cut) | `android/libs/wear-protocol-gms/.../WearNavigationDataMapCodec.kt:15` `putFloatArray`; `GmsWearNavigationPublisher.kt:131-137` | Mode in its own item; route as an `Asset` or cap the points | S |
| V-40 | Labels are placed again whenever the heading or zoom changes | CORE-07 | PARTLY: CPU frames are already throttled (≤15/s while moving, `MapModel.swift:122,1300`; the compositor transforms between them), so it is per composed frame, not per vsync | P1→**P2** until measured | `MWMWatchMap.mm:73-74` `SameScale` requires the same heading; `:691-702` | Measure with the existing "Labels" signpost first; rotate the placed labels for small heading deltas | M |
| V-41 | App layers untested: 0 Swift test targets, no tests of the Wear services/JNI/downloads | IOS-10, ENG-09 | CONFIRMED | P1→**P2** (highest-leverage P2) | `Watch.xcodeproj` has 1 `PBXNativeTarget` (the app); 19 Kotlin test files, none under `W/maps` | XCTest for `WatchProtocol` and the planning state; Kotlin tests for `MapDownloadWorker` and `NavigationService.types` | M |
| V-42 | The strings-check gate fails today | ENG-05 | CONFIRMED (ran it: exit 1, 4 keys) | P1→**P2** | `validate_translation_keys.py`: `watch_mark_place`, `watch_start_workout`, `watch_workout_drive`, `watch_workout_walk` | Delete `watch_start_workout`; teach the validator the App Intents literals | S |
| V-43 | Upstream-sync risk: upstream's `android/wear` files deleted; phone routing behaviour changed | ENG-07 | CONFIRMED | P1→**P2** | `git diff --diff-filter=D 328293b3 wearables -- android/wear` → `MainActivity.kt`, `RemainingTimeFormatter.kt` + 2 tests; `libs/routing/edge_estimator.cpp` +37 | Own module for the fork's Wear app; upstream the routing edits (PR #14523) | M |
| V-44 | iOS: background downloads that finish while the app is not running may be deleted at relaunch | IOS-06 | UNVERIFIABLE (URLSession relaunch ordering); the side claim "retry after relaunch fails at once" is CONFIRMED | P1→**P2** until reproduced | `MapDownloader.swift:59-66` async `getAllTasks`; `:199-202` deletes when `states[id] == nil`; `:238` `servers?.count ?? 0` | Persist the download intents and the cancelled set; load the servers lazily in `retry` | S |
| V-45 | Critical numbers (off-route distance, sunset time) scroll inside the marquee | UX-03 | CONFIRMED | P1→**P2** | `MapScreen.swift:231,234` `"\(L("watch_off_route")) · \(distance.formatted)"` into a marquee `StatusPanel` (the AOD `state(...)` at `NavigationViews.swift:206` scales instead, OK) | A fixed trailing value with the marquee only on the label | S |
| V-46 | No crash or diagnostics path | PROD-09 | CONFIRMED (absence) | P1→**P2** | no `getHistoricalProcessExitReasons` in `android/wear/src` (grep) | Store vitals + a last-exit ring buffer + "Send report" through the phone | S |
| V-47 | No complication/tile to start from the watch face | PROD-10 | CONFIRMED (absence) | P1→**P2** (roadmap steps 13/W6, not a defect) | no `TileService`/`ComplicationDataSourceService`/WidgetKit (grep) | A minimal tile and complication | M |
| V-48 | "The watch's router is never cleared: stale map handles and graph caches for the app's lifetime" | CORE-01 | **REFUTED** | P3 (hygiene) | `libs/routing/index_router.cpp:485-488` a `SCOPE_GUARD` runs `ClearRouteCalculationState()` (`FreeHandles()`, road graph) after **every** `CalculateRoute`; the world graph and `IndexGraphLoader` are made per build (`:747`, `:1367-1383`); the watch always passes `adjustToPrevRoute = false` (`libs/wearable/route_builder.cpp:302,441`), so `m_lastRoute` is never used | Optional: `m_router->ClearState()` when guidance ends | S |

## 2. Notes where the verdict or the severity differs from the reviewer

**V-01 (P0 kept, three reviewers merged).** IOS-01 rated it P0, WEAR-03 and PWR-06 P1. I settle on P0. Every
other crash on this list (V-02, V-03, V-09) and every battery death on a long hike turns into the loss of the
whole recording because of it. The sub-claims "an orphaned HK session keeps the green indicator / blocks the next
`startActivity`" are UNVERIFIABLE without a device. Wear already ends its own stale exercise at the next start
(`W/route/WorkoutSensors.kt:88-97`), so the HR sensors run on only until then; that part of WEAR-03 is right.

**V-02 (P0 kept).** The platform rule is correct. From API 34, `startForeground` with type `location` requires a
granted `ACCESS_COARSE_LOCATION` or `ACCESS_FINE_LOCATION` and throws `SecurityException` without it. The app
targets 36 (`android/gradle.properties:2`). The `health` type is gated correctly (`NavigationService.kt:31`); only
`location` is not. The user can reach the path without the grant: refuse location at the first ask
(`W/MapActivity.kt:79-82` asks once), then press STEM_2. P0 because it is a deterministic crash on a reachable
path.

**V-03 (P0 kept, with a caveat).** The main trigger is a phone-sent map. Server downloads are hash-checked before
the atomic rename (`W/maps/MapDownloadWorker.kt:95`; iOS `MapDownloader.swift` checks against the catalog);
phone-sent maps are not (`W/maps/PhoneMaps.kt:49-51`, `iphone/Watch/WatchApp/PhoneLink.swift:151-163`). CLAUDE.md
lets the app crash on data corrupted on disk after a verified download, with one explicit exception: map
registration at start (`Framework::RegisterAllMaps()`) must survive broken files. `WearableFramework::RegisterMaps`
is the watch's equivalent. The trigger is rare, but the result is a crash loop at every start that only "clear
data" ends, which also deletes recordings and places. The fix is a 5-line try/catch, so treat it as P0 and do it
first. The iOS bridge has the same gap; reviewer 04 mentioned it only in passing.

**V-04 (stronger than the reviewer said).** IOS-04 filed it against iOS. The Wear bridge has the identical
pattern (`C/WearRouter.cpp:356-362`), so it is a two-platform wrong-guidance bug with a one-line fix in both
bridges. It is P1 and not P0 only because it needs a failed approach build (no road from the user to the start).

**V-05 (P1 kept).** The trace, verified, for a 1 m/s walk in Saving mode: fixes arrive every 20 s. `Tick` pauses
15 s after a fix (`workout_events.cpp:21`). The next fix is 20 m from the anchor, which is ≥ the 15 m threshold
when A ≤ 10 m (`:62`), so it resumes. That is two haptics per fix (`Navigator.swift:656,661`), and about 20 % of
moving time is lost. Auto-pause is off on tracks and trails (`Navigator.swift:610`), so hikes on tracks are not
affected. Free walks, point-to-point walks and rides are.

**V-21/V-22/V-23/V-24 (ENG-01..03 from P0 to P1·RG).** All verified, all real, all cheap. None crashes, loses data
or misguides a user of today's builds. They block a store release and nothing else, so they go to the release
checklist, not to the runtime-bug queue.

**V-28 (PARTLY).** The core decides the pause at the last slow fix (`workout_events.cpp:51-57`) and iOS applies it
at that fix's timestamp (`Navigator.swift:632`) or at `.now` from the ticker (`:620`). So both platforms count the
8 s (slow) or 15 s (silent) as moving. That is ALG-06, correct. The *difference* between the platforms is
≤ 2 s per pause while awake, not 5 s (see §0). Severity P2: it is a few percent of moving time, and V-05 is the
case that hurts.

**V-31 (PARTLY).** "ETA ignores rests" is a model choice that the docs state (moving time). The real bug is the
start-time check: it runs after `phase = .navigating`, so the approach time is never added. Wear skips the
daylight check on the approach altogether (`W/route/Guide.kt:202-204`).

**V-40 (PARTLY).** The mechanism is right. "Every frame while the map turns" overstates it: on iOS new CPU frames
come at most every 1/15 s while moving, and the layer transform covers the frames in between. No one has
measured the cost, and the signposts exist (`MWMWatchMap.mm:705-707`). Measure before optimizing.

**V-26 (PARTLY).** True for iOS. On Wear the workout with its route goes to the phone's Health Connect, in
debug/beta phone builds only (V-23), but never as an OM track or GPX.

## 3. Reviewer claims refuted or corrected (Fable: skip these)

1. **CORE-01**, the stale router and graph caches kept for the app's lifetime: refuted. `IndexRouter` clears its
   handles and road graph after every build and rebuilds the world graph per build. `adjustToPrevRoute` is always
   false on the watch. Do not add `OnMapsChanged`/version plumbing for this.
2. **CORE-04**, "a bike pause is back-dated 5 s too late on Android": wrong while awake. The two platforms differ
   by ≤ 2 s; the 5 s appears only after the CPU slept. Fix the shared cause (V-28) instead.
3. **IOS-21**, "personal `DEVELOPMENT_TEAM`": it is upstream's team ID, the same as in the iPhone project.
4. **PWR-01**, "every ~17 s": it is once per fix, every 20 m / v. The bug itself stands.
5. **Brief**: `git merge-base wearables master` gives `5ebf4f9b` because local `master` is stale; the base is
   `328293b3` = merge-base with `origin/master`. 401 commits, not ~450.
6. **Reviewer 04's line counts** (14.5k Kotlin in 95 files) and **01's** (6.5k core): 17.2k in 96 files, and 7.2k.
7. **ENG-01/02/03 as P0**: release gates, not runtime P0s (V-21, V-22).
8. **ALG-03** as a wrong value: Wear's `CALORIES_TOTAL` is the correct total; the defect is the label/parity.
9. Already refuted by reviewer 04 and confirmed here as not a bug: "Kotlin shows the lap over rerouting / wrong
   way" (`W/ui/NavigationBars.kt:228-233`, `W/route/Guide.kt:75-96`), "`res/drawable` is large", and "Health
   Connect duplicates on retry" (`clientRecordId`).
10. **WEAR-05**, the double-unregister crash in `FastNetwork.release()` (`W/maps/MapDownloadWorker.kt:186`):
    unverifiable from code alone (it depends on the Android version's `onUnavailable` handling). Test on an
    emulator with Wi-Fi off before "fixing"; wrapping `release()` in a try is harmless either way.

## 4. Suggested order for Fable

1. S fixes that remove crashes and wrong guidance: V-02, V-03, V-04 (both bridges), V-05, V-06, V-07, V-09, V-10.
2. V-01 (journal plus recovery): the largest item, and the one that protects against everything else.
3. Measurement before tuning: V-16 power log, then V-13/V-14/V-33/V-40 with numbers.
4. Release-gate batch, mostly S: V-21, V-42, V-22, V-23, V-24, V-25, then V-20 on real watches.
5. Metric correctness: V-11, V-12, V-28, V-29, V-30, V-31; move each into the core as it is fixed (V-27), so the
   fix is written once.

## 5. Not re-checked here (trust level = the reviewer's)

UX-04/05/08 sizes in physical units, IOS-02's field behaviour, and the 4-second HR/AOD cost claims of PWR-05 were
read only at the cited lines, not traced. Every P2/P3 finding of reviews 01-08 that is not merged above was out of
scope for this pass.
