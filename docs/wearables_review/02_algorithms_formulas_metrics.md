# 02 · Algorithms, formulas and metrics: are they correct and fit for purpose?

Scope: every number the watch apps compute or show: core `libs/wearable/`, Swift `iphone/Watch/` and Kotlin/JNI
`android/wear/`. Read-only review on branch `wearables` (2026-12-18). I read all core files myself. The Swift and
Kotlin inventories came from two read-only sub-reviews, and I re-read the claims marked "verified". Paths are
repo-relative. "Verified" means I read the lines myself. "Agent" means a sub-review reported it with file:line and
I did not re-open those lines. "Inferred" means it is reasoning, not something read in the code.

Shorthands: v = speed (m/s), d = distance (m), t = time (s), h = height (m), g = grade (rise/run), A = accuracy (m).

## 1. Metrics table

| # | Metric | Where | Formula as implemented | Source claimed | Verdict |
|---|---|---|---|---|---|
| 1 | Workout distance, watchOS | `iphone/Watch/WatchApp/Navigator.swift:685-687` | HK `distanceWalkingRunning`/`distanceCycling` sum ?? GPS sum (`WorkoutRouteFilter`) | Apple HK | OK on its own; differs from Wear OS (ALG-02); switches source during a workout (ALG-16) |
| 2 | Workout distance, Wear OS | `android/wear/.../route/WayDone.kt:38-54` → `libs/wearable/workout_route.cpp:46-78` | Σ haversine between kept fixes; keep if A≤30, Δd ≤ vmax·max(Δt,1), vmax 12/30/70; jump kept after 3 agreeing fixes | own | **Biased up**: no jitter gate, counts while paused (ALG-02) |
| 3 | Current speed/pace | `libs/wearable/workout_metrics.cpp:179-191` | v = (d_last − d_k)/(t_last − t_k), k = newest sample ≥30 s before last | "sports watches" (own) | Formula fine; fed and refreshed wrongly (ALG-07) |
| 4 | Average speed/pace | `iphone/Watch/WatchApp/NavigationViews.swift:1245-1268`, `android/wear/.../ui/MetricTiles.kt:128-138` | d / moving time | — | OK; moving time is inflated by pause lag (ALG-06) |
| 5 | Pace display | `iphone/Watch/WatchApp/WorkoutSummary.swift:623-634`, `MetricTiles.kt:207-211` | s/unit = unit/v; "–" if v ≤ 0.167 m/s (≥100 min/unit) | — | OK; same on both |
| 6 | Ascent/descent (live, summary) | `libs/wearable/workout_metrics.cpp:205-232`, threshold `workout_analysis.hpp:45` | dead band: when \|h − ref\| > 5, add the step to asc/desc and set ref = h | "as the phone" (`ElevationInfo`) | Algorithm OK for DEM; **wrong input** (GPS/DEM mix, no barometer) (ALG-01) |
| 7 | Altitude field | `Navigator.swift:984-991`; `android/wear/.../route/Workout.kt:244-249` | GPS altitude if 0<vAcc≤20 m, else route DEM at passed distance | own | **P1**: source mix; Wear OS mixes ellipsoid and sea-level heights (ALG-01) |
| 8 | Terrain (up/down/flat m) | `libs/wearable/workout_analysis.cpp:40-71` | the way since the last change above 5 m counts as up/down if \|Δh\|/way ≥ 0.02 | own | Fine; inherits ALG-01 |
| 9 | Splits, fastest split | `workout_analysis.cpp:73-136` | split time by linear interpolation at each unit mark; HR time-weighted; fastest needs ≥2 whole splits | fitness apps | Correct |
| 10 | Max speed / "best pace" | `workout_analysis.cpp:138-154` | max over full ≥30 s windows of Δd/Δt | own | Correct; spikes from distance gained while paused (ALG-02/06) |
| 11 | HR max | `workout_analysis.cpp:8-11`; Swift `WorkoutSession.swift:45-52`; Wear setting only | 208 − 0.7·age (Tanaka 2001) or the user's setting | Tanaka | Formula correct; **Wear OS "Auto" turns zones off** (ALG-04) |
| 12 | HR zone, zone seconds | `workout_metrics.cpp:193-203`, `workout_analysis.cpp:13-38`, bounds `workout_analysis.hpp:25` | zone z if HR/max ∈ [0.5+0.1(z−1), 0.5+0.1z); above max → 5 | Edwards 1993 | Correct and consistent; inputs sampled only with GPS (ALG-19) |
| 13 | Active energy, watchOS | `WorkoutSession.swift:288-289`; fallback `libs/wearable/workout_energy.cpp:66-100` | HK `activeEnergyBurned`; fallback Keytel (HR ≥ 90) or ACSM/Compendium | Keytel 2005, ACSM 11th, Compendium 2011 | Coefficients verified exact; fallback rarely runs |
| 14 | Energy, Wear OS | `android/wear/.../route/WorkoutSensors.kt:162` | Health Services `CALORIES_TOTAL` (includes resting) | HS | **Parity mismatch** (ALG-03) |
| 15 | Keytel | `workout_energy.cpp:25-33` | M: −55.0969+0.6309HR+0.1988W+0.2017age; F: −20.4022+0.4472HR−0.1263W+0.074age (kJ/min) /4.184 − W/60 | Keytel 2005 | Matches source |
| 16 | ACSM on foot | `workout_energy.cpp:35-45` | VO2 net = 0.1S+1.8SG (S<134 m/min) else 0.2S+0.9SG; G∈[0,0.4]; kcal = VO2·W/1000·5; 0 below 50 m/min | ACSM | Matches; downhill as level, joggers at 100–134 m/min treated as walking (ALG-18) |
| 17 | Cycling MET | `workout_energy.cpp:47-64` | <10 mph 4.0, 10–12 6.8, 12–14 8.0, 14–16 10.0, 16–20 12.0, ≥20 15.8; kcal=(MET−1)·W·h | Compendium 2011 | Values match; ignores grade (ALG-18) |
| 18 | Route ascent/descent, min/max | `libs/wearable/elevation_profile.cpp:28-62` | DEM samples at segment ends; 5 m dead band; raw sums if the filtered sums are 0; bridges/tunnels straight | phone `ElevationInfo`, Valhalla | Correct; the round trip skips the bridges/tunnels input (ALG-13) |
| 19 | Elevation chart | `elevation_profile.cpp:64-84` | even-distance resample to N points (120 for chart, 1000 for pace, 500 for loops) by lerp | — | Point sampling can drop peaks (ALG-27) |
| 20 | Remaining ascent | Swift `Navigator.swift:1210-1228`; Kotlin `android/wear/.../route/Route.kt:73-85` | 5 m dead band over the 120-point chart from the first point ≥ passed | "as the total" | Duplicated in two languages; disagrees with the total (ALG-08) |
| 21 | Ascent to a point ahead | `libs/wearable/route_ahead.cpp:216-243` | Σ max(Δh,0), **no threshold** | — | Inconsistent with #18/#20 (ALG-08) |
| 22 | Chart A–B climb (watchOS) | `iphone/Watch/WatchApp/NavigationViews.swift:905-919` (agent) | raw Σ of Δh, no threshold | — | A 4th ascent algorithm (ALG-08) |
| 23 | Hike grade (NPS) | `elevation_profile.cpp:143-148,153` | R = √(2·gain_ft·len_mi); classes <50,<100,<150,<200,≥200 | NPS Shenandoah | Matches source |
| 24 | Ride grade (British Cycling) | `elevation_profile.cpp:203-206,154` | S = len_km·gain_km; bands 100/200/300/450 | "BC sportives 2013" | Source not checkable; scale useless under ~60 km (ALG-12) |
| 25 | Slope colours | `elevation_profile.cpp:178-191`; window `NavigationViews.swift:923-938`, `RouteScreens.kt:506-519` | foot: share = e^(−3.5\|g+0.05\|), cuts 0.7/0.5/0.35/0.2; bike: 3/6/9/12 %; g over ±max(L/80, 50 m) | Tobler 1993 | Tobler correct; cuts are our choice |
| 26 | Router ETA (upstream) | `libs/routing/edge_estimator.cpp:119-153` | foot ETA factor = e^(−3.5(0.05−\|t+0.05\|)) (Tobler ratio W(0)/W(t)); other model above `kMountainSicknessAltitudeM` | Tobler | Correct (upstream, not ours) |
| 27 | Personal pace / ETA | `libs/wearable/personal_pace.cpp:18-135`, `guidance.cpp:71-88` | 7 grade bands; factor_b = clamp((u_b + 300·F)/(r_b + 300), 0.4, 3), F = clamp((Σu+600)/(Σr+600)); ETA = Σ r_b(remaining)·factor_b | own (ClimbPro idea) | Sound shrinkage estimator; no rest time (ALG-05) |
| 28 | Arrival time | `NavigationViews.swift:1294-1297`, `MetricTiles.kt:160-170` | now + remaining moving seconds | — | Optimistic by every future rest (ALG-05) |
| 29 | Sunset/darkness | `libs/wearable/daylight.cpp:26-57` | warn if now+ETA > sunset at finish (civil dusk = "dark"); only if it is day at the finish now | Garmin "Til Sunset" idea | Logic OK; ETA too optimistic, no margin, approach ignored (ALG-05) |
| 30 | Time to sunset field | `daylight.cpp:43-49` | next sunset at user − now | — | OK |
| 31 | Auto-pause | `libs/wearable/workout_events.cpp:13-67` | pause: v<0.5 for 8 s (bike v<1.5 for 4 s) or no fix 15 s (10 s); resume: 2 fixes ≥2·v_stop or away ≥ clamp(1.5A,15,50) | Apple/Garmin-like | Thresholds sensible; **pause not back-dated** (ALG-06) |
| 32 | Laps | `workout_events.cpp:88-101` | lap at unit; time interpolated (Δt·unit/Δd) | — | Correct; watchOS feeds GPS metres while showing HK distance (ALG-16) |
| 33 | Back at start | `workout_events.cpp:103-115`, `workout_events.hpp:91-93` | was ≥300 m away, ≥300 s moving, now ≤30 m | own | OK |
| 34 | Off route | `libs/wearable/route_follower.cpp:55-69,213-272`; matching `libs/routing/route.cpp:609-617` | on-route = projection inside a **square** of half-side max(T_type, A) (T 20/30/40/50 m foot/bike/transit/car); off after ≥10 s and ≥2 fixes with A≤50 and (moved ≥10 m or dist ≥2·thr); back on: ≤0.75·thr for 2 fixes; alerts at 0, 60, 150, 375 s… | OsmAnd, COROS, Ferrostar | Hysteresis good; tolerance too loose on foot with poor A (ALG-09) |
| 35 | Rejoin point | `route_follower.cpp:187-211` | argmin over route ahead (≥ passed−300 m) of dist + 0.1·skipped | OsmAnd | Fine |
| 36 | Wrong way | `route_follower.cpp:370-398` | course vs segment bearing >135° for 3 fixes and ≥20 m | MapLibre/OsmAnd/Navit | Fine |
| 37 | Turn notices | `route_follower.cpp:28-43,116-148,324-334` | lead = clamp(10·v, 30..50 foot / 40..250 veh); early = clamp(35·v, 200, 2000)+lead; skip early if <170 m; v = route's d/t to the turn | Valhalla | Matches Valhalla timings |
| 38 | Arrival | `route_follower.cpp:20-27,307-314` | finished if on route & <20 m left, or ≤25 m straight-line from end (loops only after 50 %) | Ferrostar | Good |
| 39 | Spoken distance | `libs/wearable/voice_notices.cpp:15-35` | nearest of the phone's spoken distances | phone | Rounds up sometimes (ALG-23) |
| 40 | Route-ahead POIs | `route_ahead.cpp:122-195`, `route_ahead.hpp:61-63` | features within 80 m of the route, deduped by ID (first pass) and by same kind within 50 m | Garmin Up Ahead | Loses the return leg of out-and-backs; reads 4× area (ALG-15) |
| 41 | Map matching (track composition) | `libs/wearable/map_matching.cpp:34-181`, `map_matching.hpp:26-35` | Viterbi; emission ½(d/σ)², σ 4.07; same road \|along−straight\|/β, β 3; road change 5; off-road = emission(50 m)=75.5 | Newson–Krumm 2009, Meili | Formulas match; off-road practically never chosen, σ too tight for a wrist (ALG-14) |
| 42 | Round trips | `libs/wearable/route_generator.cpp:93-120,212-304` | square in a circle through the start, R = L/(detour·4√2), detour 1.3/1.25 then re-estimated; 6 bearings (or ±40°)×2 tries; penalty 2·\|ΔL\|/L + 0.5·gradeDist + 1.5·repeated; variants dropped if >50 % of a 40-point outline within 75 m of a better one | GraphHopper/Garmin idea | Works; grade only ranks, does not steer (ALG-13) |
| 43 | Position glide | `iphone/Watch/WatchApp/MapModel.swift:102-104,1058-1097`; `android/wear/.../map/MapModel.kt` (stepShown) | exponential approach, share 1−e^(−dt/τ), τ 0.3 s position, 0.12 s heading; shortest-arc angles | own | Correct wrap; lag-only, no prediction (ALG-22) |
| 44 | Course for arrow/wrong way | `MapModel.swift:1120-1143`, `android/wear/.../map/Motion.kt:17-73`, core `route_follower.cpp:150-167` | GPS course if v≥0.7; else bearing from an anchor ≥max(10 m, A) away (kept 20 s); else compass | own | No hysteresis at 0.7 m/s (ALG-10) |
| 45 | Compass, look beam | iOS `CLHeading` with headingFilter 5°; Wear rotation vector → `getOrientation` (`MapModel.kt:669`) + declination; beam half-width clamp(heading acc, 20°, 50°) | own | Deadband only; Wear has no axis remap (ALG-11) |
| 46 | Auto-zoom | `MapModel.swift:1390-1397`, Wear same | z = 17 − log2(max(v,2.5)/2.5) ∈ [14,17], 0.25 steps | own | Fine |
| 47 | Power plan | `libs/wearable/power_policy.cpp:12-78` | filter 5 m precise, 10 low-power/hot/browse, 20 saving or stationary; compass only if visible & map & !saving | own | Thresholds OK; Wear OS maps Browse and Precise to the same GPS request (ALG-25) |
| 48 | Stationary detector | `power_policy.cpp:80-127`, `power_policy.hpp:103-107` | still (motion) ≥60 s and within max(20 m, A) of anchor ≥60 s; leave beyond max(50 m, A) or on motion | own | Sound |
| 49 | Reroute pacing | `Navigator.swift:53-54,1195-1205`; Wear `Guide.kt:217-250` (agent) | waits 10/30/60/120 s by failures; +50 m moved after a failure; never gives up | Ferrostar/OsmAnd | Same values on both, duplicated; loop after "successful" rebuilds (ALG-21) |
| 50 | Cadence | `WorkoutSummary.swift:605-608`, Wear `WorkoutSummary.kt:34-38` | steps/(moving s/60), if >60 s | — | OK; steps count during pauses while time does not (inferred, minor) |

