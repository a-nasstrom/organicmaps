# 07. Product: gaps to a finished product, the split, a roadmap to June 2027

Reviewer: product. Written 2026-12-19 on branch `wearables` (merge-base with `master` 328293b3). Read-only review.
Inputs: `docs/WEARABLES_STATUS.md`, `WEARABLES_PLAN.md`, `WEARABLES_WEAROS.md`, `WEARABLES.md`,
`docs/wearables_research/*` (README and report summaries), spot reads of both apps, 3 web searches (sources at
the end). Findings are product findings (`PROD-NN`); "verified" = checked in code/git, "inferred" = from docs,
store policy knowledge or reasoning. Store-policy statements are from knowledge of the 2025-26 rules; Fable
should re-check the exact current wording before acting on them.

## 0. Scale and pace (verified, git)

| Fact | Value |
|---|---|
| Commits on top of master | 401 (all one author), dated 2026-12-03 .. 2026-12-17: **about two weeks** |
| Watch code (excl. strings) | `libs/wearable` ~12.0k lines (incl. tests/bench), `iphone/Watch/WatchApp` ~11.1k Swift, `WatchCoreApi` ~4.1k, `android/wear` ~17.2k Kotlin + 3.5k JNI C++ |
| Tests | `libs/wearable/wearable_tests` 28 files; `android/wear/src/test` 19 Kotlin files; no watchOS UI tests, no watchOS CI |
| Real devices | **None.** Both apps have been run only in the watchOS simulator and the Wear OS emulators (`docs/WEARABLES_STATUS.md:58`, `docs/WEARABLES_WEAROS.md:103`) |

The feature count is far ahead of the verification. That is the main product fact this review builds on.

## 1. What the product is today, and for whom

**Today:** two standalone smartwatch apps (Apple Watch, Wear OS) on one C++ core, built in the Organic Maps tree
and still branded "Organic Maps". On the wrist alone they download whole-region OSM vector maps (+ terrain:
contours, hillshade), search, build walk/bike/car/transit routes offline, guide with taps and voice, reroute,
follow tracks and OSM hiking/cycling trails, generate round trips with variants, show "Ahead" (water, huts,
toilets, peaks, stops) with ETA at a learned personal pace by grade, warn about a finish after sunset, and record
every outing as a workout (HR, zones, splits, auto-pause, laps, summary, last 30) saved to Apple Health or (via
the phone) Health Connect. A phone link mirrors the phone's route, sends bookmark lists/GPX and maps. Nothing is
released; nothing has run on a real watch; battery use is unmeasured.

**Jobs-to-be-done, scored by what the code already serves:**

| Job | Fit today | Why |
|---|---|---|
| Day hiking / trail walking, phone in the bag, often offline (Alps, Europe) | **Best** | Whole-region offline maps + trails layer + terrain + Ahead water/huts + sunset warning + personal pace on grades + back to start + round trips. Apple's Workout has no map; Google Maps on Wear OS has no offline walking routing |
| City walking / travel | Good | Search, POI cards, walking routes, transit routes; but phone apps (Google/Apple Maps) own this job and the watch is secondary |
| Cycling (road, touring) | Medium | Bike routing and round trips exist; cycling grade scale is wrong for <60 km rides (`WEARABLES_STATUS.md:71`); cyclists mostly use bike computers or a phone on the bars |
| Trail running | Weak | No running workout type on either platform (verified: `WorkoutSession.swift:96-100`, `WorkoutSensors.kt:211-213`); no run preset (`WEARABLES_PLAN.md:277`); pace fields exist |
| Driving | Should not exist on a watch | Car routes and "drive" recordings exist, and on iOS they are written to Health as workouts (PROD-02) |

**Recommendation: pick hiking (day hikes and trail walks) as the one job.** Secondary: city walking (free, comes
with the core). Make cycling a "works, not tuned" mode. Add trail running only after v1 (a run type + run preset
are cheap, but trail-running users judge on GPS/pace accuracy and battery, which are not measured yet). Drop
driving from the watch product.

## 2. Competitive gap table

"us" = this branch. Competitor columns are from `docs/wearables_research/watch_workouts_with_a_map.md`,
`garmin.md`, `WEARABLES_WEAROS.md` "Other Wear OS map apps" and the 2026 searches. Importance is for the hiking
job: H/M/L.

