# 03. The Apple Watch app and the iPhone side of the link

Reviewer scope: `iphone/Watch/WatchApp/` (Swift, ~11k lines), `iphone/Watch/WatchCoreApi/` (ObjC++ bridge),
`iphone/Watch/Shared/WatchProtocol.swift`, `iphone/Maps/Core/Watch/` (phone end), the phone's hooks
(`MapsAppDelegate.mm:163`, `MWMRoutingManager.mm:203`, `BookmarksListPresenter.swift:255`), `Watch.xcodeproj`,
Info.plist and entitlements. State: branch `wearables` at 8f941b8e, 2026-12-19. Read-only review; nothing was built
or run. "Verified" = read in the code at the cited lines. "Inferred" = follows from the code plus platform
behaviour that I could not run.

## 0. Size and shape (for orientation)

| File | Lines | What it owns |
|---|---|---|
| `WatchApp/NavigationViews.swift` | 2025 | Turn panel, Always On screen, route overview, elevation chart, metric pages, controls, previews |
| `WatchApp/MapModel.swift` | 1579 | Camera, gliding, render queue, location/heading/motion, power plan, map files install |
| `WatchApp/Navigator.swift` | 1380 | Planning (start/stops/finish/swap/reverse/loop), building, guidance, reroute policy, workout activity (auto-pause, laps, back-at-start), ahead, daylight, pace persistence, summary creation |
| `WatchApp/OrganicMapsWatchApp.swift` | 790 | `@main`, `WatchAppDelegate`, `AppModel` (singleton glue: selection, pins, trails, missing maps, updates, phone route) |
| `WatchCoreApi/MWMWatchRouter.mm` | 1313 | Router/guidance bridge, pace mutex, workout helpers |
| `WatchApp/WorkoutSession.swift` | 354 | HealthKit session, builder, route builder, access note |
| `WatchApp/PhoneLink.swift` / `Maps/Core/Watch/WatchService.swift` | 190 / 268 | WatchConnectivity on watch / phone |

`Navigator` has 38 `@Published`, `MapModel` 29, `AppModel` 18; 44 direct `UserDefaults.standard` call sites.
There is no Swift test target for the watch (README: "Planned: `WatchTests/`", `iphone/Watch/README.md:142`), no
test of `WatchService` in `iphone/Maps/Tests`, and no `.github/workflows` job builds `OMapsWatch`.

## 1. Findings summary

| ID | Sev | Area | One line | Conf. | Verified? |
|---|---|---|---|---|---|
| IOS-01 | P0 | Lifecycle | No workout crash recovery: a crash/jetsam mid-navigation loses the workout, its route, the summary and a recording | high | code (absence) |
| IOS-02 | P1 | HealthKit | Session state changes and failures ignored; a session ended by the system or another app is never noticed | high | code |
| IOS-03 | P1 | HealthKit | Car/transit navigation and "drive" recordings saved to Health as `.other` workouts; every walk saved as `.hiking` | high | code |
| IOS-04 | P1 | Guidance | A failed approach rebuild silently deletes the approach in the core while the watch keeps drawing it | high (mechanism) | code + core |
| IOS-05 | P1 | Concurrency | Guidance updates share one serial queue with loop search, trails, lines, elevation; long jobs stall turn taps | high (structure) | code |
| IOS-06 | P1 | Downloads | Downloads finishing while the app is not running are likely deleted on relaunch | medium | code + inferred |
| IOS-07 | P1 | Phone link | Phone→watch map transfer has no failure, progress, space or version handling; `pendingMaps` can stick forever | high | code |
| IOS-08 | P1 | Product | Recordings and My Places never leave the watch (no watch→phone message) | high | code |
| IOS-09 | P1 | Parity/UX | Full turn panel shown all the time; Wear OS shows it only shortly before the turn | high | code + docs |
| IOS-10 | P1 | Quality | Zero Swift tests, no CI build of the watch target, phone link untested | high | repo |
| IOS-11 | P2 | Architecture | `Navigator` is a god object; ObservableObject invalidation on every guidance tick | high | code |
| IOS-12 | P2 | Architecture | Guidance/metric policy written in Swift and duplicated in Kotlin (rebuild pauses, ascent, auto zoom, thresholds) | high | code |
| IOS-13 | P2 | HealthKit | Short workout deleted in the summary stays in Health (saved before the user decides) | high | code |
| IOS-14 | P2 | Metrics | Laps use GPS distance, samples/splits/UI use HealthKit distance | high | code |
| IOS-15 | P2 | Protocol | Strict `version == 1` equality, no negotiation or UI; iOS and Wear OS link protocols diverge | high | code |
| IOS-16 | P2 | Data | Phone lists matched by name on the watch: two phone lists with one name overwrite each other | high | code |
| IOS-17 | P2 | Location | Only `locations.last` is used: batched deliveries lose points of the Health route and distance | medium | code + inferred |
| IOS-18 | P2 | Perf/battery | `MapModel.zoom` published and saved to UserDefaults at 60 Hz in zoom animations; Always On redraws on every publish | medium | code |
| IOS-19 | P2 | Battery | Marquee animates forever (street name over the map while navigating, list rows) | medium | code |
| IOS-20 | P2 | Guidance | Removing a stop while navigating drops the route first; a failed build ends guidance silently, workout runs on | medium | code |
| IOS-21 | P2 | Build | Watch version 1.0/1 hard-coded, personal `DEVELOPMENT_TEAM` in the project | high | project |
| IOS-22 | P3 | Docs | README and comments still describe Voice/Repeat buttons and planned tests | high | code |
| IOS-23 | P3 | Bridge | `MWMWatchRouter initWithMap` uses `_builder` outside the `if (self)` block | high | code |
| IOS-24 | P3 | Misc | Voice text logged `.public`; three locale sources; phone computes details with no watch; `listMaps` reply can pass 64 KB | high | code |
| IOS-25 | P3 | HealthKit | Route inserted one location per call; consider batching / the builder's series builder | medium | code |
| IOS-26 | P3 | Metrics | "Reached" summary distance falls back to `max(GPS, route length)`, inventing distance | high | code |