## 2. Findings

Ordered by severity. Each one: evidence, why it matters, fix, confidence.

### ALG-01 · P1 · Altitude: no barometer, sources mixed, mixed height datums on Wear OS
- Evidence (verified):
  - `iphone/Watch/WatchApp/Navigator.swift:984-991`: `location.verticalAccuracy <= maxVerticalAccuracy { location.altitude } else { passedMeters.flatMap { routeAltitude(at: $0) } }`.
  - `android/wear/.../route/Workout.kt:244-245`: `knowsAltitude` is `hasAltitude && verticalAccuracyMeters <= 20`. Nothing on either platform reads CMAltimeter, the pressure sensor or Health Services ELEVATION_GAIN/ABSOLUTE_ELEVATION (agents grepped both trees). The comment at `android/wear/.../ui/WorkoutCharts.kt:117` says "barometer"; no code reads one.
- Why:
  1. GPS vertical noise (σ 5–15 m at vAcc ≤ 20) against a 5 m dead band (`workout_analysis.hpp:45`, tuned for smooth DEM) overcounts live and summary ascent and descent heavily.
  2. Each switch between GPS and DEM within one series adds a step, counted as climb.
  3. On Wear OS `Location.getAltitude()` is above the WGS84 ellipsoid while DEM heights are above sea level. Each switch adds a geoid-undulation step (−106…+85 m; about +45 m in Central Europe), and the Altitude field is off by that amount. iOS `CLLocation.altitude` is already above sea level, so this part is Wear-only.
  4. These numbers also feed the ACSM grade term (`workout_energy.cpp:89`), Terrain, and the altitude chart.