| Feature | us iOS | us Wear OS | Best competitor | Imp. |
|---|---|---|---|---|
| Offline vector maps of whole regions on the watch | yes | yes | WorkOutDoors (OSM vector), Garmin (preloaded topo); Komoot: corridor only | H |
| Offline routing + rerouting on the watch (walk/bike) | yes | yes | Garmin; Cartograph (BRouter); Komoot reroutes back to the planned route only | H |
| Plan on phone/web, sync to watch | partial: phone's route mirrored while it navigates; lists/GPX sent on demand | partial (W5.1/W5.2) | Komoot, Strava, Garmin Connect, Footpath: full planner + route library sync | **H (largest gap)** |
| Route library / import from Komoot, Strava, AllTrails links | no (GPX via phone app only) | no | Footpath, WorkOutDoors (GPX), Garmin (Connect courses) | H |
| Round trip of a given length/direction with variants | yes | yes | Garmin Round-Trip Course (3 variants) | M |
| Up Ahead (POIs on route, ETA) | yes | yes | Garmin Up Ahead, COROS waypoint alerts | M |
| Personal ETA by grade | yes (unique) | yes | Garmin ClimbPro (per climb only) | M |
| Climb list (ClimbPro) | dropped by owner (689a40c) | dropped | Garmin, COROS | L-M |
| Sunset / dusk warning | yes | yes | Garmin sunset field | M |
| Battery forecast to finish | **no** (step 14) | **no** | Garmin/COROS battery estimate per mode | **H** |
| Measured battery per hour | **unknown** | **unknown** | Apple Workout, WorkOutDoors publish/tested by reviewers | **H** |
| Watch face complication / Tile / Smart Stack | **no** (step 13; verified no WidgetKit target) | **no** (W6; verified no TileService) | WorkOutDoors, Komoot, Strava, Garmin glances | H |
| Live Activity / workout mirrored on phone | no (step 15) | n/a | Apple Workout, Strava | L |
| Workout types | hike (all foot), cycling, other (car) | walking, biking | WorkOutDoors dozens; Garmin dozens | M |
| Running / trail running | no | no | everyone | M |
| Workout to Health / Strava | HealthKit + route (sim only) | Health Connect via phone | Apple Workout, WorkOutDoors | H |
| GPX/FIT export of a workout | recording -> track on the watch (`WorkoutSummary.swift:575-582`); no file export | via phone as a track (W5.1) | WorkOutDoors, Garmin | M |
| Voice turns, haptic turns | yes | yes | Komoot, Garmin | M |
| Terrain: contours + hillshade | yes | yes | Garmin topo, WorkOutDoors | M |
| Satellite / raster topo | no | no | WorkOutDoors, Gaia | L |
| Safety (live tracking, incident) | no (by choice: no server) | no | Garmin LiveTrack, Apple Check In/fall detection (system) | M |
| Popularity data (heatmaps, "popular routes") | no | no | Komoot, Strava | M (needs server + users) |
| Languages | 60 | 60 | most: <20 | M (strength) |
| Price | free | free | WorkOutDoors one-off; Komoot/Strava subscription for parts | H (strength) |

**Reading:** on-watch capability is ahead of every third-party Apple Watch app and of every Wear OS app found.
The gaps are all *around* the watch: planning and sync, glanceables, battery truth, and store-grade polish. Note
Komoot and Strava shipped offline watch navigation in Jan 2026 (search 1) and Komoot relaunched on Wear OS in
Oct 2026 (`WEARABLES_WEAROS.md` table): the "nobody does offline on the watch" window is closing.

## 3. Findings: gaps to a shippable product

| ID | Sev | Area | Verified? |
|---|---|---|---|
| PROD-01 | P0 | Never run on a real watch; 32-bit Wear OS build never executed | verified (docs + emulator image facts) |
| PROD-02 | P1 | iOS writes car drives into Health as "Other" workouts | verified |
| PROD-03 | P1 | No OSM attribution and no third-party licenses on either watch | verified |
| PROD-04 | P1 | Battery: no measurement, no forecast, no battery level read | verified |
| PROD-05 | P1 | Identity: bundle IDs, package, signing, brand, map servers are Organic Maps' | verified |
| PROD-06 | P1 | watchOS: no app icon, no privacy manifest for the watch bundle | verified (absence) |
| PROD-07 | P1 | Health/sensor store declarations not prepared (Play health, FGS, HC; Apple 5.1.3) | inferred |
| PROD-08 | P1 | No free-space check before map downloads | verified (absence) |
| PROD-09 | P1 | No crash/diagnostics path at all | verified (absence) |
| PROD-10 | P1 | No glanceables: no way to start from the watch face | verified |
| PROD-11 | P2 | Activity types differ between platforms; no run type | verified |
| PROD-12 | P2 | No onboarding; activation depends on map transfer never checked on device | partly verified |
| PROD-13 | P2 | No product metrics, not even local | verified (absence) |
| PROD-14 | P2 | Parity is kept by hand-duplicated logic (rebuild policy, position mark) | verified |
| PROD-15 | P2 | No support channel on the watch | verified |
| PROD-16 | P3 | Watch carries phone-app settings that a hiking watch app does not need | inferred |