## 2. Findings in detail

### IOS-01 (P0) No recovery of an in-progress workout after a crash or jetsam
- Evidence: `iphone/Watch/WatchApp/OrganicMapsWatchApp.swift:30-40`: `WatchAppDelegate` implements only
  `handle(_ backgroundTasks:)`; no `handleActiveWorkoutRecovery()`, no `HKHealthStore.recoverActiveWorkoutSession`
  anywhere (grep over `iphone/Watch`). Navigator state (route, stops, destination, recorder samples, laps, paused
  time) lives only in memory (`Navigator.swift:162-185`); `WorkoutSummary.save()` runs only at the end
  (`Navigator.swift:791-829`).
- Why: the app runs a C++ renderer plus routing on a watch with a hard memory limit (the code itself says
  "watchOS ends apps over their memory limit without a warning", `MapModel.swift:419`). Any crash or kill during a
  3-hour hike loses everything: no summary, no recorded track, no Health workout (builder never finished), and the
  orphaned HK session may keep the green workout indicator. Inferred: a new `HKWorkoutSession.startActivity` while an
  orphaned one exists can fail, so after a relaunch the next navigation may get no background runtime.
- Fix: (1) implement `WKApplicationDelegate.handleActiveWorkoutRecovery()` → `store.recoverActiveWorkoutSession`,
  reattach delegate/builder (`session.associatedWorkoutBuilder()`), route builder; (2) persist a small "activity
  journal" (activity type, start, destination/stops or track id, recorder samples every N minutes, pausedSeconds,
  laps) in Application Support and restore `Navigator` from it on recovery; (3) on recovery, rebuild the route from
  the journal and resume guidance, or at least finish and save the workout and the recording.
- Confidence: high that recovery is absent; medium on the exact system behaviour of the orphaned session.

### IOS-02 (P1) HealthKit session state and errors are ignored
- Evidence: `WorkoutSession.swift:298-304`: `didChangeTo` is empty; `didFailWithError` only logs.
  `WorkoutSession.swift:94`: `guard session == nil` makes `start()` a no-op while the stale session object lives.