- Fix:
  - One source per workout. Barometer for relative change: iOS `CMAltimeter.startRelativeAltitudeUpdates`, plus `startAbsoluteAltitudeUpdates` (watchOS 8+) for the absolute value. Wear: Health Services `ABSOLUTE_ELEVATION`/`ELEVATION_GAIN`, or `Sensor.TYPE_PRESSURE` with `SensorManager.getAltitude`.
  - Anchor the barometric offset once to DEM or GPS MSL (Wear: `Location.getMslAltitudeMeters()` API 34+, or `AltitudeConverter`).
  - Barometric series: dead band 2–3 m, or a 10–20 s moving median before a 3 m band. GPS-only series: a 10–15 m band after smoothing.
  - Never splice GPS and DEM. If DEM is the fallback, use DEM for the whole workout, or offset-align at the switch.
  - Make the threshold a parameter of `GetClimbs` by source.
- Confidence: high (code read). The size of the overcount is inferred.

### ALG-02 · P1 · Distance: Wear OS sums raw GPS with no jitter gate, and adds metres while paused; it is not the same number as watchOS
- Evidence:
  - Verified: `libs/wearable/workout_route.cpp:60-63` adds every reachable step (`m_distanceMeters += m_lastAddedMeters`), with no minimum move against A.
  - Agent: `android/wear/.../route/Workout.kt:122-132` calls `way.add` unconditionally; only laps are skipped when paused (line 129 verified: `if (!isPaused) events.progress(...)`).
  - Verified: Health Services is started with `isGpsEnabled = false` and no DISTANCE (`WorkoutSensors.kt:124-141`). watchOS shows HK distance (`Navigator.swift:685-687`), which is Apple's GPS + pedometer fusion.
- Why:
  - Summing 1 Hz fixes adds the noise's zigzag. Standing in GPS mode Maximum (filter 0 m, `power_policy.cpp:36-41`, no rest detector) grows distance without bound.
  - Distance gained during a pause, divided by frozen moving time, creates fake peaks in max speed, best pace, splits and the speed chart.
  - The same walk shows different km on the two watches.
- Fix, in `WorkoutRouteFilter`:
  - Add a step only when the displacement from the last counted fix is ≥ max(3 m, 0.5·A), or when the Doppler speed is ≥ 0.5 m/s. Accumulate from that anchor so slow walking is not lost.
  - Give `Add` a `paused` flag: track points are kept but no distance is added.
  - For parity on watchOS, also use the core filter's figure when HK distance is missing for part of the workout (see ALG-16).
  - Optionally ask Health Services for DISTANCE where `isGpsEnabled = true` is acceptable for battery; measure first.