### PROD-01 (P0) Nothing has run on a real watch
- Evidence: `docs/WEARABLES_STATUS.md:58` "Checked only in the simulator, a real watch needed: the route saved in
  Health (step 1), Double Tap ... power use"; `docs/WEARABLES_WEAROS.md:101-103` emulators are 64-bit only, "The
  32-bit build is checked only on a real watch"; same doc: Pixel Watch 3/4 and Galaxy Watch 4/8 report
  `armeabi-v7a` only. Apple Series 8 / SE 2 / Ultra 1 run `arm64_32` (`docs/WEARABLES.md:23-24`), also never run.
- Why: the ABI most Wear OS users run and the arch of older Apple Watches have never executed; Canvas speed on
  real SoCs is an open question (`WEARABLES_WEAROS.md` "Open questions" 1); HealthKit save, Double Tap, Action
  button, phone->watch map transfer (`WEARABLES.md` roadmap 4: "does not complete in the simulator") all unproven.
- Fix: before any new feature, a device lab: Apple Watch SE 2 (arm64_32) + one current Series + Ultra; Galaxy
  Watch 4 or 5 (1.5 GB RAM floor), Pixel Watch 3. A written 10-check smoke list per platform (install, first map
  via Wi-Fi and via phone, route, 60-min walk with wrist down, Health save, crash-free). TestFlight internal +
  Play internal track.
- Confidence: high.

### PROD-02 (P1) iOS saves car navigation and "drive" recordings as Health workouts
- Evidence: `iphone/Watch/WatchApp/Navigator.swift:702-705` every navigation calls `beginActivity`;
  `:735` `workout.start(for: type, collecting: !waitsForRoute)`; `WorkoutSession.swift:96-100`
  `case .pedestrian: .hiking / case .bicycle: .cycling / default: .other`; `WatchIntents.swift:14,21,31` offers
  "Drive" as a recording. Wear OS does the opposite: `WorkoutSensors.kt:209-213` "Driving is no exercise" -> null.
- Why: a car trip becomes an "Other" workout with energy and Exercise minutes in the Activity rings: wrong data
  in Health and a review risk (App Review 5.1.3: apps must not write false or inaccurate data to HealthKit;
  `workout-processing` background mode is for workouts). Also a parity break.
- Fix: car navigation keeps the app alive without an `HKWorkoutSession` (or with one that is never saved:
  `collecting: false` and discard on end), and drop "Drive" from the Action-button recordings; for the own app,
  remove car mode from the watch (section 4). Confidence: high (code path), medium (review outcome).

### PROD-03 (P1) No OpenStreetMap attribution, no third-party license texts on the watches
- Evidence: grep for `openstreetmap|copyright|©` in `iphone/Watch/WatchApp/*.swift` and
  `android/wear/src/main/java` finds nothing but string-file comments; settings end with only the version
  (`SettingsScreen.swift:106-107`, `ListScreens.kt:226`). `data/copyright.html` and `NOTICE` exist for the phone
  apps but are not shown on the watch.
- Why: ODbL requires visible "© OpenStreetMap contributors" attribution for maps made from OSM; Apache-2.0 asks to
  ship NOTICE/license texts with binaries; FreeType (FTL), ICU, HarfBuzz etc. ask for credits. The watch apps are
  declared standalone (`Info.plist:43` `WKRunsIndependentlyOfCompanionApp`, `AndroidManifest.xml:56`), so a user
  may never see the phone's copyright page.
- Fix: "© OpenStreetMap" line on the map (small, at the bottom rim, fading after a few seconds is common) plus an
  About row in settings with OSM attribution, version, and a scrollable licenses list generated from
  `data/copyright.html`. Confidence: high.

### PROD-04 (P1) Battery: unmeasured, unforecast, not even read
- Evidence: no `batteryLevel`/`BatteryManager` use in either app (grep); only Low Power Mode and thermal state
  (`MapModel.swift:412,1444-1445`, `PowerPlan.kt:44-45`). Step 14 "Battery in sight" and W7 "battery per hour of
  navigation" left. `docs/WEARABLES.md` "Power" describes a 60-min walk protocol never run.