- Why: when another app starts a workout (the plan's step 16 "alongside another workout app" is still open), or the
  system ends the session, the app keeps thinking it runs: no `finishWorkout`, no route saved, background runtime
  and wrist taps gone silently while navigation is "on"; later navigations cannot start a new session until relaunch.
- Fix: handle `.ended`/`.stopped` and failures: finish/save the builder, set `session = nil`, publish a
  `sessionEnded` reason; `Navigator` shows a banner ("Workout ended by another app") and keeps guidance in the
  foreground only. End collection in the `.ended` callback (Apple's pattern) rather than right after `end()`
  (`WorkoutSession.swift:219-232`).
- Confidence: high.

### IOS-03 (P1) Wrong activity types written to Health
- Evidence: `WorkoutSession.swift:96-100`: `.pedestrian → .hiking`, `.bicycle → .cycling`, `default → .other`.
  Car navigation starts a session (`Navigator.swift:689-718` → `beginActivity` `:720-737`), and the
  Action button offers a "drive" recording (`WatchIntents.swift:8,21`).
- Why: a 40-minute drive becomes an "Other" workout with active energy and exercise minutes in the user's Activity
  rings, synced to the iPhone; a city walk is saved as a hike. Users who care about Health data will notice.
- Fix: map `Navigator.workoutKind(outdoors:)` (`Navigator.swift:961-967`, already distinguishes walk/hike/ride/drive)
  to `.walking`/`.hiking`/`.cycling`; for `.car` (and transit legs) keep the session only for background runtime and
  call `builder.discardWorkout()` (or never begin collection). Put the kind→activity table next to the core's
  `WatchWorkoutKind` so Wear OS uses the same mapping (Health Connect exercise types).
- Confidence: high.

### IOS-04 (P1) A failed approach rebuild deletes the approach in the core
- Evidence: `MWMWatchRouter.mm:670-679`: `buildApproachFrom` always calls `_guidance->SetApproach(std::move(approach))`;
  `libs/wearable/route_builder.cpp:266` resets `approach` first, and `libs/wearable/guidance.cpp:26-32` resets
  `m_approach` for a null route. `Navigator.swift:1315-1335`: on failure only `rebuildFailures += 1`; `self.approach`
  (the drawn green line) is left as it was.
- Why: after one failed approach rebuild (no road from where the user stands), the core forgets the approach: the next
  state has `onApproach == false`, so the user, still far from the start, is "off route". For a point route this
  triggers `rebuild(to:from:)` (`Navigator.swift:1199-1204`) from the user straight to the destination, silently
  dropping the chosen start A; for a track/trail the rejoin arrow points into the middle of the track. The workout
  waiting for the route start (`waitsForRoute`) never begins collecting because `.routeStart` never comes. The map
  keeps the stale approach line. The backoff of IOS-12 is bypassed because `state.onApproach` is false.
- Fix: in the bridge, only call `SetApproach` when `code == NoError` (or keep the old approach on failure); better,
  move "rebuild approach on off-approach" into the core guidance so both watches share it (Wear OS has the same
  pattern, `android/wear/.../route/Guide.kt:219-221`).
- Confidence: high on the mechanism; medium on how often it happens in the field.

### IOS-05 (P1) One serial queue for guidance and for long jobs
- Evidence: `Navigator.swift:162` one `queue`; guidance `update` (`:1054-1083`), reroutes (`:1315`, `:1340`),
  and also `trails(near:)` (`:506`), `loops(...)` (`:515-527`), `lines(of:)`, `elevation(of:)`, `composition(of:)`.
  The Loop and Trails screens are reachable while navigating (`ListScreens.swift:51`, `:865`); a long tap on the map
  runs `navigator.trails(near:)` (`OrganicMapsWatchApp.swift:541`). `isUpdating` drops positions while the queue is
  busy (`Navigator.swift:1072`). `cancelLoops()` calls `router.cancel()` (`:529-531`) which is
  `_builder->Cancel()` (`MWMWatchRouter.mm:735-738`) shared with reroutes.
- Why: a round-trip search (several route builds) or a trails query during navigation blocks every guidance update:
  no turn taps, no off-route detection, no voice for its whole duration. Cancelling the loop search can cancel an
  in-flight reroute.
- Fix: two queues and two `RouteBuilder` instances: one "guidance" queue (update, reroute, approach) and one
  "planning" queue (loops, trails, lines, elevation, composition), each with its own cancel flag; or disable the
  Loop/Trail screens and long-tap trail search while `phase == .navigating`.
- Confidence: high on structure; medium on durations (loop generation time not measured here).

### IOS-06 (P1) Background downloads completed while the app was not running are probably thrown away
- Evidence: `MapDownloader.swift:57-68` rebuilds `states` asynchronously from `getAllTasks`; `serverIndex` and
  `servers` start empty. `MapDownloader.swift:199-203`: `guard states[id] != nil else { remove file; return }`.
- Why: a background `URLSession` relaunch delivers `didFinishDownloadingTo` for finished tasks; finished tasks are not
  in `getAllTasks`, and even running ones race with the async callback. The checked file (possibly hundreds of MB over
  LTE) is deleted and the map silently not installed. Retries after relaunch use `servers == nil`
  (`MapDownloader.swift:238`) and fail at once.
- Fix: persist the download intents (`id → serverIndex`) in UserDefaults; in `didDownload` accept any `id` whose
  file arrives (look the node up in the catalog) unless the user explicitly cancelled (keep a persisted
  cancelled-set instead of relying on `states`); load servers lazily in `retry`.
- Confidence: medium (depends on URLSession relaunch ordering; the docs list background downloads as
  "checked only in the simulator", `docs/WEARABLES_STATUS.md:51-53`).

### IOS-07 (P1) Map transfer from the phone has no failure path
- Evidence: phone `WatchService.swift:145-150` replies `[:]` to `sendMaps` even when `transfer` bails on `!canSend`
  (`:193-194`) or skips a duplicate; `:259-266` only logs a failed `WCSessionFileTransfer`. Watch
  `OrganicMapsWatchApp.swift:482-486` adds ids to `pendingMaps`, removed only when a file arrives (`:248-252`).
  `PhoneLink.swift:144-163` moves the file to `tmp/Incoming` and installs it without size/hash/version check.
  No free-space check anywhere (`grep volumeAvailableCapacity` finds nothing in `iphone/Watch`).
- Why: a failed or never-started transfer leaves "pending" rows until relaunch; no progress for a 300 MB file over
  Bluetooth; a full watch fails mid-move; phone maps may be a different data version than the watch's
  World/WorldCoasts and terrain from the servers (cross-border routing across versions is untested).
- Fix: phone replies with the accepted ids and their sizes; phone sends a `maps.transferFailed` user-info on
  `didFinish` error; watch shows progress via a phone-side `fileTransfer.progress` relay or at least a timeout;
  check free space against `sizeBytes` before asking; verify size (and the catalog hash when the version matches the
  watch catalog) before `installMap`.
- Confidence: high.

### IOS-08 (P1) Nothing the watch records reaches the phone
- Evidence: `WatchProtocol.swift:18-36`: all kinds are phone→watch or watch requests for phone data. Recordings are
  saved only to watch My Places (`WatchLibrary.swift:197-201`); summaries in `Application Support/navigations`
  (`WorkoutSummary.swift:107-110`), thinned to 600 points (`:105`, `:126-128`).
- Why: a user cannot get a recorded hike into Organic Maps on the phone, export GPX, or keep it beyond the last 30
  summaries; the Health route is the only copy outside the watch. This is the main gap for the planned standalone
  outdoor app.
- Fix: add `track.push` (watch→phone `transferFile` of a GPX/KML or the plist `WatchBookmarks`) and a phone handler
  that imports into a "From Apple Watch" category; same contract on Wear OS (`android/libs/wear-protocol` has KML
  items already, `WearBookmarks.kt:16`).
- Confidence: high.

### IOS-09 (P1, parity) The turn panel is shown all the time
- Evidence: `MapScreen.swift:247-250`: `TurnPanel` whenever `distanceToTurn != nil`. Wear OS shows the full turn only
  60 m on foot / 150 m by bike / 400 m by car before it and a small `TurnSign` farther
  (`docs/WEARABLES_WEAROS.md:319-321`).
- Why: the watch map stays covered by a banner for kilometres of straight path; the two apps diverge on the core
  navigation screen the owner wants identical. (Voice/Repeat under navigation are already gone on iOS:
  `NavigationViews.swift:1647`.)
- Fix: move the "near" thresholds into the core (`wearable::` guidance or a `turn_notice` helper returning
  `{full, compact, hidden}`) and use it on both platforms; on iOS show a compact sign between the top buttons when not
  near. The Always On screen already uses its own 200 m "near" (`NavigationViews.swift:184-193`): unify.
- Confidence: high.

### IOS-10 (P1) No automated safety net for the Swift side
- Evidence: no `WatchTests` target in `Watch.xcodeproj` (`grep PBXNativeTarget` → only `OMapsWatch`); no watch test in
  `iphone/Maps/Tests`; no `.github/workflows` mention of `OMapsWatch`/`watchos`. C++ tests run on the watch
  simulator only by hand (`iphone/Watch/scripts/run_core_tests.sh`).
- Why: `Navigator`'s planning state machine (start/stop/finish/swap/reverse/append/loop), the reroute backoff, the
  summary fallbacks, `WatchLibrary.add` id rules, `WorkoutRecorder` thinning and `WatchProtocol` round-trips have no
  tests; regressions are caught only by simulator walks.
- Fix: add a `WatchTests` unit-test target (Swift Testing) with `Navigator` driven by a fake router protocol;
  protocol round-trip tests compiled into both the iOS tests and watch tests; a CI job that at least builds
  `OMapsWatch` for the watch simulator.
- Confidence: high.

### IOS-11 (P2) `Navigator` is a god object
- Evidence: `Navigator.swift` mixes planning (`:200-470`), build orchestration (`:470-500`), workout activity and
  events (`:580-760`), summary (`:791-829`), ahead (`:831-875`), daylight (`:877-930`), pace persistence (`:934-941`),
  live metrics (`:960-1000`), guidance and reroute (`:1054-1380`). 38 `@Published`: every guidance tick republishes
  several and invalidates every view observing `Navigator` (map screen, Always On, metric pages).
- Fix: split into `RoutePlanner` (points, type, overview state), `GuidanceController` (queue, router, reroute,
  notices, haptics, voice), `ActivityController` (HK session, recorder, auto-pause, laps, back-at-start, summary),
  keeping `Navigator` as a thin facade for views; migrate to `@Observable` (watchOS 10 is the floor,
  `xcode/common.xcconfig:14`) so views re-render only on fields they read.
- Confidence: high.

### IOS-12 (P2) Policy and formulas in Swift, duplicated in Kotlin
| Rule | Swift | Kotlin twin |
|---|---|---|
| Reroute pauses 10/30/60/120 s, 50 m retry | `Navigator.swift:53-54, 1199-1204` | `route/Guide.kt:219-221, 318, 325` |
| Approach rebuild trigger | `Navigator.swift:1194-1197` | `Guide.kt` |
| Remaining ascent, 5 m threshold | `Navigator.swift:1210-1230` | `route/Route.kt:72` (comment points to Swift) |
| Route altitude interpolation | `Navigator.swift:999-1010` | – |
| Loop = finish within 30 m of start | `Navigator.swift:309-314` | `route/Navigator.kt:678` |
| Auto zoom 17 − log2(v/2.5) | `MapModel.swift:91-93, 1388-1399` | `map/MapModel.kt:654-655, 773` |
| Tap "on object" share 0.35 | `OrganicMapsWatchApp.swift:575` | `ui/AppState.kt:173, 448` |
| Ahead notice 100 m / −20 m | `Navigator.swift:852-875` | (check `route/`) |
| Back-to-start nearest of last 50 points | `Navigator.swift:762-768` | (check) |
| Recorder 5 s / 25 m / 2000, summary 600 points | `WorkoutSummary.swift:318-320, 105` | (check) |
| Auto-pause 2 s ticker, pace save every 60 s | `Navigator.swift:614-623, 934-941` | (check) |
- Why: every guidance fix must be done twice and drifts (the status doc already lists the rebuild policy as "found,
  not done", `docs/WEARABLES_STATUS.md:61-64`).
- Fix: a `wearable::NavigationController` (or extend `Guidance`) that owns reroute/approach policy, ahead/daylight
  notices and remaining ascent, returning actions ("rebuild route", "rebuild approach", "notify ahead i") to the
  platform; `wearable::WorkoutRecorder` for sampling/thinning. Platforms keep I/O, haptics, UI.
- Confidence: high.

### IOS-13 (P2) Health keeps workouts the summary offers to delete
- Evidence: `Navigator.stop()` → `endActivity()` → `workout.stop()` finishes and saves the HK workout immediately
  (`WorkoutSession.swift:206-233`); `WorkoutSummary.swift:365-372` then offers "short workout, delete", which deletes
  only the local JSON.
- Fix: defer `finishWorkout` until the summary is dismissed, or `discardWorkout()` when the user deletes a short one
  (and do not start collection for sub-threshold workouts, as Apple's Workout app discards them).
- Confidence: high.

### IOS-14 (P2) Two distances in one workout
- Evidence: laps use `traveledMeters` (GPS, `Navigator.swift:636`, `:672-676`), samples/splits/AOD/summary use
  `traveledDistance = workout.metrics.distanceMeters ?? traveledMeters` (`:685-687`, `:993`, `:804`).
- Why: with Health allowed, a lap "1 km" fires at a different point than the splits' km and the shown distance.
- Fix: one distance source for the whole workout (prefer GPS-filtered `WatchWorkoutRoute` for outdoor, HK only as
  fallback when GPS is absent), chosen in one place.
- Confidence: high.

### IOS-15 (P2) Link protocol versioning
- Evidence: `WatchProtocol.swift:9, 63-66`: any message whose `version != 1` is ignored (application context) or
  answered `"unsupported"` (`WatchService.swift:246-248`); the watch logs `badReply` (`PhoneLink.swift:77-80`) and
  the UI just shows nothing. iOS ships plist `WatchBookmarks`; Wear OS ships KML (`WearBookmarks.kt:16-17`).
- Why: the watch app and phone app update independently; one bump breaks route sharing and requests silently.
  For the future standalone app a single schema helps.
- Fix: send `minVersion`/`version`, accept ranges, surface "Update Organic Maps on the iPhone"; decide one wire format
  (KML for lists, a shared JSON/CBOR schema for navigation) and keep a contract test per platform.
- Confidence: high.

### IOS-16 (P2) Phone lists keyed by name on the watch
- Evidence: `WatchLibrary.swift:95-117`: `collection(named:)` reuses the id of a list with the same name, so a
  second phone list named "Trip" replaces the first on the watch; a renamed phone list arrives as a new list and the
  old copy stays.
- Fix: key by the phone's category id (plus a phone install id, since ids differ per launch per the comment) with a
  name fallback only for migration.
- Confidence: high.

### IOS-17 (P2) Only the last location of a batch is used
- Evidence: `MapModel.swift:1557-1559`: `guard let location = locations.last`.
- Why: if Core Location delivers several fixes at once (deferred/batched delivery with the wrist down), the earlier
  ones never reach `WatchWorkoutRoute`, the Health route or the distance.
- Fix: forward every location to `Navigator.update` for recording (cheap), keep "last only" for the camera and
  guidance.
- Confidence: medium (depends on real-device delivery during a workout session).

### IOS-18 (P2) SwiftUI invalidation and writes at frame rate
- Evidence: `MapModel.swift:308-316`: `@Published var zoom` with `didSet { … saveState() }`; `animateZoom`
  sets it every 16 ms (`:505-522`), autozoom on positions. `NavigationViews.swift:148-151` comment says Always On is
  "drawn only on its timeline's dates", but `AlwaysOnScreen` observes `Navigator` via `@EnvironmentObject`, so every
  publish re-evaluates it.
- Fix: publish zoom at most per frame actually composed (or keep it in `MapLayer`), save camera on rest only;
  in Always On read snapshot values inside the `TimelineView` closure from a non-observed store.
- Confidence: medium (no Instruments trace here; the `MapLayer` split shows the authors already care).

### IOS-19 (P2) Endless marquee animations
- Evidence: `Marquee.swift:47-58`: loop runs while on screen; used by `TurnPanel` street names
  (`NavigationViews.swift:30-33`) over the map during navigation and by list rows.
- Why: a continuously animating view keeps the display pipeline busy for the whole navigation on the bright screen.
- Fix: keep one-line (the owner's rule) but stop after 2-3 rounds and restart on text change (Compose's
  `basicMarquee` default), or only animate on the focused/visible row.
- Confidence: medium.

### IOS-20 (P2) Editing the route while navigating
- Evidence: `removeStop` → `build(...)` → `dropRoute()` first (`Navigator.swift:293-296`, `:478-481`), which resets
  voice, ahead, approach and sets `phase = .idle`; on failure `didBuild` sets `phase = .idle, destination = nil`
  (`:1097-1108`) while `activity` keeps running.
- Why: one failed rebuild (e.g. maps missing) ends guidance with only an alert; the old, still valid route is lost.
- Fix: build into a pending slot while navigating and swap only on success (as the reroute path already does,
  `:1339-1366`).
- Confidence: medium-high.

### IOS-21 (P2) Build and release settings
- Evidence: `iphone/Watch/Watch.xcodeproj/project.pbxproj:2046-2061` (Debug) and the Release twin:
  `MARKETING_VERSION = 1.0`, `CURRENT_PROJECT_VERSION = 1`, `DEVELOPMENT_TEAM = 9Z6432XD7L`. The watch app is
  embedded in `OMaps` (`iphone/Maps/Maps.xcodeproj/project.pbxproj:808-816`).
- Why: an embedded watch app must carry the iOS app's version; it only works when the archive command overrides
  `MARKETING_VERSION` for all targets. A personal team id in the shared project breaks other signers.
- Fix: inherit versions from `xcode/common.xcconfig`; move team to a local xcconfig.
- Confidence: high.

### IOS-22 (P3) Stale docs and comments
- `iphone/Watch/README.md:68` "Voice and Repeat under the controls" (removed, `NavigationViews.swift:1647`);
  `VoiceGuide.swift:7` "the last instruction can be heard again" (no repeat API left); `README.md:142` "Planned:
  WatchTests/". Fix the text; Fable should not trust the README's feature prose without the code.

### IOS-23 (P3) Bridge init
- `MWMWatchRouter.mm:465-471`: `if (self) _dataSource = …;` then `_builder = …` runs unconditionally. Harmless today,
  wrong pattern. Add braces.

### IOS-24 (P3) Small items
- `VoiceGuide.swift:53` logs spoken text (street names, the user's route) with `privacy: .public`.
- Three locale sources: search `Locale.current` (`OrganicMapsWatchApp.swift:294`), catalog
  `Bundle.main.preferredLocalizations` (`MapDownloader.swift:132-134`), voice `Locale.preferredLanguages`
  (`VoiceGuide.swift:33-46`). One helper.
- `WatchService.didLocationUpdate` computes `routeInfo` details for every phone location even with no watch
  (`WatchService.swift:74-97`; `canSend` checked only inside `send*`). Early-return when `!canSend`.
- `listMaps` reply is one message; a phone with the whole world downloaded can pass the 64 KB message limit
  (`WatchService.swift:140-144`); page it or transfer a file.
- `WatchService.send(category:)` returns `false` with no user feedback (`BookmarksListPresenter.swift:258`).

### IOS-25 (P3) Health route insertion
- `WorkoutSession.swift:189-195` inserts one `CLLocation` per call. Batch (e.g. every 10 fixes / 30 s) and consider
  `builder.seriesBuilder(for: .workoutRoute())` (watchOS 10+) so the route is tied to the workout automatically.

### IOS-26 (P3) Invented distance on arrival
- `Navigator.swift:804-805`: without HK distance, a reached route reports `max(traveledMeters, startDistance)`; if the
  GPS dropped (or rests were skipped, `MapModel.swift:1372-1377`), the summary shows the planned length as walked.
  Show the measured value; mark it as estimated if needed.

## 3. Lifecycle and platform checklist (what exists today)

| Topic | State in code |
|---|---|
| Background runtime | `HKWorkoutSession` per navigation/recording (`WorkoutSession.swift:93-126`), plus `UIBackgroundModes: location` and `WKBackgroundModes: workout-processing` (`WatchApp/Info.plist`). Session starts before Health authorization is known. |
| Always On | `scenePhase` + `isLuminanceReduced` → `MapModel.setScreen` (`MapScreen.swift:89-99`); map not drawn, `AlwaysOnScreen` at 1/10/60 s cadence (`NavigationViews.swift:176-181`). Good design. |
| Relaunch mid-workout | Not handled (IOS-01). |
| Permissions | App note before each system prompt (location, Health, motion) via `AccessNote` sheets (`MapScreen.swift:61-87`). Health "Later" re-askable from metrics. Good. |
| Health saved | Workout + route only when `workoutType`/`workoutRoute` share authorized; reads HR, distance, steps, energy, body mass, DOB, sex, VO2max. |
| WatchConnectivity | App context = phone route state; `sendMessage` = live details (1 s, only while reachable) and watch requests (15 s timeout, `ResumeOnce`); `transferUserInfo` = pushed lists; `transferFile` = maps and big lists. No watch→phone data. |
| Background downloads | Background `URLSession` + `WKURLSessionRefreshBackgroundTask` hand-off; hash check by the catalog; server fallback. See IOS-06. |
| Double Tap / Action button | `handGestureShortcut(.primaryAction)` on one main button per screen (watchOS 11+, `WatchIntents.swift:75-85`); `StartWorkoutIntent` with walk/bike/car and `MarkPlaceIntent` during workouts. Real-device unchecked (status doc). |
| Localization | `LocalizedStrings/` 57 languages generated from `strings.txt` incl. `InfoPlist.strings` (usage descriptions translated). No hard-coded UI strings found besides the brand title. |
| Memory | Tile LRU 12-24 sized by `os_proc_available_memory`, trimmed on memory pressure and background (`MWMWatchMap.mm:33-58`, `MapModel.swift:419-423, 1418-1427`). |

## 4. What is good and should not be "fixed"

- Render isolation: `MWMWatchMap` used only on the render queue through `Core` (`MapModel.swift:135-138`), frames
  and placement published from a separate `MapLayer` so 60 Hz glides do not invalidate the screen tree
  (`MapModel.swift:29-65`). Keep.
- Power plan from the core (`WatchPower.plan(for:)`, `MapModel.swift:1443-1485`): GPS off with the wrist down unless
  active, coarse on rests via the motion coprocessor, compass only with the map. Keep; it mirrors Wear OS.
- Stale-result guards everywhere (`self.destination == destination && phase == .building`, `selection?.id ==`,
  `_searchNumber`). Keep the pattern when refactoring.
- `keepRoute` ignores a null route (`MWMWatchRouter.mm:526-527`), so a failed reroute keeps the old guidance. (The
  approach path, IOS-04, is the exception.)
- Pace data shared between threads under `_paceMutex` (`MWMWatchRouter.mm:414-417, 545, 583, 590, 596, 855, 874`).
- Reroute backoff (Ferrostar-style) and "off route for sure" from the core; just move the policy (IOS-12).
- Access notes before system prompts, HK session without measurement on the approach, route saved only with
  permission: matches Apple guidance and the owner's taste.
- The 27.3 Digital Crown workaround (`MapScreen.swift:13-29`) is ugly but deliberate; keep until a real-watch check
  says otherwise.

## 5. Parity with Wear OS (iOS-side gaps only)

| Item | iOS | Wear OS | Action |
|---|---|---|---|
| Turn panel | always full (`MapScreen.swift:247-250`) | full only near, compact sign farther | IOS-09, thresholds into core |
| Voice/Repeat on navigation screen | removed (`NavigationViews.swift:1647`) | none | done; fix README (IOS-22) |
| Lists from the phone | plist, name/coords/color only (`MWMWatchDataSource.mm` bookmarks/tracks) | KML items | unify (IOS-15) |
| Workouts to the phone | via HealthKit sync | sent to phone, Health Connect | both lack track export (IOS-08) |
| Phone route on open | only from the menu (deliberate) | shown when phone navigates (deliberate) | leave, documented |
| Crash recovery | none | (not reviewed here) | IOS-01; check Wear OS too |

## 6. Open questions (settle with a targeted read or a device run)

1. Does an `HKWorkoutSession` start and keep the app running (and allow `WKInterfaceDevice.play` with the wrist
   down) when the user denied or has not yet answered Health sharing? The whole "session alone keeps the app
   running" claim (`WorkoutSession.swift:110`, `:27-30`) rests on it. Needs a real watch; Apple docs for
   `HKWorkoutSession` init/`startActivity`.
2. Can `routing` builders return a non-null but invalid route on failure? If yes, `keepRoute`
   (`MWMWatchRouter.mm:522-550`) replaces good guidance after a failed reroute. Read `libs/wearable/route_builder.cpp`
   `Build`/`BuildTrack*` and their callers.
3. Is `RouteBuilder::Cancel` an atomic flag reset at the next build? (`libs/wearable/route_builder.cpp` Cancel/Build;
   called from main in `Navigator.swift:529-531` and `dropRoute`.)
4. Are the `MWMWatchMap` methods called on the main thread (`pointAt`, `coordinateAtPoint`, `zoomToFit`,
   `centerByDragging`; `MapModel.swift:473, 536, 591, 616, 734, 746, 1227`) free of state the render queue mutates?
   Read `MWMWatchMap.mm:516-600` and `libs/wearable/wearable_framework.cpp` `FromScreen`/`GetZoomToFit`.
5. Does `WCSession.transferFile` read the phone's live `.mwm` lazily, so a phone-side map update during a long transfer
   corrupts it? (`WatchService.swift:145-150`, `MWMWatchDataSource.mm` `mapFile:`.)
6. Do phone maps of another data version route correctly across borders with watch-downloaded neighbours and World
   maps? (`OrganicMapsWatchApp.swift:248-261` mixes sources.)
7. During a workout session on a real watch with the wrist down, are locations delivered one by one or batched
   (IOS-17)?
8. How long does `router.loops(...)` take on a real watch for 10-20 km by bike (IOS-05 severity)? See
   `libs/wearable/route_generator.cpp` and `watch_core_bench`.

## 7. Checked only in the simulator (from the code and `docs/WEARABLES_STATUS.md:49-53`)

Health route save (step 1), Double Tap and Action button (step 4), map transfer from the phone, background downloads,
power use, the voice on the watch speaker (`VoiceGuide.swift:62-66`, `.playback/.voicePrompt` route), the Digital
Crown on 27.3, large-font fields. Treat all as unverified for release.

## 8. Toward a finished watchOS product (3-6 months, iOS-specific)

- Month 1 (robustness): IOS-01/02/03/04/05/13 fixed; Swift test target + CI build (IOS-10); real-device pass on the
  list in section 7; `@Observable` migration of `Navigator`/`MapModel` while splitting (IOS-11).
- Month 2-3 (shared core): move reroute/approach/notice thresholds/remaining ascent/recorder sampling into
  `libs/wearable` (IOS-12, IOS-09) with C++ tests, delete the Swift and Kotlin twins; one link schema (IOS-15) with
  watch→phone track export (IOS-08).
- Month 3-4 (plan steps 13-15): complications/Smart Stack/Control Center (needs a widget extension target), battery
  forecast to the finish (needs IOS-18/19 cleaned first so the measurement is honest), workout mirroring/Live Activity
  on the iPhone (`HKWorkoutSession.startMirroringToCompanionDevice`), which also gives the phone a live copy that
  survives a watch crash.
- Month 5-6 (standalone app cut): the `WatchConnectivity` layer behind a protocol so the future app can talk to its
  own phone app; offline map management with free-space budgeting and update-all over Wi-Fi only; GPX/KML import on
  the watch without the phone (Files/URL); privacy review of logs.