- Confidence: high.

### ALG-03 · P1 · Energy is "active" on watchOS and "total" on Wear OS
- Evidence (verified):
  - `WorkoutSensors.kt:162`: `kcal = metrics.getData(DataType.CALORIES_TOTAL)?.total`.
  - watchOS: HK `activeEnergyBurned` (`WorkoutSession.swift:288-289`, agent).
  - `docs/WEARABLES_FEATURES.md:721` admits that "the calories are with those at rest".
  - Core `WorkoutEnergy` subtracts 1 MET (`workout_energy.cpp:31,94`) and is not used on Wear OS at all.
- Why: for the same workout Wear OS shows about +1 kcal·kg⁻¹·h⁻¹ more (+140 kcal for 70 kg over 2 h). Same field name, different quantity.
- Fix, either:
  - subtract a resting rate on Wear OS (Mifflin–St Jeor needs age/sex/weight, which Wear OS does not have; the simplest is 1 kcal/kg/h with a user weight setting); or
  - label the Wear OS field "Total calories" and keep the iOS one "Active".
  The label change is cheaper and honest.
- Confidence: high on the mismatch. That `CALORIES_TOTAL` includes basal burn comes from my knowledge of the Health Services docs (medium-high).

### ALG-04 · P1 (parity/product) · Max heart rate "Auto" means Tanaka on watchOS and "zones off" on Wear OS
- Evidence:
  - watchOS: `WorkoutSession.swift:45-52` (agent) uses the setting if > 0, else `GetMaxHeartRate(age)` from the HK birth date.
  - Wear OS: `android/wear/.../ui/MetricTiles.kt:145-149` (verified): `readings.heartRate?.takeIf { maximum > 0 }`. So with Auto = 0, the zone tile shows "–", the chart has no zone colours and the summary shows a hint.
  - The 2026-12-18 parity note in `docs/WEARABLES_STATUS.md` says "the maximum heart rate from 120 with Auto" was brought in line. The settings rows match; the behaviour does not.
- Fix: Wear OS asks for the birth year once (or reads it from Health Connect when allowed) and applies Tanaka. Until then label the option "Off", not "Auto".
- Also (agent, both platforms): history summaries recompute zones with the max HR at viewing time (`WorkoutSummary.swift:361`, `SummaryScreens.kt:107-108`). Store the max HR used with the workout.
- Confidence: high.

### ALG-05 · P1 · ETA, arrival and the sunset warning ignore rests; the warning has no margin and skips the approach
- Evidence:
  - Verified: `libs/wearable/guidance.cpp:78-87` learns pace only while moving (`speed >= kMovingSpeed` 0.3 m/s) and returns `m_pace->GetSeconds(passed, total)`, which is pure moving time. Arrival = now + that (agent: `NavigationViews.swift:1294-1297`, `MetricTiles.kt:160-170`).
  - Verified: `daylight.cpp:51-57` compares arrival > sunset with no margin.
  - Verified: `Navigator.swift:692-695` sets `phase = .navigating` before `checkDaylight(force: true)`. Then `left = timeSeconds + (phase == .preview ? approachTimeSeconds : 0)` (`:906`) drops the approach at the start check.
  - Agent: Wear OS skips the daylight check for the whole approach (`Guide.kt:202-204`).
- Why:
  - Naismith-family and personal estimates are minimum times without stops. Real hikes add 10–25 % of stops, so the arrival and the "finish after sunset" warning are late exactly when they matter (long hikes).
  - The paused time is already known (auto-pause), but nothing learns from it.
- Fix:
  1. Learn a stop ratio ρ = paused/moving per activity type in `PersonalPace`, with a prior of about 0.1 for foot; arrival = now + ETA·(1+ρ).
  2. In `GetArrivalLight`, warn when arrival > sunset − margin (for example 30 min on foot), or keep the classes and add the margin.
  3. Compute the check after the phase change and include the approach time on both platforms.
  4. Label the remaining-time field "moving time" or show both.
- Confidence: high (code); the rest share is from the literature (inferred).

### ALG-06 · P1 · Auto-pause starts late (8–15 s per stop counted as moving); resume metres are counted without time
- Evidence:
  - Verified: `workout_events.cpp:49-57` returns `Paused` at the fix where `t − m_slowSince ≥ m_stopSeconds`, without the time the slowness began. watchOS pauses at the decision time (`Navigator.swift:620,632`, agent).
  - Verified: Wear OS `WorkoutEvents.kt:136` uses `min(now, lastPositionAt + SILENT_MS)` with `SILENT_MS = 15_000` hard-coded, although the core's silent limit for a bicycle is 10 s (`workout_events.cpp:16`).
  - Resume fires after the user has already moved up to clamp(1.5A, 15, 50) m (`:62`). Those metres are added (ALG-02) while their time was paused.
- Why:
  - A city walk with 20 stops gains 160–300 s of fake moving time, so average pace is too slow.
  - Each resume adds a fast pace spike.
  - The Wear OS bicycle pause is back-dated by the wrong amount.
- Fix:
  - Have `AutoPause::Update/Tick` return the event with its effective time: pause at `m_slowSince` (or `m_lastTime` of the last fast fix); resume at the time of the first fast fix.
  - Platforms use that time instead of their own guesses; delete `SILENT_MS` in Kotlin.
- Confidence: high.

### ALG-07 · P1 · Current speed/pace: stale on stops, missing at car speeds, refreshed only by samples
- Evidence:
  - Verified: `Navigator.swift:974-979`: `guard samples.count != liveSamplesCount`; `let recent = samples.suffix(20)`.
  - Verified: the recorder samples every ≥5 s **or** ≥25 m (`WorkoutSummary.swift:317-324`). Above 25/30·20 ≈ 16.7 m/s the 20 samples span < 30 s, so `GetCurrentSpeed` returns none: the car's speed field shows "–".
  - Agent: Wear OS updates `values.speed` only when the Recorder accepts a sample (`Workout.kt:134-147`). When fixes stop (standing with a 5–20 m distance filter, a rest drop), both platforms keep showing the last moving pace forever.
  - Verified: `workout_metrics.cpp:185-190` has no notion of "now".