- Why: battery is the #1 complaint for watch navigation in the project's own research
  (`watch_workouts_with_a_map.md` intro; `WEARABLES_WEAROS.md` complaints list). Without a number the product
  cannot promise "a 6-hour hike", and reviewers will test it on day one.
- Fix: (1) Run the 60-min protocol on each device in four modes (map on, wrist down navigating, metrics page,
  system Workout app as baseline); publish %/h in the docs. (2) Ship step 14's core part first: drain estimate
  from `WKInterfaceDevice.batteryLevel` / `BatteryManager` samples vs remaining time from personal pace; a single
  "battery may not last" banner and the saving GPS mode offered. (3) Targets (our choice): navigating with
  wrist mostly down <= 10 %/h Series/Galaxy, <= 6 %/h Ultra. Confidence: high (absence), medium (targets).

### PROD-05 (P1) Every identity is Organic Maps'
- Evidence: `iphone/Watch/Watch.xcodeproj/project.pbxproj:2112` `app.organicmaps.watchkitapp`, embedded in OM's
  iPhone app (`Info.plist` `WKCompanionAppBundleIdentifier`); `android/wear/build.gradle:18`
  `applicationId rootProject.ext.appId` = `app.organicmaps` (`android/build.gradle:40`), branding from
  `:libs:branding`, `app_name` "Organic Maps" (`android/wear/src/main/res/values/strings.xml:2`); maps from OM's
  meta server and CDN (`MapDownloader.swift:6,187`, `MWMWatchMapsCatalog.mm:76`).
- Why: the owner cannot publish under these IDs or signing keys; using the "Organic Maps" name/logo needs the
  project's consent (Apache-2.0 grants no trademark rights, section 6; brand oversight is with OM's board,
  `docs/GOVERNANCE.md:19`); a separate app pulling maps from OM's donation-funded CDN needs their permission.
- Fix: decide the distribution path now (section 4): own bundle IDs/package, own name and icon, and either an
  agreement with OM for map hosting or an own map pipeline. Confidence: high.

### PROD-06 (P1) watchOS store assets: no icon, no privacy manifest
- Evidence: `iphone/Watch/WatchApp/Images.xcassets` holds only 4 route imagesets, no AppIcon; no
  `ASSETCATALOG_COMPILER_APPICON` in the watch project; the only `PrivacyInfo.xcprivacy` is
  `iphone/Maps/PrivacyInfo.xcprivacy`. The watch app uses `@AppStorage`/UserDefaults (required-reason API) and
  file APIs (`WorkoutSummary.swift:108-133`).
- Why: an upload without an icon fails validation; required-reason APIs without a manifest in that bundle get
  ITMS warnings/rejection (enforced since May 2024; per-bundle scope: medium confidence).
- Fix: watch AppIcon (1024 single-size), `PrivacyInfo.xcprivacy` in the watch target declaring
  UserDefaults (CA92.1), file timestamp if used, `NSPrivacyTracking=false`, collected data none.
  Confidence: high (icon), medium (manifest scope).

### PROD-07 (P1) Health and sensor declarations for the stores are not prepared
- Evidence: Wear OS uses `READ_HEART_RATE`/`BODY_SENSORS`, `ACTIVITY_RECOGNITION`, FGS types
  `location|health` and `dataSync` (`android/wear/src/main/AndroidManifest.xml:12-34,74,78`); the phone module
  asks for Health Connect `WRITE_EXERCISE`, `WRITE_EXERCISE_ROUTE`, `WRITE_HEART_RATE`...
  (`android/sdk/wear/gms/src/main/AndroidManifest.xml:4-10`); `WEARABLES_WEAROS.md` W4.3: "Before the release:
  the data types declared in the Play Console". iOS reads body mass, birth date, sex, VO2max
  (`WorkoutSession.swift:78-85`).
- Why: Play requires a Health Connect permissions declaration (reviewed, with privacy policy), the Health apps
  declaration, the Data safety form and a foreground-service-type declaration with a demo video; App Store
  requires a privacy policy URL for HealthKit apps and HealthKit use clearly shown in UI and listing. Reading
  birth date/sex/body mass must be justified (energy estimate) or it invites a rejection question.
