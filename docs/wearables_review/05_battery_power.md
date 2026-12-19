# 05. Battery and power: both watches, end to end

Reviewer scope: every power consumer of the Apple Watch app (`iphone/Watch/WatchApp/`) and the Wear OS app
(`android/wear/`), the shared policy `libs/wearable/power_policy.{hpp,cpp}`, the phone link, and what is missing
(budget model, measurement, low-battery modes, step 14 "battery in sight"). Branch `wearables`, read on
2026-12-18. Read-only: nothing was built or measured on a device. "Verified" means read in code; "inferred" means
reasoned from code plus platform knowledge; all %/h figures are hypotheses until measured (see section 6).

## 0. TL;DR

1. The policy is real and wired on both platforms: GPS off when not navigating/recording and not looking, no
   compass off the map, no map in Always On, frames only on change. The research's P0 list
   (`docs/wearables_research/power.md` table, items 1-5, 7, 10, 13) is implemented. Do not undo it.
2. Biggest real bug found: the "Battery saving" GPS mode (20 m filter) makes auto-pause pause and resume every
   ~17 s for anyone walking slower than 1.33 m/s, with a stop/start haptic each time (PWR-01, both platforms).
3. Android's "Battery saving" and "browse" modes save almost nothing on the GPS: every non-rest request is
   `PRIORITY_HIGH_ACCURACY` at 1 s (PWR-03). Android also never re-plans when Battery Saver or the thermal state
   changes (PWR-02), and keeps the hidden screens recomposing every second in ambient (PWR-04).
4. Nothing reads the battery level on either watch; a recording lives only in memory, so a watch that dies at the
   end of a long hike loses the whole track (PWR-06). Step 14 is not started.
5. There is no measurement harness. The only budget numbers are competitors' (Workout app 5-6 %/h, WorkOutDoors
   10-11 %/h on Ultra 3, from the research). A per-minute power log (counters + battery) is the first thing to
   build; without it no change below can be judged.

## 1. What the policy says vs what each app does

`GetPowerPlan` (`libs/wearable/power_policy.cpp:28-77`), verified:

| Input state | location | filter | compass | drawsMap | min frame |
|---|---|---|---|---|---|
| active, Maximum | Precise | 0 (every fix) | visible && map && !saves | map && visible | 0 / 0.5 s saves / 2 s critical |
| active, stationary (Auto/Saving) | Coarse | 20 m | same | same | same |
| active, Saving, moving | Browse | 20 m | same | same | same |
| active, Auto, moving | Precise | 5 m (10 m when LPM or thermal >= Serious) | same | same | same |
| not active, visible | Browse | 10 m | same | same | same |
| not active, not visible | Off | - | off | off | - |

`saves = isLowPower || thermal >= Serious`. `m_isAlwaysOn` is an input that `GetPowerPlan` never reads
(`power_policy.hpp:37`; no use in the .cpp) - Always On is expressed only as `isVisible=false` (PWR-14).

How the platforms turn the plan into sensors:

| Plan field | watchOS (`MapModel.swift:1443-1484`) | Wear OS (`map/MapModel.kt:689-726`, `LocationSource.kt`) |
|---|---|---|
| Precise | `kCLLocationAccuracyBest` + `distanceFilter` | Fused `PRIORITY_HIGH_ACCURACY`, interval 1 s, min distance |
| Browse | `kCLLocationAccuracyNearestTenMeters` | **also `PRIORITY_HIGH_ACCURACY`, 1 s** (`MapModel.kt:710`) |
| Coarse (rest) | `kCLLocationAccuracyHundredMeters`, 20 m | **not used**: fine GPS every 15 s, and only with the wrist down (`MapModel.kt:699,712`) |
| backgroundLocation | `allowsBackgroundLocationUpdates` | ignored; the foreground service `NavigationService` (type location/health) does it |
| compass | `startUpdatingHeading`, `headingFilter` 5 deg (filtered in locationd) | `TYPE_ROTATION_VECTOR` at `SENSOR_DELAY_UI` (~16-60 Hz), 5 deg filtered in app code after each wake |
| drawsMap / min frame | `requestRender` guard + throttle (`MapModel.swift:1289-1340`) | `MapRenderer.display/composeWhenAllowed` (`MapRenderer.kt:509-547`) |
| isLowPower / thermal | read at each `updatePower`, **and** observed via `NSProcessInfoPowerStateDidChange` / `thermalStateDidChangeNotification` (`MapModel.swift:412`) | read only when something else calls `updatePower`; no listener (PWR-02) |
| rest detection | `CMMotionActivityManager` + 15 s `Task` tick, needs Motion permission | `TYPE_SIGNIFICANT_MOTION` trigger + 15 s `ELAPSED_REALTIME_WAKEUP` alarm, no permission (`RestDetector.kt`) |

Activity type: iOS sets `activityType = .fitness` once for all states (`MapModel.swift:409`), also for car
navigation (should be `.otherNavigation`/`.automotiveNavigation` for car; minor, P3).

## 2. State x consumer matrix