- Why: the most-looked-at field is wrong at every stop and absent in a car.
- Fix:
  - Keep a time-indexed ring buffer of (t, d) in the core and evaluate at `now` on the 1 s tick. If no displacement within the window, v → 0, so pace shows "–".
  - Better: use the GPS Doppler speed (`CLLocation.speed`, `Location.getSpeed()`), which is far less noisy than differencing positions, smoothed by an EMA with τ ≈ 5–10 s on foot and 3 s on wheels.
  - Fall back to the 30 s difference only without Doppler. Size the window by time, not by sample count.
- Confidence: high.

### ALG-08 · P2 · Four ascent algorithms disagree on one screen
- Evidence:
  - Verified: route total, 5 m dead band on all DEM samples (`elevation_profile.cpp:48-57`).
  - Verified: remaining ascent, the same dead band re-implemented in Swift (`Navigator.swift:1210-1228`) and Kotlin (`Route.kt:73-85`), on the **120-point chart**, starting at the first chart point after "passed".
  - Verified: ascent to a point ahead, raw Σmax(Δh,0) (`route_ahead.cpp:239-242`).
  - Agent: chart A–B on watchOS, raw (`NavigationViews.swift:905-919`).
  - Agent: summary fallback `ascent − remainingAscent` (`Navigator.swift:798-800`, `Navigator.kt:243`).
- Why:
  - At 0 m done, remaining ascent ≠ total on long routes (the 120-point chart smooths small climbs out), so the fallback "ascent done" is > 0 before any step.
  - The sum of the ahead-point ascents can exceed the route total.
  - Logic is duplicated across languages, against the project's core-first rule.
- Fix: in `ElevationProfile`, compute once at full resolution a cumulative filtered ascent array `cumAscent[i]`. Expose `GetAscentBetween(from, to) = cum(to) − cum(from)` with interpolation, and `ascentLeft = total − cum(passed)`. Delete the Swift and Kotlin copies and the raw sums.
- Confidence: high.

### ALG-09 · P2 · On foot, "on route" tolerance grows with bad accuracy, up to about 71 m
- Evidence:
  - Verified: `libs/routing/route.cpp:614-616`: `mercator::MetersToXY(lon, lat, std::max(m_matchingThresholdM, info.m_horizontalAccuracy))`. That is a square rect, so the corners reach √2·r.
  - Verified: `route_follower.cpp:60` accepts fixes up to A = 50 m for the off-route logic.
  - Verified: the pedestrian threshold is 20 m (`libs/routing/routing_settings.cpp:17`).
- Why: on a wrist, A of 25–50 m is common under trees and in valleys. A parallel trail 40 m away (a classic wrong fork) is then never "off route", while the on-route test is correct in open sky.
- Fix, in `RouteFollower`:
  - Use a circular distance to the matched projection.
  - For on-foot types, cap the threshold at min(max(20, A), 30) m.
  - With A > 30 m, decide nothing (keep the state) rather than "on route".
  - Upstream `Route::MoveIterator` is shared phone code: change it only in the watch path.
- Confidence: medium-high. Behaviour on real wrists needs field logs.

### ALG-10 · P2 · Course ↔ compass switch at exactly 0.7 m/s, no hysteresis (both platforms and the core)
- Evidence (verified): `iphone/Watch/WatchApp/MapModel.swift:96,1135`; `android/wear/.../map/Motion.kt:19,51,67`; `route_follower.cpp:79,152`.
- Why: a steep uphill walker at 0.5–0.9 m/s flips between GPS course and compass every fix. The arrow, heading-up map and wrong-way course jitter.
- Fix: enter course mode at ≥1.0 m/s and leave it at <0.5 m/s, holding ≥3 s. Put it in the core (one `CourseSource` helper) so both platforms share it.
- Confidence: high.

### ALG-11 · P2 · Compass and look beam: deadband instead of filtering; Wear OS orientation not remapped
- Evidence:
  - `power_policy.cpp:22`: a 5° heading filter.
  - Glide τ 0.12 s (`MapModel.swift:103`).
  - Wear: `SensorManager.getOrientation` without `remapCoordinateSystem` (`MapModel.kt:669`); azimuth + declination (agent).
- Why:
  - A 5° deadband plus a 0.12 s glide gives stair steps, not smoothing.
  - On Wear, the azimuth from `getOrientation` becomes unstable as the screen tilts toward vertical (pitch → 90°, gimbal), which is common when reading a watch.
- Fix:
  - A circular EMA on (sin, cos), τ ≈ 0.3–0.5 s, before a 2–3° deadband for redraws.
  - On Wear, remap axes for the typical reading posture, or derive the heading as the projection of the device's −Z/Y axis onto the horizontal plane.
- Confidence: medium (Wear tilt behaviour inferred, not tested).

### ALG-12 · P2 · Ride difficulty: the British Cycling score saturates for normal rides
- Evidence (verified): `elevation_profile.cpp:203-206` S = km·climb_km, bands `{100, 200, 300, 450}` (`:154`). The test in `libs/wearable/wearable_tests/elevation_profile_tests.cpp:154-161` grades 37.3 km with 1170 m as grade 1. `docs/WEARABLES_STATUS.md:71` acknowledges it.
- Why:
  - Any ride under about 60 km is "Easy" whatever the climb, so the round-trip difficulty does nothing by bicycle.
  - The score is quadratic in scale: 2× length and 2× climb gives 4× the score.
  - No primary document is linked (`docs/WEARABLES_REFERENCES.md:96` names "2013" only); I could not verify the bands.
- Fix: replace it with an effort-distance scale.
  - E = L_km + k·gain_m/100: k ≈ 1 on foot (the Swiss Alpine Club "Leistungskilometer", widely used for hiking time), k ≈ 0.5–1 for cycling. Calibrate k on the router's own time: E ∝ router seconds on flat.
  - Bands chosen so that 20/40/70/110 km-effort separate easy…very hard rides.
  - Alternatively, two axes: length class × climbing density (m/km: <5, 5–10, 10–15, 15–20, >20), the max of the two.
  - Keep NPS for hikes (verified correct) or move both to E for one consistent scale.
- Confidence: high (behaviour). The new bands need calibration (inferred).

### ALG-13 · P2 · Round trips: grade only ranks the results; the loop's ascent differs from its chart; grade can outweigh length
- Evidence (verified):
  - `route_generator.cpp:236-243`: the radius depends on length only; the bearings are fixed (6 or ±40°).
  - `:259`: `MakeElevationProfile(*route, kProfilePoints)` has no bridges/tunnels argument, while the shown chart uses one (`MWMWatchRouter.mm:819`, `android/wear/.../cpp/.../WearRouter.cpp:509`).
  - `:103`: penalty = 2·lenErr + 0.5·gradeDist + 1.5·repeated, where gradeDist is in band widths (50 NPS, 100 BC).