- Fix: one privacy policy page (on-device only, no collection; Health data never leaves the user's devices),
  Data safety "no data collected/shared" if no own server, declarations drafted from this list, FGS demo videos
  recorded on a real watch. Confidence: medium (policy wording to re-check).

### PROD-08 (P1) No free-space check before map downloads
- Evidence: no `volumeAvailableCapacity`/`StatFs`/`usableSpace` in `iphone/Watch` or `android/wear` (grep).
- Why: maps of 50-300 MB plus terrain on watches whose free space is shared with music/podcasts; a full disk
  mid-download is a classic "offline maps failed" complaint (`WEARABLES_WEAROS.md` complaints: "map downloads of
  gigabytes that fail").
- Fix: check required size (map + terrain + 10 % slack) before enqueueing; show "needs X MB, Y free"; a storage
  total in the Maps screen. Confidence: high (absence).

### PROD-09 (P1) No crash or diagnostics path, even without a server
- Evidence: only `os.Logger` in the watchOS app (e.g. `WorkoutSession.swift:76`); nothing reads
  `ApplicationExitInfo` on Wear OS; no Crashlytics/Sentry (correct for the privacy stance).
- Why: a beta on real watches will crash in ways the simulator hides (32-bit, memory kills on 1.5 GB watches).
- Fix (server-free): App Store Connect / Xcode Organizer crash logs (users who share analytics) and Play Console
  Android vitals (crashes/ANR, Wear OS form factor) cover the store builds; on the watch, keep a small ring buffer
  of last-exit reasons (`ApplicationExitInfo` on Wear OS 3+; a "clean exit" flag on watchOS) and core asserts, and
  a "Send report" that goes through the phone's share sheet only when the user taps it. Confidence: high.

### PROD-10 (P1) No glanceables: cannot start from the watch face
- Evidence: no WidgetKit/ControlWidget target, no `TileService`/complication service (grep); steps 13 and W6 left.
- Why: on both platforms the watch face is the main entry; retention of watch apps without a complication/tile
  is poor (inferred, consistent with every competitor shipping one). Also blocks the Control Center control
  (`WEARABLES_STATUS.md:57`).
- Fix: minimal v1: one complication/tile "Start hike / Back to start / next turn while navigating"; skip
  relevance and Smart Stack tuning. Confidence: medium.

### PROD-11 (P2) Activity types differ; no running
- Evidence: iOS every foot workout is `.hiking` (`WorkoutSession.swift:97`), Wear OS every foot workout is
  `WALKING` (`WorkoutSensors.kt:211`); iOS metric pages distinguish walk/hike by trail or outdoors style
  (`Navigator.swift:960-965`) but Health gets hiking regardless.
- Why: city walks counted as hikes in Apple Fitness; the two apps export different types for the same outing;
  running users have no type.
- Fix: one core enum (walk, hike, run, ride) chosen by the user at start (default from context as today), mapped
  per platform; add run with a run preset. Confidence: high.

### PROD-12 (P2) No onboarding; the activation path is unproven
- Evidence: no first-run flow in either app (grep "onboard|welcome|firstLaunch" empty); W1.5 shows a hint
  without maps; permission primers exist. Map transfer from the iPhone never completed in the simulator
  (`docs/WEARABLES.md` roadmap 4); Wear OS over the phone's Bluetooth proxy is ~4 KB/s (`WEARABLES_WEAROS.md`
  table), so a map needs Wi-Fi/LTE.
- Why: "first map on the watch" is the activation event; it is the most failure-prone step.
- Fix: 3-screen first run: region suggested from coarse location or the phone's maps -> download (Wi-Fi asked
  for, size and free space shown) -> "try a round trip / back to start". Measure it (PROD-13).
  Confidence: medium.

### PROD-13 (P2) The product cannot judge itself
- Evidence: no counters of any kind beyond the workout history.
- Fix: an opt-in, on-device "Product stats" store in `libs/wearable` (no positions, no IDs, aggregates only,
  viewable on the phone, exported only by the user). Metrics in section 3.2. Confidence: high.

### PROD-14 (P2) Parity is maintained by duplicated logic
- Evidence: rebuild pauses in Kotlin `android/wear/src/main/java/app/organicmaps/wear/route/Guide.kt:325`
  `REBUILD_PAUSES_MS = longArrayOf(10_000, 30_000, 60_000, 120_000)` and in `Navigator.swift`
  (`WEARABLES_STATUS.md:67-70` asked to move them to C++ before Wear OS; it was not); position-mark logic in
  both `MapModel.swift` and `MapModel.kt` (`WEARABLES_PLAN.md:253-254`); `Navigator.swift` 1380 lines vs
  `Navigator.kt` 688 + `Guide.kt` 327.