Cost tiers are relative, for a screen-off minute unless stated: H = dominant (continuous GNSS, lit OLED), M =
noticeable (optical HR, frequent CPU wakes, frame composition), L = small, 0 = off. "i" = watchOS, "a" = Wear OS.

| Consumer \ state | Idle map (bright, no nav) | List over map | Background, no nav | Workout no route, bright | Workout no route, AOD | Navigating, bright | Navigating, AOD | Rest while active | Auto-paused | LPM / hot | Low battery |
|---|---|---|---|---|---|---|---|---|---|---|---|
| GNSS | i: 10 m acc, 10 m filter (M-H); a: HIGH_ACC 1 s (H) | same as idle (still on) | 0 both | Precise 5 m (H) | Precise 5 m (H) | Precise 5 m (H) | Precise 5 m (H) | i: 100 m acc, 20 m (L-M?); a: fine every 15 s wrist down (M?) | no change: Precise unless rest detected | i: 10 m filter (H, fewer wakes); a: same, but only if re-planned | no special handling (PWR-06) |
| Compass | on (L-M) | 0 | 0 | on if map shown | 0 | on if map shown | 0 | as visible | as visible | 0 | as state |
| Motion / rest detector | 0 | 0 | 0 | i: activity updates + 15 s tick; a: sig-motion + 15 s wake alarm (L) | same | same | same | same | same | same | same |
| Optical HR | 0 | 0 | 0 | i: always (HKWorkoutSession, also car `.other`); a: Health Services if permitted, not car (M) | same | same | same | same | i: session paused (HR rate system-decided) | system decides | - |
| Map frames (CPU) | on change only, <=15/s while moving (M while interacting) | 0 | 0 | as idle | 0 | as idle + heading-up re-composes | 0 (black) | as state | as state | <=2/s (0.5 s), 2 s critical | - |
| Glide loop | i: 60 Hz Task loop while gliding; a: Choreographer per vsync (M while bright) | 0 | 0 | yes | 0 | yes, ~25-40 % duty walking | 0 | 0 at rest | - | yes (not reduced) | - |
| AOD view | - | - | - | i: TimelineView 60 s; a: per minute, **hidden screens still tick 1 s** (PWR-04) | see left | i: 1 s near turn/state else 10 s; a: `isDue` 1 s/10 s | see left | same | same | same | - |
| Timers | appearance check 60 s on positions | - | - | i: auto-pause ticker 2 s (wakes); a: 2 s Handler (non-wakeup) | same | same | same | same | same | same | - |
| Phone link | i: `sendMessage` <=1/s while phone navigates and reachable; a: details every 2 s heartbeat while watch UI "active" (incl. ambient) | same | 0 | - | - | same (if phone's route) | a: still 2 s (PWR-09) | - | - | - | - |
| Ongoing notif. (a) | - | - | - | update on change, distances every 5 s | same | same | same | - | - | - | - |
| Haptics / TTS | 0 | 0 | 0 | laps, pauses | same | turns (2 per turn), voice | same | - | stop/start taps | - | - |

## 3. Docs vs code

| Doc claim | Where | Verdict |
|---|---|---|
| "between frames the system's compositor moves, turns and scales the last frame" | `WEARABLES.md` Power, `WEARABLES_FEATURES.md` Smooth movement | iOS: true. `updateLayer` sets offset/rotation/scale of `MapLayer.Frame`; a new CPU frame only when the frame no longer covers the screen with half its 48 pt margin or zoom differs (`MapModel.swift:1209-1233`). Android: equivalent but not the system compositor: a `RenderNode` recorded once is replayed with a transform through `lockHardwareCanvas` each vsync (`MapRenderer.kt:509-526`), i.e. a GPU draw per glide step. Both re-compose at rest if rotated/scaled (`MapModel.swift:1044`, `MapRenderer.kt:531`). |
| "With the wrist down ... no map" | Power table, `AlwaysOnScreen` docs | True on both: `drawsMap = isMapShown && isVisible` and AOD sets `isVisible=false`; iOS opaque black `AlwaysOnScreen` overlay (`NavigationViews.swift:145-170`); Android draws `Color.BLACK` into the surface and a black Compose overlay. But Android keeps the whole screen tree composed under the overlay (PWR-04). |
| "The dimmed screen is drawn only on its timeline's dates, not on each change of the data" | `NavigationViews.swift:150` comment | Partly. `TimelineView` limits the schedule, but `AlwaysOnScreen` observes `navigator` (`@EnvironmentObject`), so every `@Published` change re-evaluates its body; the system then shows at most ~1 Hz. CPU of body evaluation is paid per position. Low cost, but the comment overstates it. Confidence medium. |
| "rests while navigating: coarse, until 50 m away" | `WEARABLES.md:224` | iOS only. Android: fine GPS every 15 s and only with the wrist down (documented in `WEARABLES_WEAROS.md` W3.5, not in the shared table). |
| "looks at the map: ten meters" | `WEARABLES.md:222` | iOS only; Android uses high accuracy (PWR-03). |
| "Battery saving takes ten meters every 20 m while moving" | `WEARABLES.md:228` | Matches iOS code; on Android it is high-accuracy GNSS at 1 s with a 20 m delivery filter. Breaks auto-pause on both (PWR-01). |
| "The watches' GPS gives no position while the user stands (a distance filter of 5 m, then 20 m)" | `workout_events.hpp:22-24` | Assumes 5 m while moving; ignores Saving's 20 m and LPM's 10 m while moving (PWR-01). |
| "the router's thread keeps the watch awake only while it works" | `WEARABLES_WEAROS.md` W3.5 | True: `PARTIAL_WAKE_LOCK` with 60 s timeout, released when the result is posted (`RouterThread.kt:23-46`). |
| "Measure the battery with the same 60-minute walk before and after a change" | `WEARABLES.md:236` | Not done yet per `WEARABLES_STATUS.md:109` ("To check on a real watch: ... the battery with the wrist down"). No tooling exists for it (PWR-07). |

## 4. Findings

Format: ID, severity, title. Evidence. Why. Fix. Confidence; V = verified in code, I = inferred.

**PWR-01 P1 - "Battery saving" GPS (and LPM/hot) makes auto-pause flap every ~17 s on a normal walk.**
Evidence: `power_policy.cpp:51` Saving moving filter 20 m; `workout_events.cpp:16` `m_silentSeconds(bicycle ? 10 : 15)`;
`workout_events.cpp:21` pauses after 15 s without a position; resume needs 2 fast fixes or 15 m from anchor
(`:64-66`), which the next fix 20 m away satisfies. iOS pauses at `.now` (`Navigator.swift:620`) and plays
`.stop`/`.start` haptics (`Navigator.swift:656,661`); Android backdates (`WorkoutEvents.kt:54`).
Why: walking at < 20 m / 15 s = 1.33 m/s (most hiking, all climbing) gives a pause+resume and two haptics every
fix; moving time and pace are under-counted. Same with LPM/hot (10 m) below 0.67 m/s on foot, and by bicycle
under 2 m/s in Saving. No test covers it (`workout_events_tests.cpp` has `AutoPauseSilentGps` only at 5 m).
Fix: pass the plan's distance filter into `AutoPause` (or `SetDistanceFilter`) and use
`silent = max(base, k * filter / stopSpeed)` (k~1: 20 m -> 40 s on foot); re-arm on plan changes; add tests
"Saving filter, 1.0 m/s walk, no pause". Also unify the pause timestamp (use last position time on both).
Confidence high (V).

**PWR-02 P1 - Wear OS never re-plans on Battery Saver or thermal changes.**
Evidence: `PowerPlan.kt:44` reads `isPowerSaveMode`/`currentThermalStatus` only inside `PowerPlan.of`, called from
`updatePower` (`MapModel.kt:689`); no `ACTION_POWER_SAVE_MODE_CHANGED` receiver or
`addThermalStatusListener` anywhere in `android/wear` (grep). iOS observes both (`MapModel.swift:412`).
Why: the "LPM or hot" row of the policy (10 m filter, compass off, 2 fps) applies on Wear OS only by chance,
after the next screen/navigation change; Battery Saver that the system turns on at 15 % during a hike has no
effect until the user touches something.
Fix: register both listeners in `AppSession`/`MapModel` (main thread) and call `updatePower()`; store
`isLowPower`/`thermal` in `PowerState` so `PowerPlan` equality catches changes. Confidence high (V).

**PWR-03 P1 - On Wear OS "browse" and "Battery saving" use full-power GNSS at 1 s.**
Evidence: `MapModel.kt:710` `isFine = isResting || plan.location != COARSE` -> Browse is fine;
`LocationSource.kt:62` fine -> `PRIORITY_HIGH_ACCURACY`; `MapModel.kt:807` `INTERVAL_MS = 1000L` for every
non-rest request; `setMinUpdateDistanceMeters` only filters delivery.
Why: the GNSS duty cycle is set by priority and interval, not by the distance filter; Saving mode on Android
mostly saves CPU wakes, not GNSS. On watchOS the same caveat holds for `distanceFilter` (Core Location keeps the
receiver on), so the platform-neutral claim "fewer positions to save the battery" is weak on both (I).
Fix (Android): Browse -> HIGH_ACCURACY with 2-3 s interval and `setMinUpdateIntervalMillis`; Saving moving ->
`PRIORITY_BALANCED_POWER_ACCURACY` is unusable off-phone, so instead HIGH_ACCURACY with 5-10 s interval plus
`setMaxUpdateDelayMillis` batching (30-60 s) when far from the next turn and the wrist is down. Measure each with
`dumpsys batterystats` GNSS time. Confidence high on the code, medium on the saving size (V+I).

**PWR-04 P1 - Wear OS ambient keeps every screen composed underneath; metric pages tick each second.**
Evidence: `WearApp.kt:39-41` composes `Screens(state)` and draws `AlwaysOnScreen` over it; `MetricTiles.kt:45-52`
`rememberSecond()` loops `delay(1000)` while composed (used by `MetricTiles.kt:62`, `WorkoutScreens.kt:100`);
position-driven state (`MapModel.publish`) also recomposes overlays.
Why: in ambient the app should draw only on `onUpdateAmbient` (once a minute) or on real content changes;
a recomposition + window frame each second with the wrist down is exactly what the AOD design was meant to avoid.
iOS gates its metric timeline to 60 s (`NavigationViews.swift:1126`).
Fix: provide `LocalAmbient`; stop `rememberSecond` (and any `LaunchedEffect` ticker) when ambient; better, do not
compose `Screens` while `state.ambient != null` if the back stack lives in `AppState` (check NavHost state), or
wrap them in a `Box` with `Modifier.drawWithContent {}` skipping draw. Verify with Perfetto (frames in ambient).
Confidence medium-high (V for the ticker, I for frames reaching the display).

**PWR-05 P2 - iOS runs an HKWorkoutSession (optical HR at workout rate) for every navigation, also by car.**
Evidence: `Navigator.swift:735` `workout.start(for: type, ...)` in `beginActivity` for any destination type;
`WorkoutSession.swift:96-99` `default: .other` for car; the session alone turns on high-frequency HR (research
cites Apple's HKWorkoutSession doc). Android skips car (`WorkoutSensors.kt` `RouteType.CAR -> null`).
Why: HR costs on the order of the AOD baseline; useless for driving. It is also the only way to stay frontmost
in AOD on watchOS, so it cannot simply be removed for walking.
Fix: car (and optional "navigation only" setting) -> no workout session; rely on the `location` background
mode (already in `Info.plist:31-34`) plus haptics/voice; accept that the app is not frontmost in AOD. Set
`activityType = .otherNavigation` there. Confidence medium (V for code, I for cost).

**PWR-06 P1 - No battery awareness and no checkpoint: a dead battery loses the recording.**
Evidence: no `batteryLevel`/`isBatteryMonitoringEnabled` (iOS) or `BatteryManager`/`ACTION_BATTERY_CHANGED`
(Android) in the apps (grep). Recording is in memory only: `WorkoutRecorder` (`WorkoutSummary.swift:311-338`),
saved only at the end (`Navigator.swift:817`); Android `WorkoutHistory.save` only on finish
(`Navigator.kt:250`). No `handleActiveWorkoutRecovery` on watchOS (grep: none). Only `savePace` runs each
minute (`Navigator.swift:934`, `Guide.kt:259`).
Why: the users who drain the battery are exactly those on the longest hikes; at power reserve the process dies
and the track, summary and Health route vanish. Data loss = P1 (borderline P0 for the product promise).
Fix: (a) append-only checkpoint of samples/latLons every 60 s (cheap: ~50 bytes/sample) and restore on launch;
(b) iOS: implement `WKApplicationDelegate.handleActiveWorkoutRecovery()` and `HKHealthStore.recoverActiveWorkoutSession`;
(c) at <= 5 % (and not charging) end and save the workout automatically, with one haptic; (d) feed battery level
into step 14 (section 7). Confidence high (V).

**PWR-07 P1 - No measurement harness, no budget; competitive targets cannot be checked.**
Evidence: signposts exist (`MWMWatchMap.mm:630,706,789` Frame/Labels/Tile; Android `Trace.beginSection`
`MapRenderer.kt:572,740`), but no counters of GNSS fixes, compass events, frames per minute, wakeups, and no
battery log. `WEARABLES_STATUS.md:109` lists battery as "to check on a real watch". MetricKit is not on watchOS
(research `power.md`, "Измерение" section).
Why: every change in section 8 is a guess without it; the owner tests on SE 40 mm, Series 46 mm and Ultra 49 mm,
whose batteries differ ~2x, so a %/h that is fine on Ultra may not last a day hike on SE.
Fix: section 6. Confidence high (V).

**PWR-08 P2 - iOS auto-pause ticker wakes the app every 2 s for the whole workout.**
Evidence: `Navigator.swift:614-623` `Task.sleep(2 s)` loop while `activity != nil`, in a background workout
session; Android uses a non-wakeup `Handler` (`WorkoutEvents.kt:56`).
Why: ~1800 wakes/h with the wrist down for a check that only matters 15 s after the last fix.
Fix: one sleep until `lastFixTime + silentSeconds`, re-armed on each position (or by `Tick` returning the next
deadline). Confidence high on the wakes, low on the size (V+I).

**PWR-09 P2 - Phone -> watch navigation details every 2 s over Bluetooth, also with the wrist down (Android).**
Evidence: `WearNavigationDeliveryState.kt:123` `HEARTBEAT_INTERVAL_MS = 2_000L` re-sends unchanged details while
the watch UI is "active"; the watch deactivates only in `onStop` (`MapActivity.kt:134`), not in ambient. iOS phone
side throttles to 1 s and only when changed and reachable (`WatchService.swift:108-115`).
Why: a BT message + watch wake every 2 s; with the wrist down the AOD shows at most a 10 s distance anyway.
Fix: heartbeat only when unchanged for >= 10 s (keep-alive), send on change; deactivate the capability (or tell
the phone "ambient") in `onEnterAmbient`, re-activate on exit; turn changes still pushed at once.
Confidence medium (V for code, I for the watch-side wake cost).

**PWR-10 P2 - Wear OS compass: rotation vector at UI rate, filtered after waking; declination recomputed per event.**
Evidence: `MapModel.kt:721` `SENSOR_DELAY_UI` on `TYPE_ROTATION_VECTOR` (gyro+accel+mag fusion);
`MapModel.kt:673` `GeomagneticField(...)` constructed on every event; filter by `plan.headingFilterDegrees` in
app code (`MapModel.kt:677`). iOS uses the OS `headingFilter` (`MapModel.swift:1472`).
Why: tens of main-thread wakes per second while the map is visible; GeomagneticField allocation each time.
Fix: cache declination per ~1 km/1 h; try `TYPE_GEOMAGNETIC_ROTATION_VECTOR` (no gyro) or `SENSOR_DELAY_NORMAL`
and compare beam smoothness; the beam already glides. Confidence medium (V).

**PWR-11 P2 - Glide runs at 60 Hz on iOS main actor, not tied to vsync, not reduced in LPM.**
Evidence: `MapModel.swift:106` `animationStep = 1/60`; `startAnimating` loop `MapModel.swift:1026-1050`; each
step publishes `layer` -> SwiftUI diff. Position glide time constant 0.3 s (to 0.3 m), so ~0.8-1 s per fix;
walking at 5 m filter = a fix each ~3.5 s -> 25-30 % duty on a bright screen, plus compass beam glides.
`smoothsMovement` ignores `saves` (`MapModel.swift:995`).
Why: moderate CPU only while bright; matters for the glance-heavy navigation screen.
Fix: 30 Hz step (watch panels are 60 Hz; motion of a dot at walking speed is invisible at 30), and no glide when
`saves` (LPM/hot) as frames are already capped there. Confidence medium (V+I).

**PWR-12 P2 - Android ongoing notification rebuilt every 5 s (and its channel re-created each build).**
Evidence: `NavigationTask.kt:46` distances every `UPDATE_MS = 5000L`; `NavigationTask.kt:91`
`createNotificationChannel` inside `build`; `OngoingActivity...apply` each time.
Why: wakes SystemUI and the watch face's ongoing chip every 5 s with the wrist down.
Fix: channel once; distances every 30 s far from a turn, every 5 s within ~200 m (as `AlwaysOnScreen.isDue`).
Confidence medium (V).

**PWR-13 P2 - Free workout recording (no route) needs no real-time fixes with the wrist down, but gets them.**
Evidence: same Precise 5 m plan for navigation and recording (`power_policy.cpp:36-58`); Android
`ExerciseConfig(... isGpsEnabled = false)` (`WorkoutSensors.kt:140`), own fused requests.
Why: a recording needs the fixes, not their delivery; batching lets the application processor sleep. Auto-pause and
"back at start" tolerate tens of seconds of latency.
Fix: Android: `setMaxUpdateDelayMillis(30-60 s)` when recording without a route and not visible (or Health Services
location with its batching). iOS has no batching API on watchOS; keep, but the 2 s ticker fix (PWR-08) applies.
Confidence medium (I).

**PWR-14 P3 - `PowerState.m_isAlwaysOn` is dead input; the AOD rules live in the UI.**
Evidence: `power_policy.hpp:37`; `GetPowerPlan` never reads it. AOD cadence (1 s/10 s/60 s) is in
`NavigationViews.swift:176-182` and `AlwaysOnScreen.kt:214-225`, duplicated.
Fix: either remove the field or move the AOD refresh interval into `PowerPlan` (`m_glanceIntervalSeconds`) so both
apps share one tested rule. Confidence high (V).

**PWR-15 P2 - Rest behaviour differs between watches.**
Evidence: iOS rests with the screen bright too, coarse 100 m/20 m (`MapModel.swift:1368-1376`); Android only with
the wrist down, fine GNSS every 15 s (`MapModel.kt:699,712`) plus a 15 s wakeup alarm during the whole navigation
(`RestDetector.kt:91,98`). Significant-motion re-arm latency is device-specific; `STILL_AFTER_S = 30` assumes it
fires every few seconds while walking (comment `RestDetector.kt:101`), unverified on hardware.
Why: parity and unknown cost; on iOS whether `HundredMeters` actually powers the GNSS down on a watch away from the
phone is undocumented (research open question).
Fix: pick one rule (Android's "not while looking" is better UX), document it in the shared table, measure both
rest modes with the harness. Confidence medium (V+I).

**PWR-16 P2 - Light map style by day on OLED.**
Evidence: `appearance` default `.auto` -> dark only at night (`MapModel.swift:817`); default background
`0xFFEEEEEE` (`MapRenderer.kt:765`).
Why: on OLED a near-white full-screen map is the costliest pixel content while bright; readability in sun argues
for light, so it is a trade-off, not a bug.
Fix: in Saving mode / LPM / low battery, switch to the dark style; measure display power with the harness
(bright-minute drain light vs dark). Confidence medium (I).

**PWR-17 P3 - Per-frame bitmap allocation on iOS.**
Evidence: `MWMWatchMap.mm:634` `CreateFlippedContext` every `newFrame`, (screen + 2x48 pt) x scale RGBA (~1.5-1.7 MB
on 49 mm), then `CGBitmapContextCreateImage`.
Fix: keep two reusable contexts (double buffer) sized to the frame. Low battery impact; helps memory churn.
Confidence medium (V).

**PWR-18 P3 - Map downloads over LTE allowed by default on the watch.**
Evidence: `MapDownloader.swift:28` `allowsCellular ... ?? true`; Android requests Wi-Fi explicitly
(`MapDownloadWorker.kt:180-182`) and uses `UNMETERED` unless mobile data is allowed; neither requires
"battery not low" / charging for large updates.
Fix: default cellular off for > 50 MB, and `setRequiresBatteryNotLow(true)` / defer updates (not first
downloads) to charging. Confidence medium (V).

**PWR-19 P3 - `locations.last` only.** `MapModel.swift:1558` drops earlier fixes of a batch; harmless today
(watchOS delivers singly) but loses track points if the system batches in background. Use all, in order.
Confidence low (V for code, I for batching).

## 5. What is good and must not be "fixed"

- The policy split: core decides (`GetPowerPlan`, tested in `power_policy_tests.cpp`, 6 tests), platforms apply.
  Keep it; extend it (battery inputs, AOD cadence) rather than adding platform-only rules.
- GPS lifecycle: off when not active and not visible; background location only while active (iOS
  `allowsBackgroundLocationUpdates = plan.backgroundLocation`); compass only on a visible map; heading dropped when
  stopped so a stale beam is not shown.
- Frames: no frame without change (`MWMWatchMap.mm:621-628` early return), labels moved for 150 ms then placed
  once (`kLabelsIntervalSeconds = 0.15` both platforms), tiles rendered in 100 ms batches nearest-first, 48 pt
  over-draw margin so panning/following is a transform, <= 15 composes/s while moving.
- AOD: no map, black background, 1 s cadence only near a turn or a state change, 10 s otherwise, 60 s recording;
  Android's burn-in shift each minute.
- Rest detection needs both motion and positions (no false rests from coarse fixes alone); Maximum mode opts out.
- Router wakelock with timeout and refcount (Android), reroute backoff 10/30/60/120 s (`Guide.kt:325`).
- Memory: tile cache trimmed on memory pressure and in background (`MapModel.swift:371,1421`; Android
  `onTrimMemory`).
- iOS LPM/thermal observers; Android thermal mapping to the four core levels.

## 6. Measurement: method and harness (missing)

Per-component energy is not exposed on either watch; measure battery delta over a fixed scenario and correlate
with counters.

1. **Power log (both apps, debug/hidden setting)**: every 60 s append one CSV line: time, battery % (iOS
   `WKInterfaceDevice.current().batteryLevel` with `isBatteryMonitoringEnabled = true`, `batteryState`; Android
   `BATTERY_PROPERTY_CAPACITY` and `BATTERY_PROPERTY_CHARGE_COUNTER` (uAh, finer than 1 %), plus
   `BATTERY_PROPERTY_CURRENT_NOW` where supported), the `PowerPlan` and `PowerState`, seconds bright / AOD /
   background in the minute, counts of fixes, heading events, frames composed, tiles rendered, glide steps, phone
   messages, haptics, TTS seconds, timer wakes. Export via the phone link. Cost: a few hundred bytes/minute.
2. **watchOS tools**: Instruments on a paired device (Time Profiler, os_signpost Points of Interest already
   emitted, Energy Log if available for watchOS - verify), Xcode's debug gauges for CPU/wakes. MetricKit is not on
   watchOS.
3. **Wear OS tools**: `adb shell dumpsys batterystats --reset` before, `dumpsys batterystats --charged <pkg>` after
   (GNSS on-time, sensor time, wakelocks, alarms, wakeups per uid); Battery Historian on a bugreport; Perfetto with
   `android.power` battery counters (and `power.rails` if the device exposes ODPM - check on the Pixel Watch);
   `dumpsys location` (active requests: priority, interval), `dumpsys sensorservice` (active sensors, rates),
   `dumpsys alarm` (wakeup alarms), `dumpsys power` (wakelocks).
4. **Protocol**: same outdoor 60 min loop, 3 runs per arm, start 80-90 %, LPM off, fixed brightness, phone left
   behind (SE/Series use the phone's GPS when near on older models; Series 8+/SE 2+/Ultra use their own), LTE off,
   temperature noted. Scripted glances: raise wrist 10 s every 2 min (~8 % bright). Arms: (A) system Workout app
   baseline; (B) our navigation Auto; (C) Saving; (D) workout without route; (E) navigation with the screen kept
   on the map (worst case); (F) idle 60 min with the app frontmost not navigating. On all three iPhone-owner
   watches (SE 40, Series 46, Ultra 49) and two Wear OS devices.
5. **Pass bar** (from research anchors): B <= Workout app + 2 %/h on Ultra; A/B ratio tracked per release.

## 7. Battery budget model and step 14 "battery in sight"

### 7.1 Budget model (structure; priors to be replaced by section 6)

`r_total [%/h] = r_base(state) + r_gnss(mode) * gnss_on_share + r_hr * session + r_compass * compass_share +
r_bright * bright_share * k_style + r_cpu(frames, glide, wakes) + r_radio(phone msgs, downloads)`

| Term | Driver in code | Prior, Ultra-class (low confidence, hypothesis) | Scales for SE 40 mm |
|---|---|---|---|
| r_base AOD/idle | system | 1-2 %/h | x ~2 (battery ~ half the capacity) |
| r_gnss Precise | `Best`/HIGH_ACC continuous | 3-5 %/h | x ~2 |
| r_hr workout | HKWorkoutSession / Health Services | 0.5-1.5 %/h | x ~2 |
| r_bright light map | screen on, bright | 15-30 %/h while on | x ~1.5-2 |
| r_cpu frames/glide | `newFrame`, glide loop | small, scales with bright_share | - |
| r_radio | phone link, LTE | 0.2-1 %/h; LTE downloads much more | - |

Anchor check: Workout app (GNSS + HR + AOD) 5-6 %/h on Ultra 3; WorkOutDoors with map on screen 10-11 %/h
(research). Our Auto navigation with ~8 % bright share should land near 7-8 %/h on Ultra, roughly double on
SE 40 mm: a 6-7 h day hike is then marginal on SE. This is why step 14 matters most on the small watches.

### 7.2 Estimator (proposed core module `libs/wearable/battery_forecast.{hpp,cpp}`, pure, tested)

Inputs per minute: battery level `L` (%), charging flag, time; the `PowerPlan`/state shares of the last minute;
remaining moving time `T_move` from the personal pace (`Navigator` `timeSeconds` / Android `guide.state.secondsLeft`,
already used by "finish after sunset"); the stop ratio so far `f_stop = paused / moving`.

1. Wall time left: `T = T_move * (1 + f_stop)` (stops cost battery too; GNSS coarse on rests is cheaper but HR/AOD
   continue).
2. Drain rate with 1 % quantisation, Gamma-Poisson: each 1 % drop is an event. Prior `r0(mode, device)` from the
   measured table worth `beta0 = 0.25 h`: `alpha0 = r0 * beta0`. After `t` hours with `n` drops since the last
   charge/mode change: `r_hat = (alpha0 + n) / (beta0 + t)`, `sigma = sqrt(alpha0 + n) / (beta0 + t)`.
   Android: use `CHARGE_COUNTER` when monotonic to get sub-percent events (same formula with finer units).
3. Mode changes (Auto -> Saving, bright share changes): keep the posterior as a multiplier on the prior table,
   `m = r_hat / r0(old)`, and predict `r_new = m * r0(new)`; this also gives "what Saving would give".
4. Forecast at the finish: `L_end = L - r_hat * T`; pessimistic `L_end90 = L - (r_hat + 1.28 sigma) * T`.
5. States: OK if `L_end90 >= reserve + 5`; tight if `L_end >= reserve`; short otherwise. `reserve = 10 %` (our
   choice: watchOS offers Low Power Mode around there; Wear OS Battery Saver ~15 %).
6. Action when short: offer Saving GPS with `L_end(Saving)` shown, then dark style / fewer AOD updates; at 5 %
   auto-save the workout (PWR-06). Never change the mode silently in Maximum.
7. Reset on charging; ignore the first 10 min after a mode change for "short" alerts (hysteresis); one alert per
   state worsening.

Display (fits the existing UI): charge and "~22 % at finish" on the navigation details / metrics page, colour by
state; AOD only when short. Tests (as the plan asks): steady drain, step change of mode, charging mid-way, long
`T`, 1 % quantisation with few events (prior dominates), `T` unknown (no route: show hours left at current drain,
`L / r_hat`).

## 8. Low-battery and saving modes (beyond today)

| Idea | How | Risk | Where |
|---|---|---|---|
| Battery-aware Auto | add `m_batteryPercent`, `m_forecastShort` to `PowerState`; Auto escalates to Saving behaviour when short | mode flapping: hysteresis | core + both apps |
| Route-constrained dead reckoning with GNSS duty cycling | on a long segment far from the next turn (e.g. > 400 m and > 4 min), wrist down: stop precise fixes for 60-120 s, advance along the route by pedometer distance (`CMPedometer` / Android step counter x stride from the workout), wake GNSS before the turn (distance - margin) and periodically to check off-route | delayed off-route on trails with forks; TTFF on wake (hot start seconds); auto-pause needs pedometer cadence | core `route_follower` + platforms; Saving mode first |
| Wake-on-turn instead of continuous fixes | same as above, the turn is the wake trigger | as above | - |
| Batching when no route | PWR-13 | latency of back-at-start | Android |
| Map dark/sparse in saving | PWR-16; also no hillshade, fewer labels in Saving | readability | both |
| Glide off / 30 Hz in saving | PWR-11 | smoothness | both |
| HR off for car / "navigation only" | PWR-5 | no AOD frontmost on watchOS | iOS |
| `CLLocationUpdate.liveUpdates(.otherNavigation)` with `isStationary` (watchOS 10+) | replaces CMMotionActivity rest + manual coarse switch | behaviour on watchOS not documented | iOS research |
| Smart recording | already thinned (5 s / 25 m, 2000 cap); cost is fixes, not storage | - | none |

## 9. Prioritised power plan

Quick wins (hours to a day each, no new UI):
1. PWR-01 auto-pause silence vs distance filter + tests (core, both apps).
2. PWR-02 Android Battery Saver / thermal listeners.
3. PWR-04 Android ambient: stop 1 s tickers / do not draw hidden screens.
4. PWR-08 iOS 2 s ticker -> single deadline.
5. PWR-12 notification channel once, 30 s distances far from turns; PWR-09 phone heartbeat on change, inactive in ambient.
6. PWR-10 declination cache; PWR-14 remove or use `m_isAlwaysOn`; fix the shared doc table (Android rest/browse).

Medium (days):
7. PWR-07 power log + protocol run on 3 Apple + 2 Wear OS watches; fill the 7.1 table with measured priors.
8. PWR-06 checkpoint + workout recovery + auto-save at 5 %.
9. Step 14 estimator in core + UI + tests (section 7).
10. PWR-03 Android location request tuning per mode (interval, batching), measured.
11. PWR-05 no workout session for car; PWR-11/16 saving-mode visuals (30 Hz glide off, dark style).

Research (weeks, measure first):
12. Route-constrained dead reckoning with GNSS duty cycling (section 8), Saving mode only at first.
13. Does `HundredMeters` (iOS) / 15 s fine (Android) at rest actually save GNSS energy? Pick one rest rule (PWR-15).
14. `CLLocationUpdate.liveUpdates` + `isStationary` on watchOS; Health Services location batching on Wear OS.

## 10. Open questions (with the files to settle them)

1. Does SwiftUI re-render `AlwaysOnScreen` and `MapScreen` bodies on each `Navigator` publish in AOD, and how
   often per minute? Read `iphone/Watch/WatchApp/NavigationViews.swift:145-260`, `MapScreen.swift:100-330`; then
   count with the power log (body evaluation counter) - code alone cannot settle the display cost.
2. Does the watch follow the phone's route with its own Precise GNSS as well (double work while the phone
   navigates)? Read `android/wear/src/main/java/app/organicmaps/wear/PhoneRoute.kt` and where it calls
   `model.setNavigating`/`setTracking`; iOS `iphone/Watch/WatchApp/PhoneLink.swift` and `Navigator.swift` phone-route
   paths.
3. Is the Android back stack kept if `Screens(state)` is not composed during ambient (to choose the PWR-04 fix)?
   Read `android/wear/src/main/java/app/organicmaps/wear/ui/WearApp.kt:60-120` and `AppState.kt` (NavController
   ownership).
4. Does `AutoPause` already receive the GPS speed on both platforms (affects how PWR-01 resumes)? Read
   `Navigator.swift:630-636` (`autoPause?.update(with:)` and the `WatchAutoPause` bridge in `iphone/Watch/WatchCoreApi/`)
   and `android/wear/src/main/java/app/organicmaps/wear/route/WorkoutEvents.kt:80-110`.
5. Significant-motion re-arm cadence on real Wear OS hardware (Pixel Watch, Galaxy Watch): if it fires less than
   every 30 s while walking, `RestDetector` relies on positions alone. Device test with `dumpsys sensorservice`.
6. Whether the iOS `location` background mode without a workout session keeps guidance alive with the wrist down
   on current watchOS (needed for PWR-05). Device test; `Info.plist:31-34`.

## Summary (5 lines)

1. PWR-01 (P1, both): Saving GPS (20 m) and LPM (10 m) filters versus the 15 s auto-pause silence make normal walks pause and resume about every 17 s, with haptics, and under-count moving time.
2. PWR-06 (P1, both): the battery is never read and the recording lives only in memory, so a long hike that drains the watch loses the track. Step 14 is not started (estimator proposed in section 7).
3. PWR-02/03 (P1, Wear OS): Battery Saver and thermal changes are not observed. Browse and Saving still run HIGH_ACCURACY GNSS at 1 s, so the "saving" mode saves little.
4. PWR-04 (P1, Wear OS): in ambient every screen stays composed under the overlay, and the metric tickers redraw each second.
5. PWR-07 (P1): there is no power log, budget or device protocol, and %/h is unmeasured on all five watches. Build the harness before tuning; the shared policy, AOD-without-map and frame-on-change are good and should stay.