- Why:
  - On flat ground the grade slider changes nothing.
  - When a harder grade is unreachable, 0.5·gradeDist (often 1–2) outweighs 2·lenErr (≤0.5 by `kMaxLengthError`), so the longest allowed loop wins. The user asks for 10 km and gets 12.5 km.
  - The ascent in the list ≠ the ascent on the chart after opening a loop.
- Fix:
  - Pass `GetBridgesAndTunnels(*route)`.
  - Cap the grade term, for example min(gradeDist, 1)·0.5, or rank by length first within ±10 %.
  - To steer: sample DEM relief along each candidate bearing (cheap: the terrain tiles are already there) and order the bearings by relief that matches the grade asked; add a third try only when grade is set.
- Confidence: high.

### ALG-14 · P2 · Map matching: off-road state almost never chosen; σ fits a car GPS
- Evidence (verified):
  - `map_matching.cpp:41`: `kOffRoadCost = EmissionCost(kSearchRadiusMeters)` = ½·(50/4.07)² ≈ 75.5, which equals a road candidate at 50 m.
  - `map_matching.hpp:26`: σ 4.07 m is Newson–Krumm's figure for vehicle GPS.
- Why: a hike along an unmapped path 30–45 m from a road is attributed to the road (surface and way type wrong in the composition). With a wrist's noise of about 8–15 m, σ 4.07 over-penalises the true road against a nearer parallel one.
- Fix:
  - Off-road emission at about 3σ plus a small constant: off-road wins when the nearest road is > ~25 m and the transitions agree.
  - σ from the track's median horizontal accuracy (clamp 5–15 m) if stored, else about 8 m for wrists.
  - Keep β = 3 (Meili).
- Confidence: medium-high.

### ALG-15 · P2 · Route ahead: out-and-back loses the return leg; marks and stops projected inconsistently; 4× query area
- Evidence (verified):
  - `route_ahead.cpp:145`: `found.contains(feature.GetID())` returns. The first chunk wins (documented "first where the route passes it", `route_ahead.hpp:65`).
  - Marks and stops are projected on the whole route (`:168,175`), so they take the nearest pass, not the first.
  - `:142`: `RectByCenterXYAndSizeInMeters(route[i], 2 * kCorridorMeters)`. The size argument is already a half-size (`libs/geometry/mercator.cpp:13-27`), so the rect is ±160 m for an 80 m corridor.
- Why:
  - On an out-and-back or figure-8 route, the spring passed on the way out is missing on the way back.
  - A stop on a loop's shared section can sort before earlier items.
  - Reads 4× the features needed on every route.
- Fix:
  - Keep one entry per (feature, pass): project per chunk and dedupe by ID only within kSamePlaceMeters along the route.
  - Use the same per-chunk projection for marks and stops.
  - Pass `kCorridorMeters`.
- Confidence: high.

### ALG-16 · P2 · watchOS distance and sample bookkeeping (several small bugs)
- Verified: `Navigator.swift:732` `record(lastLocation, force: true)` runs before `workout.start` (`:735`) resets `metrics` (`WorkoutSession.swift:108`), and `stop()` (`:206`) never resets them. The first sample of every workout after the first one in an app run carries the previous workout's HK distance and HR. The effect is a negative current speed in the first ~30 s; energy and splits are mostly clamped. Fix: reset `metrics` in `stop()`, or record after `start`.
- Agent: `traveledDistance` switches from GPS to HK once HK reports (`:685-687`), and drops if Health is granted mid-workout (`WorkoutSession.swift:149` starts from `Date()`), so the samples' distance is not monotonic. Fix: once HK delivers, keep `max(HK, GPS-at-switch + HK-since-switch)`, or use one source per workout.
- Agent: laps use GPS `traveledMeters` while distance and splits use HK (`Navigator.swift:636,668`). Fix: one source.
- Agent: the summary distance when reached = `max(traveledMeters, startDistance)` (`:804-805`) inflates after shortcuts or a mid-route start. Wear OS has the same pattern when `way.meters == 0` (`Workout.kt:157`, `Navigator.kt:236`).
- Agent: stale `lastLocation` seeds the start on both platforms (no age/accuracy check; `Navigator.swift:722`, `Workout.kt:241`), adding a chord on the first fresh fix. Fix: require age < 10 s and A ≤ 30 m.
- Agent: `NavigationViews.swift:268-269` shows wall-clock elapsed on the map panel, moving time elsewhere.
- Confidence: high for the first item (verified); medium-high for the rest.

### ALG-17 · P2 · Personal pace: sound core, a few edges
- Good (verified): a Bayesian-like shrinkage (prior 600 s overall, 300 s per band), robust gates (Δt ≤ 60 s, v ≤ 30 m/s, ratio 0.25–4), 4 h forgetting, standing excluded (`personal_pace.cpp:51-68,95-135`).
- Edges:
  1. One table per vehicle mixes city walks and loaded hikes. Consider separate tables for track/trail hikes against walks, or weight by recency only.
  2. Grades come from an integer-rounded resampled profile over ±50 m (`personal_pace.cpp:43-46`, `elevation_profile.cpp:83`), so ±1 m rounding gives ±2 % grade at the ±3 % band edge. Interpolate from the unrounded DEM samples.
  3. Turn notice timing uses the router's speed (`route_follower.cpp:326-328`), not the personal factor. A slow walker (factor 1.5) gets the early notice about 1.5× too early in time. This is minor because the distances clamp.
  4. Setup is O(N_points·N_segments): `GetTimeAt` is a linear scan per profile point (`MWMWatchRouter.mm:539`, `WearRouter.cpp:456+`). Use one merged pass.
  5. Source "Medicina 2025" (`personal_pace.hpp:15`) is not in `docs/WEARABLES_REFERENCES.md`.
- Confidence: high.

### ALG-18 · P3 · Energy fallback models (rarely used, but documented as the method)
- Evidence (verified): `workout_energy.cpp:19-20,40-43,47-64`.
- Issues:
  - ACSM downhill is clamped to level, which overestimates. The real minimum cost is near −10 % (Minetti 2002).
  - 100–134 m/min uses the walking equation, which roughly halves the horizontal term for joggers.
  - Cycling METs by speed ignore grade: a 10 % climb at 8 km/h gets 4 MET, which is far too low.
  - Segment speed and grade come from 5 s/25 m samples with noisy altitude (ALG-01).