- Why: every guidance fix now costs two implementations and a parity check; drift is how PROD-02/11 happened.
- Fix: move rebuild policy, auto-pause ticker, pace saving and position-mark choice into `libs/wearable`
  before new features. Confidence: high.

### PROD-15 (P2) No support channel
- Evidence: settings end with the version row only (see PROD-03).
- Fix: About row with a short URL/QR to a FAQ + issue tracker; "Send report" (PROD-09). Confidence: high.

### PROD-16 (P3) Phone settings copied to the watch
- Evidence: watch settings include 3D buildings, transliteration, roads to avoid, car/transit routes
  (`WEARABLES_WEAROS.md` parity rows W1, W3).
- Why: each is a test and parity cost with little value on a 40 mm hiking screen.
- Fix: in the own app, cut 3D buildings, car, transit on the watch; keep units, large font, appearance, GPS mode.
  Confidence: medium.

## 3.1 Store readiness checklist (both stores)

| Item | iOS | Wear OS / Play | State |
|---|---|---|---|
| Own IDs, signing, team | `app.organicmaps.watchkitapp` | `app.organicmaps` | missing (PROD-05) |
| Distribution shape | embedded in an iPhone app, or watch-only (`WKWatchOnly`) | standalone listing allowed (`standalone=true` set) | decide |
| App icon | none | `@mipmap/ic_launcher` from OM branding | missing / OM's |
| Privacy manifest / Data safety | none for the watch | form not filled | missing |
| Privacy policy URL | needed (HealthKit) | needed (health permissions) | missing |
| Health declarations | HealthKit use visible in UI and listing | HC permissions declaration (phone), Health apps declaration, FGS declaration + videos | missing |
| Target API / ABIs | watchOS 10+, arm64 + arm64_32 | API 35+ required since 2026-08-31; arm64 + armeabi-v7a set | ABIs ok, device unrun |
| Screenshots | per watch size, localized | round screenshots | missing |
| Attribution / licenses | none on watch | none on watch | missing (PROD-03) |
| Review risks | car as workout (PROD-02); workout session used for approach without collecting (`Navigator.swift:735`) | FGS `health` while only navigating; `CHANGE_NETWORK_STATE` justification | fix before submit |

## 3.2 Metrics the product should collect (local, opt-in) and KPIs

All counted on the watch in `libs/wearable`, aggregated per week, never positions or identifiers; the user sees
them and may export them through the phone. Store dashboards (App Store Connect analytics, Play Console) add
installs, retention and crashes without an SDK.