- Fix: on foot, Pandolf with the Santee downhill correction, or Minetti's polynomial C(g)·W·d. Cycling, a power model P = v·(m·g·(Crr + g) + ½ρCdA·v²)/η_drive, kcal = P·t/(0.24·4184). The fallback runs only when HK active energy is missing but weight is readable, so this is low priority. Delete the code if it stays unused on Wear OS.
- Confidence: high on the facts; priority is a judgement.

### ALG-19 · P2 · Samples exist only when GPS fixes arrive; history differs from the arrival screen
- Agent (both platforms):
  - Recorder samples are added from the location path only, so HR, zones and HR charts have holes during rests, with a distance filter while standing, or in tunnels.
  - History is thinned to 600 samples (`WorkoutSummary.swift:124-128`) while the arrival screen used the full ≤2000, so max speed, splits and zones change between the two views.
  - Unit and max HR are applied at viewing time.
- Fix: a 5 s timer also adds samples (distance unchanged). Compute and store the analysis (zones, splits, max speed, terrain, max HR used) at save time; thin only for charts.
- Confidence: medium-high.

### ALG-20 · P2 · Reroute policy duplicated in Swift and Kotlin; no backoff after a "successful" rebuild
- Evidence: `Navigator.swift:53-54,1195-1205,1281-1284` (verified) and `Guide.kt:217-250` (agent) use the same 10/30/60/120 s and 50 m. `docs/WEARABLES_STATUS.md` ("The rebuild policy is in Swift") already asks to move it to the core.
- Why: off-road (a meadow, a missing path) every rebuild "succeeds" from the nearest road. Failures reset to 0, and the user is still off route 10 s later, so it rebuilds every 10–20 s, which costs CPU and battery and repeats the alerts.
- Fix: a core `ReroutePolicy` with exponential backoff on any rebuild that leaves the user off route within N s, and the 50 m gate also after successes.
- Confidence: high.

### ALG-21 · P2 · Pause time and laps differences between platforms (small)
- Agent:
  - Wear OS hand laps exist only when auto laps are on (the JNI creates `Laps` only if lapMeters > 0); watchOS saves only manual laps to the summary.
  - Wear OS round-trip length is stored as a bare integer and reinterpreted when units change (10 km becomes 10 mi).
- Fix: align; store the length in metres.
- Confidence: medium.

### ALG-22 · P3 · Position glide is a lag filter, not a predictor
- Evidence: `MapModel.swift:102,1058-1090` (τ 0.3 s, exponential approach to the last fix); Wear the same (agent).
- Why: at 1 fix/s the dot stops and jumps; it always trails the truth by about τ. The route snap uses an offset from the previous fix (agent: `MapModel.swift:952-957`, `MapModel.kt:310-317,452`), so the arrow can twitch at each new fix.
- Fix: constant-velocity dead reckoning between fixes along the snapped route (as Google Maps, Ferrostar and Mapbox do), capped at 2 s. A 2-state Kalman filter (along-route s, v) when snapped. Keep the current wrap-safe angle math.
- Confidence: medium (UX judgement).

### ALG-23 · P3 · Spoken distance rounds to the nearest value, sometimes up
- Evidence (verified): `voice_notices.cpp:15-35` takes the nearest value from the phone's list. At 260 m it says "300 m"; the early notice fires at ≥230 m.
- Fix: floor to the largest spoken value ≤ the distance (as the phone's sound notifications do, to be confirmed in `libs/routing/turns_sound*.cpp`).
- Confidence: medium.

### ALG-24 · P3 · Cost hot spots in the per-fix path
- Off route: `GetDistanceToRoute` and `GetRejoinPoint` do O(N) haversines per fix (`route_follower.cpp:169-211`). That is ~20–50k for a long car route, each second. Fix: search a window around the last iterator first, and use a cheap equirectangular metric for the argmin.
- Kotlin `ascentLeft` runs per recomposition, and Swift energy is recomputed every tick (agent).
- Confidence: high on complexity; the real cost was not measured.

### ALG-25 · P2 · Wear OS power: "Browse" and "Precise" become the same GPS request
- Evidence (agent): `MapModel.updateLocation` (`MapModel.kt:701-716`) maps every non-coarse plan to `PRIORITY_HIGH_ACCURACY` at 1000 ms; only `minUpdateDistance` differs. Nothing listens for power-save or thermal changes.
- Why: the core's power levels (`power_policy.cpp:48-62`) save nothing on Wear OS GPS. A distance filter does not turn the GPS engine off.
- Fix: Browse → `PRIORITY_BALANCED_POWER_ACCURACY` with a 2–5 s interval; Saving → interval 3–5 s plus `setMaxUpdateDelayMillis` batching with the wrist down; register `ACTION_POWER_SAVE_MODE_CHANGED` and `addThermalStatusListener`. Battery details belong to the power reviewer; listed here because the thresholds are ours.
- Confidence: medium-high.

### ALG-26 · P3 · Daylight edge cases
- Evidence (verified):
  - `daylight.cpp:29-30`: no warning if it is not day at the finish now. A 05:00 alpine start arriving after the next sunset gets no warning; a long east–west car trip can see "night" at the finish while the start is in daylight.
  - Polar day/night return none (correct).
- Fix: evaluate at max(now, next sunrise at the finish) when the start is at night; and/or use the arrival's local day.
- Confidence: high on the behaviour; low product impact.

### ALG-27 · P3 · Chart resampling drops peaks
- Evidence (verified): `elevation_profile.cpp:70-84` point-samples by lerp at even distances. With 120 points on a 100 km route (~840 m apart), a summit between two points is shaved, and the chart's maximum < `m_maxAltitude` shown in the header.
- Fix: min/max-preserving decimation (keep the extreme sample within each bucket, as the phone's charts do), or largest-triangle-three-buckets.
- Confidence: high.

### ALG-28 · P3 · Labels and references
- "Elapsed time" shows moving time on both platforms (agent). Name it "Moving time", or show both, as Apple's Workout distinguishes them.
- `docs/WEARABLES_REFERENCES.md` lacks:
  - Tobler 1993 (cited in code),
  - Edwards 1993 (cited in `workout_analysis.hpp:22`),
  - the "Medicina 2025" pacing study,
  - the primary British Cycling document,
  - a URL for the NPS formula.
  Add them, so formulas can be audited.
- Confidence: high.

## 3. Platform mismatches (same metric, different numbers)

| Metric | watchOS | Wear OS | Finding |
|---|---|---|---|
| Distance | HK fused (GPS + pedometer); GPS filter fallback | raw GPS sum, counted while paused | ALG-02 |
| Energy | HK active | HS total (incl. resting) | ALG-03 |
| Max HR "Auto" | Tanaka from HK age | zones off | ALG-04 |
| Altitude datum | MSL (`CLLocation.altitude`) mixed with DEM | WGS84 ellipsoid mixed with DEM | ALG-01 |
| Pause start | decision time | decision time capped at last fix + 15 s (bike too) | ALG-06 |
| Current speed missing | above ~17 m/s (suffix(20)) | not capped by count (agent) | ALG-07 |
| Laps | only manual laps saved; GPS metres | hand laps need auto laps | ALG-16/21 |
| Remaining ascent | Swift copy | Kotlin copy (same algorithm) | ALG-08 |
| Daylight on approach | start check drops the approach | approach skipped | ALG-05 |
| Health workout type | hike → `.hiking`, car/transit → `.other` (credits HK active energy while driving, agent) | WALKING for hikes on HS, HIKING only for Health Connect (agent) | minor, calorie models differ |

## 4. Good, do not "fix"

- Off-route state machine (`route_follower.cpp:213-272`):
  - time and positions and "moved" gating (no alerts while drifting standing still);
  - inaccurate fixes ignored;
  - back-on hysteresis at 0.75·thr over 2 fixes;
  - OsmAnd-like 60 s ×2.5 repeat that resets only after a minute back on route.
  Well designed; keep it. Only the tolerance (ALG-09) needs tuning.
- Rejoin point with the skip weight and the 300 m look-back (`:187-211`): handles loops and out-and-backs.
- Arrival by straight line and the loop guard at 50 % (`:307-314`); stops passed from any side (`:289-300`).
- Turn notice timing on the route's planned speed, not the GPS speed (`:324-328`): it avoids zero speed at stops. The Valhalla constants are matched exactly.
- Wrong way: 135°, 3 fixes, ≥20 m, course from the GPS or a 10 m anchor (`:150-167,370-398`).
- `PersonalPace` estimator design: shrinkage priors, gates, forgetting, clamping (ALG-17 lists only edges).
- `WorkoutRouteFilter` jump logic with 3 confirmations and no added jump distance (`workout_route.cpp:69-77`). Add the jitter gate (ALG-02); keep the rest.
- Splits with interpolated boundary times and HR time-weighting; max speed over full windows only (`workout_analysis.cpp:73-154`).
- Keytel, ACSM and Compendium coefficients and the 1-MET subtraction, all verified exact.
- NPS rating and classes; the Tobler slope colours; the router's Tobler ETA ratio (upstream).
- Elevation over bridges and tunnels straight between ends (`elevation_profile.cpp:113-116`). Just pass it everywhere (ALG-13).
- HMM emission and transition forms (Newson–Krumm / Meili, `map_matching.cpp:34-41,131-136`). Only retune the constants (ALG-14).
- Angle wrap handling (`((t−a+540) mod 360) − 180`) on both platforms; bearings in Mercator, which is conformal and therefore correct locally.
- Auto-pause thresholds (0.5 m/s for 8 s on foot, 1.5 m/s for 4 s by bike, resume on 2 fast fixes or 15–50 m) and the silent-GPS pause. Only the timestamps are wrong (ALG-06).
- Stationary detector with motion + 60 s + 20/50 m radii and the coarse GPS while stationary (`power_policy.cpp:80-127`).
- Round-trip geometry (a square through the start, detour re-estimated by secant) and the distinctness test by outline share (`route_generator.cpp:109-120,138-157,288-302`).

## 5. Open questions, each answerable with a targeted read

1. Does `routing::turns::sound` floor or round the spoken distance on the phone? Read `libs/routing/turns_sound_settings.cpp` and `turns_tts_text.cpp` (GetAllSoundedDist*) and the phone's `NotificationManager`. This settles ALG-23.
2. Does HK `HKLiveWorkoutBuilder` already provide barometric elevation (`HKMetadataKeyElevationAscended`) for `.hiking`, which could replace GPS altitude for free on watchOS? Check `iphone/Watch/WatchApp/WorkoutSession.swift` around the builder's `workoutEvents`/metadata handling.
3. Wear OS current speed: is anything capping the window by count, as Swift `suffix(20)` does? Read `android/wear/.../route/Recorder.kt:19-27` (`recent()` returns 20) together with `Workout.kt:134-147`. If yes, the car's speed field is also "–" on Wear OS (ALG-07).
4. Exact `CALORIES_TOTAL` semantics on the Health Services version in use: check `android/wear/build.gradle*` for the `androidx.health:health-services-client` version and its DataType docs (ALG-03).
5. The Wear OS heading at tilt: read `android/wear/.../map/MapModel.kt:660-690` and test whether `getOrientation[0]` is used without remap while the watch is held at about 45° (ALG-11).
6. Does the watchOS `WorkoutRouteFilter` fallback also receive fixes while paused? `Navigator.swift:1057-1063` (agent says yes). If yes, ALG-02's pause fix applies there too.
7. The British Cycling primary source: is there a published table with 100/200/300/450? If not, `elevation_profile.hpp:50` should not cite it as such (ALG-12).
8. Are routes with no heights (no terrain data) given a pace at all? `MWMWatchRouter.mm:528-548` creates the pace only if the profile is non-empty. Then ETA falls back to the router, silently. Decide whether a flat profile should still learn the overall factor.

## 6. Suggested order of work

1. ALG-07 (current speed refresh and Doppler speed), ALG-06 (pause timestamps from the core), ALG-02 (distance jitter gate and pause): core-only changes with tests in `workout_metrics_tests.cpp`, `workout_events_tests.cpp`, `workout_route_tests.cpp`; both platforms gain at once.
2. ALG-01 (barometer, one source, per-source threshold): platform sensor work plus a core `GetClimbs` parameter.
3. ALG-08 (one cumulative ascent in the core), then remove the Swift and Kotlin copies.
4. Parity labels and values: ALG-03, ALG-04, ALG-16.
5. ALG-05 (rest ratio, sunset margin, approach), ALG-12/13 (difficulty scale, round-trip steering), ALG-09/10/11 (matching tolerance, course hysteresis, compass filter).
6. The P3 items when nearby code is touched.