| KPI | Definition | Target for v1 (our choice) |
|---|---|---|
| Activation | first map installed AND first outing (nav or recording >= 10 min) within 7 days of install | >= 40 % |
| Map install success | downloads finished / started; median time; failures by cause (space, network, hash) | >= 95 % |
| D7 / D30 retention | weeks with >= 1 outing | D30 >= 20 % |
| Navigation share | outings with a route or trail / all outings | >= 50 % (the product's reason to exist) |
| Completion | outings that reached the finish or "back at start" / navigations started | >= 70 % |
| Off-route alerts | per 10 km; false ones = back on route within 30 s without reroute | false <= 0.5 / 10 km |
| Reroute | success rate; median time to new route | >= 95 %; <= 5 s |
| ETA quality | |predicted at start - actual| / actual, on foot, after 3 outings (personal pace) | median <= 10 % |
| Battery | %/h by mode (map on, wrist down navigating, recording only), per model | see PROD-04 |
| Stability | crash-free outings; exit reasons | >= 99.5 % |
| Render | tile ms p95, frame ms p95 on device | budget per device after first measurements |
| Feature use | Ahead opened, voice on, round trip used, back to start used | informs cuts |

## 4. The split into the owner's own outdoor app

**Licensing facts (verified/inferred):** Organic Maps is Apache-2.0 (`LICENSE`), so a fork may be closed-source
or commercial if it keeps `LICENSE` and `NOTICE`, marks modified files, and ships third-party notices
(`data/copyright.html` lists them; FreeType FTL, ICU, HarfBuzz, Boost etc. are permissive, no GPL found in
`3party/`, medium confidence: re-check fonts and `3party/*/LICENSE*` before release). No trademark rights: name,
logo, icons, `omaps.app` links and store texts must change. OSM data is ODbL: attribution in the app, and if the
owner builds and distributes own `.mwm` files they are a derivative database that must be offered under ODbL.

| Keep | Cut (from the own product) | Why |
|---|---|---|
| `libs/wearable`, `libs/cpu_render`, `libs/platform/location_service`, the `.mwm` stack (indexer, routing, search, storage), terrain, outdoors style, trails layer | Car routing and car "workouts" on the watch; transit routes on the watch | Hiking job; PROD-02; parity cost |
| Workouts + Health export, personal pace, Ahead, round trips, sunset, back to start, voice/taps | 3D buildings, transliteration, roads to avoid on the watch; the subway layer | Low value on a watch |
| Phone side: map, bookmarks/tracks, GPX import, track recording, a *planner* that sends routes to the watch | CarPlay/Android Auto, OSM editor (initially), phone car navigation UI | Not the outdoor job; large maintenance surface |
| Strings in 60 languages | Step 18 "analysis" ideas beyond splits/zones (TRIMP, CTL/ATL, readiness) | Strava/Apple Fitness/Athlytic own this; formula liability |

**Distribution options (decide by end of January 2027):**

| Option | Pros | Cons |
|---|---|---|
| A. Upstream to Organic Maps | huge reach, maps hosted, brand | upstream plans a phone companion only (#12030 per `WEARABLES_WEAROS.md`); ~290k changed lines incl. strings; their review culture; loss of control |
| B. Own app, watch-first: watch-only iOS app (`WKWatchOnly`) + standalone Wear OS app; phone link later | fastest path to stores; no phone-app fork to maintain at launch | no planner/phone link at launch (iOS phone link code is in OM's iPhone app); App Store discoverability of watch-only apps is low |
| C. Own app with own phone apps (fork of OM phone apps) | full planner + sync, the long-term product | biggest cost: rebrand phone apps, CarPlay/AA removal, upstream merges into `iphone/Maps` and `android/app` (most conflict-prone, `docs/WEARABLES.md` seam 6) |

Recommendation: **B for v1 (May 2027), then C** with a slim phone companion (planner, library, sync) rather than
the full OM phone app.

**Risks of the split:**
- Map hosting: own generator runs on the planet monthly (large RAM/disk machine, days of compute) plus a CDN; or a
  written agreement with OM to use their files/servers. Without one of these there is no product. P0 decision.
- Upstream sync cost: today 10 small seams (`docs/WEARABLES.md` "seams") keep merges cheap; a phone-app fork (C)
  raises it sharply. Rule: never touch `libs/*` outside `wearable`/`cpu_render` except via upstreamable commits;
  merge upstream monthly in `wearables-upstream-<date>`.
- `.mwm` format/data-version coupling: the app must match the map data version it downloads; with own hosting the
  owner also owns the "servers keep only current data" problem (`WEARABLES_STATUS.md:107`).
- Community/brand perception of a commercial fork of a donation-funded project: be explicit about credit and
  keep core fixes flowing upstream (`wearables-om-*` branches).
- Bus factor: one author, ~400 commits in two weeks; docs are rich but long (Fable/humans pay to read them).

## 5. Roadmap to June 2027

Dates: Month 0 = 2026-12-19. Hiking season in Europe starts May: v1 must be in stores before it.

### Month 0-3 (to mid-March 2027): "Make it real" (feature freeze)
- Deliverables: device lab and smoke lists (PROD-01); battery protocol run and numbers published (PROD-04);
  PROD-02, -03, -06, -08, -11 fixed; rebuild policy / auto-pause / pace saving / position choice moved to C++
  (PROD-14); local product stats + exit-reason ring buffer (PROD-09, -13); step 14 core (battery forecast,
  one banner); minimal complication + Tile (PROD-10); Wear OS W7 items (R8, baseline profiles, release build
  speed on 32-bit); TestFlight + Play closed test with 20-50 hikers; decision memo on split option and map hosting.
- Exit criteria: all P0/P1 above closed; 10 logged real outings per platform; crash-free outings >= 99 %; battery
  %/h known for 5 devices; false off-route <= 1 / 10 km in logs; activation path works on device in < 15 min.
- Risks: real devices reveal Canvas/CPU too slow on Galaxy Watch 4 (fallback in docs: `drape`) or memory kills;
  HealthKit/Health Connect behaviour differs from the simulator; map hosting decision stalls.

### Month 3-5 (mid-March to mid-May 2027): "Ship v1"
- Deliverables: rebrand (name, icon, IDs, signing), own privacy policy and FAQ site, licenses/About screen;
  map hosting live (own or agreed); onboarding (PROD-12); store listings, screenshots in top 10 languages;
  store declarations (PROD-07); run/trail-run type with preset; GPX import from a URL/share on the phone side if
  option C started; public release on App Store (watch-only) and Play (Wear OS) by early May.
- Exit criteria: both stores approved; crash-free >= 99.5 %; activation >= 40 % in the first 2 weeks;
  rating >= 4.3; battery complaints < 10 % of reviews.
- Risks: review rejection on HealthKit/FGS use; watch-only discoverability; support load from one person.

### Month 5-6 (mid-May to June 2027): "Season and learn"
- Deliverables: two-week release cadence; fixes driven by the local stats users share and store vitals; step 19
  position arrow (only if it reads at a glance on device); step 17 safety hints (Check In compatibility);
  slim phone companion planner (option C) started; WWDC June 2027: assess watchOS 28 betas (Workout/Maps changes
  could close the gap: watch it).
- Exit criteria: D30 >= 20 %; navigation share >= 50 %; ETA median error <= 10 %; no regression in guidance
  simulations across releases.
- Risks: Apple or Google add offline hiking routing to their own watch apps; Komoot/Strava improve watch apps.

### What to stop doing
- New features before device verification (the freeze above). The plan's steps 15, 16, 18 wait until after v1.
- Car and transit work on the watch; the subway layer; pixel-level parity on items users do not notice.
- Copying phone settings to the watch by default (PROD-16).
- Long narrative docs per step; keep one spec section and a short status line. Research reports only when a
  decision depends on them.

## 6. What is good and should not be touched

- One C++ core for both watches with platform-thin UIs; CPU renderer instead of `drape` (`WEARABLES_WEAROS.md`
  "Rendering"): the right call for watchOS and for parity.
- Standalone-first: maps, routing, workouts on the watch; phone as an addition.
- Power policy in the core (`libs/wearable/power_policy.*`), Always On without the map, frames moved by the
  compositor: the right levers even before measurement.
- Personal pace by grade, Ahead, round-trip variants, sunset warning: real differentiators per research.
- Privacy stance (no own server, no live sharing, no tracking SDK): a market position; keep it and say it in
  the listing.
- Rules for "core first + tests + sources of formulas"; three sizes per platform; 60 languages.
- Off-route discipline (10 s, accuracy gate, hysteresis) taken from studied engines.

## 7. Open questions for Fable (targeted reads)

1. Does iOS car navigation end with a saved HKWorkout in every path, or is there a discard for `.car`?
   Read `iphone/Watch/WatchApp/Navigator.swift` (`endActivity`, around 738+) and `WorkoutSession.swift:206-232`.
2. Is the iOS phone link (`iphone/Maps/Core/Watch/WatchService.swift`) separable into a slim companion, and how
   much of the watch's behaviour depends on it (lists, maps transfer)? Decides option B vs C.
3. Does the watchOS app compile and keep features with `WKWatchOnly` (no companion)? Read
   `iphone/Watch/WatchApp/PhoneLink.swift` for hard dependencies.
4. Fonts and `3party/*` licenses actually linked into the watch binaries (`android/wear/src/main/cpp`
   CMake, `iphone/Watch/WatchCoreApi` project): any non-permissive ones?
5. Is the Wear OS `health` FGS type started for navigation without a workout (e.g. car route)? Read
   `android/wear/src/main/java/app/organicmaps/wear/route/NavigationService.kt` and `NavigationTask.kt`.
6. Do the recorded tracks on the Apple Watch ever reach the phone (sync), or stay on the watch?
   `iphone/Watch/WatchApp/WatchLibrary.swift`, `WorkoutSummary.swift:575-582`.

## Sources (web, 2026-12)
- [9to5Mac: offline map routes for Strava and Komoot on Apple Watch (Jan 2026)](https://9to5mac.com/2026/01/28/apple-watch-offline-map-routes-debut-for-strava-and-komoot-apps/)
- [Wareable: Komoot offline mapping and turn-by-turn on Apple Watch](https://www.wareable.com/sport/komoot-offline-mapping-route-guidance-apple-watch-app-update)
- [WorkOutDoors on the App Store](https://apps.apple.com/us/app/-/id1241909999)
- [Google Pixel Watch help: Google Maps offline, no offline walking/cycling directions](https://support.google.com/googlepixelwatch/answer/15395290?hl=en)
- [Android Authority: Wear OS offline maps](https://www.androidauthority.com/wear-os-offline-maps-3477456/)
- [BikeRadar: Komoot phone-free navigation on Wear OS](https://www.bikeradar.com/news/komoot-extends-its-phone-free-tech-to-wear-os-devices)
- [Apple Watch User Guide: offline maps from iPhone Maps](https://support.apple.com/en-au/guide/watch/apd0111bf788)
