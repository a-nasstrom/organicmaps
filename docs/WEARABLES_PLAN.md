# Wearables: workout and navigation plan

The next steps of the watch app, from a study (December 2026) of comparable watch apps (WorkOutDoors,
Footpath, Gaia GPS, AllTrails, komoot, Strava, Cartograph, WristTopo, Apple's Workout, Maps and
Compass, Garmin, Suunto, COROS, Wear OS apps) and their users' feedback:
first what makes users distrust watch navigation (noisy alerts, an "offline" that is not, small type,
workouts without their route in Health), then what no other Apple Watch app has (points and climbs
ahead, loops with variants). Each step is done and merged on its own, in this order unless a step
says otherwise. What the done steps left open and the decisions that hold for the next ones:
[WEARABLES_STATUS.md](WEARABLES_STATUS.md).

## Rules for every step

- **Core first.** The behavior lives in `libs/wearable` (C++), with its constants and their reasons,
  so the Wear OS app gets it through JNI as the watchOS app gets it through `WatchCoreApi`. The
  platform layers only show it and talk to the system (HealthKit, WidgetKit, App Intents on watchOS;
  Health Services, Tiles, Ongoing Activity on Wear OS).
- **Tests.** Every core change comes with unit tests in `libs/wearable/wearable_tests`; guidance over
  whole routes with `gps_simulator.*` and `guidance_simulation_tests.cpp`, with a real map variant
  behind `OMIM_ROUTE_MAP` where it matters. The platform part is checked in the watch simulator by the
  steps written in its feature spec, kept as a regression check.
- **Docs.** Each step adds or updates its section in [WEARABLES_FEATURES.md](WEARABLES_FEATURES.md):
  what the user sees, the rules and constants with their sources or "our choice", the core API, the
  watchOS layer, what Wear OS needs, the tests and the regression checks. `iphone/Watch/README.md`
  and `docs/WEARABLES.md` get the short user-facing and design lines.
- **References.** An idea, rule or formula taken from another project, product or paper gets an
  entry in [WEARABLES_REFERENCES.md](WEARABLES_REFERENCES.md) with the exact link.
- **Strings.** New user strings get the `apple-watch` tag and all watch languages; the Wear OS app
  will share the keys.
- **Shared OM code.** Kept small and isolated, as the fork's other seams (see `docs/WEARABLES.md`).
- **watchOS versions.** The app supports watchOS 10: APIs of later versions (Double Tap 11, Controls
  and RelevanceKit 26) behind `#available`, the feature absent before.

## Step 0. Feature specs of what exists

Write [WEARABLES_FEATURES.md](WEARABLES_FEATURES.md) with its template and the specs of the guidance
done so far, as the base the next steps extend and Wear OS reimplements: turn notices and their
timing, "then" turns, arrival and stops by distance, loops, wrong way ("turn around"), the arrow on
the route, rerouting and its backoff, the start direction by car, back to start, the compass button,
map marks. No code change; each spec points at its tests.

## Priority 1: trust

### Step 1. The workout's route in Health

- **User:** the way of every workout shows in Fitness, Health and the apps reading Health (Strava);
  with watchOS 26 the app's workouts can be suggested in the Smart Stack.
- **Core:** `WorkoutRouteFilter`: which positions go into the route (accuracy, jumps faster than
  travel, repeated positions), the same filter for the distance already counted in `Navigator`.
- **watchOS:** `HKWorkoutRouteBuilder` fed while recording, finished with the workout; the exact
  `HKWorkoutActivityType` per way of travel.
- **Wear OS:** the exercise route of Health Services / Health Connect.
- **Tests:** the filter on simulated walks with noise, jumps and dropouts.

### Step 2. Off-route alerts that can be trusted

- **User:** "off the route" only after a set distance for a set time (e.g. 20 m for 10 s, as COROS),
  repeated once a minute until back, can be turned off; when no route back is found, an arrow to the
  nearest point of the route ahead, not to its start; along tracks and trails no taps at mere bends.
- **Core:** `RouteFollower` gets the alert rule and the "point ahead to rejoin"; the bend hints of
  tracks get a threshold of what counts as a turn at a junction.
- **watchOS:** the alert's tap and banner, the arrow on the map, the setting.
- **Wear OS:** the same state, its own haptics.
- **Tests:** simulated walks along a path beside the route, a detour and back, a wrong turn; no alert
  on GPS drift, one alert per detour, the rejoin point ahead of the user.

### Step 3. Ready to go

- **User:** before the start, whether the maps of the whole route are on the watch (and which are
  missing, with Download); the edge of the downloaded maps drawn on the map; permissions explained
  before the system asks. (A legend of the taps was built and dropped: the user found it needless.)
- **Core:** the parts of a route or track outside the registered maps; the outline of the downloaded
  maps for the user layer.
- **watchOS:** the checks on the route overview, the explanation screens.
- **Tests:** a route across a map edge, a track partly off the maps.

### Step 4. Hands-free shortcuts

- **User:** the Action button (Ultra) starts a navigation or a workout, marks a place or starts back
  to start; Double Tap does the screen's main action (repeat the instruction, a lap); a Control for
  Control Center and the Smart Stack.
- **Core:** none; the spec lists the main action of each screen, shared with Wear OS buttons.
- **watchOS:** App Intents (`StartWorkoutIntent` for the Action button), `handGestureShortcut`
  (watchOS 11), `ControlWidget` (watchOS 26).
- **Wear OS:** hardware button mapping where the watch allows it.
- **Tests:** simulator checks per screen.

### Step 5. Metric screens by activity, large type

- **User:** 2–3 pages of large metrics with presets for walk, hike, run and ride; heart rate on the
  navigation screen; a field changed by a long press; a large type mode.
- **Core:** the metric catalog (what each field is, its formatting and units) and the presets per
  activity, so both apps show the same fields.
- **watchOS:** the pages and the field picker.
- **Tests:** presets, formatting in metric and imperial units.

## Priority 2: what other Apple Watch apps lack

### Step 6. Ahead

- **User:** a list of what is ahead on the route: stops, bookmarks near it, water, shelters, huts,
  peaks, the finish, each with distance, arrival time and climbing to it; a tap when one is near.
- **Core:** points within a corridor along the route from the map data and the user's marks,
  ordered along it, with distance, time by the route's speed, ascent from the profile.
- **Tests:** a synthetic route with points beside it and beyond the corridor; on a real map.

### Step 7. Personal time on the route

In place of the climbs, dropped at the user's choice (see Progress). From the study of Garmin's published
features: their arrival times are their weak point (Up Ahead by the average speed so far, PacePro too fast
uphill), and people differ more than the formulas do (one trail walked in 1.9 to 5.6 h; komoot about 26%
too long on hikes, a personal model without bias: Medicina 2025).

- **User:** the time to the finish, to each place in Ahead and after a reroute that fits the user's own
  pace on the way's grades, better as the walk or ride goes on and kept for the next one; no new screen.
- **Core:** the route's time as the sum over its stretches of length / (k · v(grade)): v by Tobler's
  hiking function on foot (Campbell et al. 2019's curves if their coefficients are obtained) and the
  router's speeds by bicycle; the grades from the terrain smoothed over 50–200 m, never from imported GPX
  heights; k learned from the moving time against the predicted one (stops left out), per grade band as
  ClimbPro's speed-by-grade table but for the whole route, drawn to one k while data is scarce, kept per
  kind of activity. Our choices are documented as such.
- **Tests:** a synthetic walker faster or slower than the model, uphill only, with stops; k converging and
  kept; the times of Ahead and the finish consistent; a real route against a recorded walk.
- **Then:** steps 9 (finish after sunset) and 14 (battery in sight) use this time.

### Step 8. Voice instructions

- **User:** spoken turns as the phone's, mute and repeat.
- **Core:** the phone's notification texts (`routing/turns_notification_manager`,
  `data/sound-strings`) from `RouteFollower`'s notices.
- **watchOS:** `AVSpeechSynthesizer`, audio session with headphones or the speaker.
- **Tests:** the texts of notices for languages and units.

### Step 9. Finish after sunset

- **User:** time to sunset in the metrics, a warning when the arrival is after sunset or dusk.
- **Core:** sunset by `base/sunrise_sunset`, the arrival by the route's remaining time and the pace so far.
- **Tests:** dates and latitudes, polar day and night, an arrival on the next day.

### Step 10. Which way at junctions

- **User:** chevrons along the route line showing its direction; banners that never block touches.
- **Core:** arrows along the route in `user_layer` for `cpu_render`.
- **Tests:** arrow spacing and direction in the projected frame.

### Step 11. Auto-pause, laps, short workouts

- **User:** auto-pause (off by default for hikes), laps by hand and by distance, workouts under about
  400 m offered to discard, the end offered back at the start.
- **Core:** the pause, lap and "back at start" detectors.
- **Tests:** simulated stops, traffic lights, a loop back to the start.

### Step 12. Loop variants

- **User:** 2–3 loops with their real length and climbing, and a general direction.
- **Core:** `route_generator` returns variants by direction.
- **Tests:** lengths within tolerance, distinct variants, a direction kept.

### Step 13. Complications and the Smart Stack

- **User:** start from the watch face; during navigation the next turn, the arrival or what is left;
  a widget relevant near the start of a saved route.
- **watchOS:** a WidgetKit extension, relevance (watchOS 10/11, POI categories in 26); in it also the
  Control Center control moved here from step 4 ("Record Track", "Back to start"): watch controls need the
  same extension.
- **Wear OS:** a Tile and complications.

### Step 14. Battery in sight

- **User:** the charge on the navigation screen, whether it lasts to the finish at the current drain,
  a low battery warning with the saving GPS mode offered.
- **Core:** the drain estimate and the forecast against the remaining time.
- **Tests:** steady and changing drains, charging, a long remaining time.

## Priority 3

### Step 15. The workout mirrored on the iPhone

`startMirroringToCompanionDevice` and a Live Activity on the phone.

### Step 16. Alongside another workout app

Guidance without our own workout session, for users of the Workout app or WorkOutDoors; an option.

### Step 17. Safety without a server

Check whether Check In works with our workouts and say so in the hints; the place of the last
cellular connection if it can be known reliably. No own live location sharing: it needs a server.

## Later: after the whole plan

### Step 18. Workout analysis

From an iPhone analysis app the user showed (December 2026), to study when steps 0–17 are done; each idea
gets its formula's source before it is built, and our own choices are marked.
- **The workout's page:** the route colored by speed, a replay of it with the speed, elevation, distance
  and heart rate at the moving point; perceived effort, duration, energy.
- **Pace and movement:** distance and moving time, average and best pace, average speed and that of the
  first half, the elevation difference; insights: the halves' paces and a negative split, VO2max from Health.
- **Splits and segments:** per kilometer (pace, heart rate), segments with time, pace, distance, average
  and maximum heart rate, cadence, power, ascent and descent; "analyze as work intervals"; the same route's
  earlier workouts compared.
- **Heart rate:** average, maximum, mean heart rate reserve; the chart colored by zones, the time in each
  zone, the distribution by activity, the distribution of the effort ratings; the recovery 1 and 2 minutes
  after the end.
- **Running form and power (where the watch measures them):** power and its zones (normalized power,
  intensity factor, variability index, work in kJ), cadence, vertical oscillation, ground contact time,
  stride length, each as a chart over the workout.
- **Load:** the elevation profile, an estimated muscle load by sport, training load (TRIMP, its rate,
  the focus: anaerobic, high and low aerobic), fitness and fatigue before and after (CTL, ATL), aerobic
  decoupling, efficiency factor; readiness, energy reserve, acute to chronic workload ratio, recovery time.
- **Equipment:** shoes and gear per workout.
- **Planned workouts:** warm-up, repeats of work and recovery with heart rate zone targets, cool-down,
  built on the phone, followed on the watch; a strength workout's sets.
- **On the wrist:** a pill with the next turn's distance over the map and a bar of the duration, heart
  rate and distance while navigating.
- **Core:** the formulas and the per-sample series (splits, zones, load) in `libs/wearable`, so Wear OS
  shows the same; the platforms only read the samples.
- **Tests:** each formula against published examples.

## The position's mark

### Step 19. Where the user looks and where the user goes

The user's wish (2026-12-16), for the Apple Watch, Wear OS, the iPhone and Android: the position as the other map
apps show it, the look and the way told apart.

![A dot with a beam and a small arrow at its rim](wearables_research/screens/position_look_and_way.png)

| Part | What it tells | From |
|---|---|---|
| The dot | where the user is | GPS, moved onto the route as now |
| The small triangle at the dot's rim | where the watch or phone looks | the compass, always |
| The arrow in place of the dot | where the user goes | the GPS course, navigating and moving |

- **Changed on the watches (2026-12-23), the user's choice.** The dot and the arrow are one family in every view,
  and the arrow stays for the whole outing, a recording without a route and a stop too: see
  [the rules now](WEARABLES_FEATURES.md#compass-button-and-map-orientation). What follows is how it was before.
- **Done on the watches (2026-12-20).** The user's correction of 2026-12-19's beam: no beam and no glow, the small
  triangle of the screenshot instead, where the watch looks. Off navigation, a route planned and not started, and
  navigating while stopped: the dot in its white rim and the triangle just off the rim, from the compass only;
  without a compass heading the dot alone. Navigating (started) and moving (by the core's stop, and the workout's
  `Snapshot` while one runs), the phone's arrow in place of the dot, along the route on it, as before.
  `wearable::GetPositionMark` decides which mark and its angle for both. The triangle: 6 points wide and 7.5 long
  (the dot is 12 across), its base notched 1.5 points: a plain triangle, turned, had its tip taken for another
  corner on the watch's screen (tried at 7 × 5.5, 6.5 × 7, 5.5 × 7); 1.5 points off the 2-point white rim, white
  on a 1-point blue edge of the dot's color: the white reads on the dark map and over the route's line, the edge on
  the light map; it glides between the compass's steps. Seen on the Wear large round emulator and the Series 12
  46 mm simulator (its heading fed by a temporary patch), dark and light, standing, walking, planned, navigating;
  screenshots in `reports/position-dot/v3` of the main checkout, not in git. Left: a walk on a real watch with its
  compass, the phones.
- **2026-12-19.** The beam where the watch looks, its width by the compass's error, after trying the small arrow at
  the rim and a blue glow; the cause of the user's report then: without a compass heading (the simulators, the
  setting off, the power saved, the heat) the moving position became the arrow off navigation too.
- **Before.** Both watches: the dot and the beam, the arrow of the way only without the compass. The phones: one 3D
  arrow for both, along the GPS course from 0.7 m/s and along the compass when standing
  (`MyPositionController::OnLocationUpdate`, `OnCompassUpdate`), a dot without a direction.
- **Changes a decision.** On 2026-12-15 the arrow of the way was taken off the dot, as a second direction there
  confused. That was a large arrow in place of the dot; this one is small, at the rim, and gone when standing. Try it
  on the watches first and keep it only if it reads at a glance.
- **On the screenshot** the arrow and the beam point the same way (some 28° and 26°), so it does not show by itself
  that the arrow is the way; that meaning is the user's. Measured there: the beam some 20° to each side, 7–8 radii of
  the dot long (ours 6), its far end fading; the arrow white, about half the dot's size, just off the white rim.
- **Others.** OsmAnd keeps the two apart (`PointLocationLayer`: the bearing only while moving or on the route, the
  heading's sector on its own, shown standing, moving, both or never). Google Maps' beam is where the phone looks,
  wider when the compass is less sure; nothing found says what its small arrow means. Study both on a device, and
  MapLibre's and Mapbox's marks, before the design.
- **Rules to start from.** The arrow from 0.7 m/s with a known course, with a hysteresis so that it does not blink at
  stops; on the route, along it, as [now](WEARABLES_FEATURES.md#position-on-the-route); never from the compass. The
  beam never from the course. Without the compass: the dot with the arrow, no beam. Both glide
  ([Smooth movement](WEARABLES_FEATURES.md#smooth-movement)).
- **Core:** which of the two to show and their angles in `libs/wearable`, now written twice, in `MapModel.swift` and
  `MapModel.kt`.
- **watchOS, Wear OS:** `MyPositionMark` and `PositionPainter` draw the arrow at the rim, both the same.
- **Phones:** shared code, `libs/drape_frontend` (`my_position_controller.*`, `my_position.*`): the course and the
  look kept apart instead of one `m_drawDirection`, the beam and the arrow as new shapes; desktop gets them too. In a
  `wearables-om-…` branch of its own after the watches; a candidate for upstream.
- **To decide with the user:** whether the phones keep the 3D arrow while navigating, above all by car and on
  CarPlay and Android Auto, where the phone lies in a holder and its look tells nothing (suggested: keep it there).
- **Tests:** standing, starting, stopping, walking with the watch turned aside, no compass, no course, on and off the
  route; `my_position_controller_tests.cpp` for the phones.
- **Check:** the three watch sizes of each platform, light and dark, north up and along the way; the arrow seen over
  the beam and over the route's line; a walk on a real watch, the simulator having no compass.

## Progress

| Step | State |
|---|---|
| 0 | done: specs of the guidance, stops, wrong way, the position on the route, rerouting, tracks, back to start, the compass, marks, the GPS simulator |
| 1 | done: `WorkoutRouteFilter`, the route saved with `HKWorkoutRouteBuilder`; checked in the simulator without Health access (the save itself needs Health allowed: on a real watch) |
| 2 | done: off the route for sure (10 s, moved, accuracy gate, hysteresis), alerts with pauses, the point ahead to rejoin with an arrow, the rebuild from it, 20 m for "turn around"; after a study of the navigators' code. Not done: fewer taps at bends of tracks (the phone's `TrackRouter`, shared code) |
| — | done after step 2: `wearable_gps_simulator`, drifting positions for the watch simulator; the approach to a far start (route from a chosen start, a track, a trail) apart from the route, guided first, the workout from the route's start by default; Health access asked again or where to allow it; the position and the map's turn gliding on a bright screen |
| — | done after step 2: frames moved by the compositor (8 frames instead of 110 on a walk), the gliding return to the position, the compass's beam at a standing dot, Always On without the map (the next turn and the minutes left, drawn each second near a turn, else every 10 s) |
| 3 | done: the edge of the maps on the watch at every zoom, the maps a route needs (the phone's AbsentRegionsFinder) with Download All and the route built when they arrive, the maps a track leaves in the overview, notes before the location and motion requests as before Health |
| 4 | done: Double Tap on the main action of each screen (watchOS 11), the Action button of the Ultra starts a recording (walk, ride, drive) and marks a place during any workout; the Control Center control moved to step 13 (it needs the widget extension) |
| 5 | done: vertical metric pages of four fields (two in large type) with presets for walk, hike, ride and drive and a page of the route while navigating, a field changed by holding it, the current pace, live climbing and the heart rate zone in the core. Not done: a run preset (no running workout yet); the values are formatted by the platforms' formatters, not in the core |
| 6 | done: what lies ahead on the route (water, toilets, shelters, huts, viewpoints, peaks within 80 m, the marks, the stops, the finish) with the distance, time and climbing to each; a page of the most important that fits each watch without scrolling, the whole list behind its title; a tap and a banner 100 m before each. Also: the compass's beam under the arrow while moving |
| 7 | done: the route's time at the user's own pace on its grades, learned while following on foot or by bicycle and kept, for the preview, the time left, the arrival and Ahead. Before it, climbs were tried and dropped at the user's choice: shaded on the chart, marked on the map and listed in Ahead they added nothing the chart's grade colors and the terrain do not show, and crowded Ahead on rolling ground (689a40c, removed). Kept from them: a tap on the navigating chart tells its point, a row of Ahead shows its place on the map, the menu says "Cancel route" before the start |
| 8 | done: spoken turns in the phone's words and language with the taps (in some hundreds of meters, at the turn with "Then", u-turn, off a track, recalculating, arrival), through headphones or the speaker with ducking; Voice on/off and Repeat under the controls, the setting. Also: the map glides north up while navigating |
| 9 | done: the arrival at the user's pace weighed against the sunset and the end of civil dusk at the finish, a warning on the overview and over the map at the start or when worse, the field "Until sunset"; `base/sunrise_sunset` gained the civil dusk |
| 10 | done: white chevrons inside the route's line from zoom 15, spaced on the screen from the route's start; the banners pass touches to the map |
| 11 | done: auto-pause walking and riding (not hiking, not driving) by speed and by the GPS falling silent, laps of a kilometer or mile and by hand with a banner (a setting, off by default), the moving time in the time, pace, splits and summary, short workouts offered to delete, a recording back at its start offered to end |
| 12 | done: round trips in a general direction (any, or one of eight) with distinct variants (not along the same or a neighbouring way), each with its real length, climbing and shape; the difficulty a stepper with a rising scale from "Auto"; checked on 40, 46 and 49 mm |
| 13–17 | planned |
| 18 | later: workout analysis, after the whole plan |
| 19 | watches done (2026-12-20, changed 2026-12-23): without an outing the dot with the arrow's tip where the watch looks, on an outing the arrow where the user goes, moving or standing, decided in `libs/wearable/position_mark.hpp`; left: a walk on a real watch, the phones |

## Next: the order from 2026-12-20

Written after the run of every scenario on the six watches (2026-12-19), the fixes that followed and their two
reviews. The reports are local (`reports/integration-check/`: `watchos.md`, `wearos.md`, `review-2.md`); the
formulas are in [wearables_review/11_opus_specs.md](wearables_review/11_opus_specs.md), the journal's design in
[12_journal_session_design.md](wearables_review/12_journal_session_design.md).

How the work goes (the user's rule): Opus at high effort writes the code, another Opus session reviews it, Fable
only verifies the algorithms and says how to fix; session branches meet in `wearables-integration`, and that goes
into `wearables` on the user's word.

### In `wearables` since 2026-12-20

- The workout journal and the core `WorkoutSession`: a workout or a navigation killed with the process is offered
  back at the next start (Continue, Save, Delete), on both watches.
- `PositionQuality`: auto-pause with sparse positions, the pace at a stop, the distance while standing,
  "Waiting for GPS…".
- Small fixes of both apps from the run; the position's mark (step 19) with "moving" taken from the core.
- The two fixes of the first round: a broken map skipped at the start, the approach kept when its rebuild fails.

### A. A walk with real watches (before any new code)

Nothing of the above was on a wrist. To settle there, on an Apple Watch and a Wear OS watch:

| What | Why only there |
|---|---|
| "Waiting for GPS…" under trees, in a tunnel, at a traffic light, in the Maximum and battery-saving modes | the emulators give no motion data; the 60 s (our choice) and the 30–45 s of the platforms' "still" are guesses |
| Auto-pause and the distance while standing, 5 min, each GPS mode | real noise is correlated, the simulated one is not |
| A kill mid-workout and mid-navigation, a reboot, then Continue and Save | whether Health and Health Connect hold one workout with its way |
| Health Connect: Delete after Save, with only some record kinds allowed | needs a phone with partial permissions |
| The arrow and the dot with a compass; taps before turns; Always On; the battery | none exist in the simulators |
| The barometer (item D) | no sensor in the simulators |

### B. The owner's decisions (taken 2026-12-20)

Decided by the owner on 2026-12-20. The seven defaults stand (the 60 s to be tuned after a walk with a watch):

| # | Question | Decided | Where |
|---|---|---|---|
| 1 | The time between a kill and the relaunch | a pause, not moving time | `kRelaunchGapIsPause`, `libs/wearable/workout_session.hpp` |
| 2 | The distance shown and saved | the session's own on both watches; Health keeps its own inside Health | the same comment block |
| 3 | After a reboot, no Health session to recover | saved to the app's history only | the same |
| 4 | A finished journal | deleted when its summary is saved | the same |
| 5 | After a relaunch | always ask Continue / Save / Delete | both apps |
| 6 | "Waiting for GPS…" resting on the motion sensor | after max(60 s, 2 × the silence of the auto-pause); 30 s in Maximum | `position_quality.cpp` |
| 7 | `libs/wearable` on Windows | not built there | `libs/CMakeLists.txt` |

The questions that were open, as decided:

| # | Question | Decision | Work it means |
|---|---|---|---|
| 1 | A broken map in the list | marked as damaged, with "Download again"; not used on the map | both apps' map lists; the core tells which maps failed to register; a new string |
| 2 | A truncated map aborting a Debug build | check the file in our own code before it is opened (its size against its header); shared OM code stays as it is | `WearableFramework::RegisterMap`, a test with a truncated and a garbage file |
| 3 | The phone starts navigating | changed the same day: nothing automatic. The route reaches the watch only by the phone's "Send to watch" (a route preview button), or is set up on the watch; unsent, nothing on the watch, no notification. A watch that guides, records or shows another screen asks "Accept / Later" and never drops its own workout | done: both phones gate publishing in `WearBridge` / `WatchService`; both watches take a sent route once (`PhoneRouteMemory`, `WatchPhoneRouteSeen`) |
| 4 | Off the route: what is left, the time, the arrival | with the way back: the way to the point to rejoin plus the rest of the route | the core's guidance numbers, both apps only show them |
| 5 | The X on the watch while the phone navigates | ask: hide on the watch, or stop on the phone | both apps; a message to the phone to stop; new strings |
| 6 | The car on the watches | removed from the watches: routes and recordings on foot, hiking and by bicycle only | both apps' route types and recording kinds, the drive's Health session, presets and strings; the phone's car route still shows on the watch as the phone's route |
| 7 | Parity | the same numbers from the same core: one GPS trace replayed through both apps gives the same figures and events; screens may follow their platform | a replay check of a journal on both bridges (C8) |

Not decided yet, not blocking: map hosting for the own app, the screenshots in the repository.

### C. What the run and the reviews left (Opus, in this order)

How section C is split into waves and lanes, who does what and how each wave is checked:
[WEARABLES_PLAN_C.md](WEARABLES_PLAN_C.md). It replaces the order of the list below.

1. **A recovered route is followed as a track.** Rebuild the same kind of route with its stops; off it, reroute
   by roads. Do it together with moving the rebuild policy (pauses 10/30/60/120 s, 50 m before a retry, the
   give-up) and the auto-pause ticker from `Navigator.swift` and `Navigator.kt` into the core: `WorkoutSession`
   now makes that cheap, and both watches stop repeating it.
2. **The turn panel only shortly before a turn on watchOS** (V-32), as on Wear OS; the off-route distance out of
   the marquee (V-45).
3. **Controls over the route's ends and the dropped pin**, every size of both apps: fit the overview into the
   free area inside the rim's controls.
4. **Numbers that disagree on watchOS:** the summary's length of the route against its splits; three values of
   the climb left (goes with `cumAscent`, item D); no notice when the position jumps while standing.
5. **Wear OS:** free space checked before a download and the reason of a failure told; the progress of a
   download; a notice when off the route or the wrong way (only silent rebuilds now).
6. **With the phone (Wear OS):** the phone lost mid-navigation told and the watch's GPS offered; a failed map
   transfer told; two taps to follow the phone's route.
7. **Small, from the reviews:** a loop under 1 km or an out-and-back killed near its turn can resume on the way
   back; a second kill during the rebuild loses the route (iOS); the age of a position clamped to 5 s (iOS);
   Save of a recovered workout ends it at the relaunch; the approach is not journaled; laps after a recovery
   come from the setting; labels of the new icons; the wording when location is restricted.
8. Tests the reviews named as missing: the bridges' replay of a journal, the recovery flow with a fake session on
   both platforms, `fromNearest` on real geometry.

### C0. Found in the second run (2026-12-20), first thing of C

From `reports/integration-check/watchos-2.md`, `wearos-2.md` and `review-3.md` (local), on the smallest and the
largest watch of each platform. All belong to the recovery after a kill and go with C1:

| # | Where | What | 
|---|---|---|
| 1 | watchOS, P0 | A recovered navigation (killed after a far detour off the route and back) turns into "To the start", leads back and never arrives. A round trip killed near its start recovers well. Reproduce without the detour first |
| 2 | watchOS | After every Continue: "Unable to perform 'resume' from current state 'Running'", and the time shown steps back (2:28 → 1:45) |
| 3 | both | The question says "workout" for a navigation; on Wear OS Continue comes last and Delete looks like any button; on 40 mm the text runs under the clock; after Save on the Ultra a second "short workout" question |
| 4 | both | After Continue the map does not follow the position until the next fix (Wear OS: an old spot) |
| 5 | watchOS | The summary's road types count the rebuilt route (27 km for a 510 m walk) |
| 6 | watchOS | The damaged map's row breaks into letters on 40 mm and hyphens on 49 mm; a failed download says only "Error" |
| 7 | watchOS | With the outdoors style on, a walk is a walk in Health but uses the hike's pages without auto-pause: the chosen type must decide both |
| 8 | both | The time steps back when an auto-pause is back-dated; "Paused" while walking far off the route outside the maps |
| 9 | Wear OS | A burst of four turn prompts within 6 s after a reroute; a car route from the phone without its line on the xl watch; "Stop on phone" with the phone away says nothing and stops it minutes later |
| 10 | old drives | History entries of drives show the walking icon |

Not rechecked there and still to see: the Health Connect fix, the GPS lost state on Wear OS in the Maximum mode,
the manual "Send to watch" from both phones (needs a paired iPhone simulator on the Apple side).

### C9. Owed from 2026-12-20: not checked or not done, none may be dropped

Each row is closed only by a run on the two sizes of its platform (or the reason it cannot be), noted here.

| # | Platform | What | State |
|---|---|---|---|
| 1 | both phones, both watches | The manual "Send to watch" from the route preview: nothing on the watch before it; the route and its guidance after it; a new route needs a new send | built and unit-tested, never run on a device; the Apple side needs a paired iPhone simulator |
| 2 | both watches | A route arriving while the watch guides or records: "accept / not now", nothing replaced before accept, the watch's own workout kept | never run on a device |
| 3 | watchOS | The X asking "hide on the watch / stop on the iPhone" | never run (no paired iPhone simulator) |
| 4 | Wear OS | "Stop on phone" with the phone away: says nothing, the phone stops minutes later (wearos-2 N6); the stop now carries the navigation's identity — recheck | open |
| 5 | both phones | A "Send to watch" button during a navigation already running on the phone, beside the one in the route preview (the owner, 2026-12-20: yes); only for routes on foot and by bicycle (C10); on the iPhone the navigation controls are a `.xib` | to build |
| 6 | Wear OS | Health Connect: no record before keep/delete, Delete removes it, also with only some record kinds allowed (F30, R3-4) | unit-tested only |
| 7 | Wear OS | "Waiting for GPS…" in the Maximum mode, and with real motion data | emulators give no motion; Maximum not run |
| 8 | Wear OS, open from the first run | F9 no off-route notice on the screen (the voice speaks now); F10 no free-space check before a download; F15 route ends and the pin under the buttons; F16 coordinates cut at font 1.3; F17 a stop on the approach leaves nothing; F19 a failed approach rebuild told only as "off the route"; F21 the theme without a position; F22 Battery Saver; F23 transit equal to walking; F28 two taps to follow the phone's route; F29 a failed map transfer says nothing; F31 the phone lost mid-navigation says nothing | F9, F15, F16, F31 seen again; the others not rechecked |
| 9 | Wear OS, new | wearos-2 N1–N7: the order and look of the recovery buttons; the stale spot after Continue; four prompts in 6 s after a reroute; a damaged map with an unknown name; a car route from the phone without its line on xl; the time stepping back on an auto-pause | open |
| 10 | watchOS, open from the first run | F12 the turn panel all the time; F13 the off-route number in the marquee; F17 map taps in the Ultra's bottom bar; F18 controls over the pin, start and finish; F20 tiny route type buttons on 40 mm; U1 the capital in the spoken turn; U5 no manual pause, Stop jumping; U7 the history's time cut on 40 mm; U11 "Height —" on the hike pages | seen again |
| 11 | watchOS, not rerun | F7 standing after a jump; F11 three values of the climb left; F14 "Recalculating" each minute outside the maps; F15 the arrival at the chosen point; F4 auto-pause with the outdoors style off; the arrival's summary against its splits (F10) | not rerun |
| 12 | watchOS, new | watchos-2 N1–N9 (C0 above), "Ожидание GPS…" cut on 40 mm, "Избегать паромы" → "паромов" | open |
| 13 | both | The position's triangle (notched, the session's choice): the owner's look at `reports/position-dot/v3/`; then the smallest and the largest watch, and a real compass | seen on the middle sizes only |
| 14 | CI | `detekt` fails on `:wear` and `:sdk:wear:core` in files of earlier steps (`Workout.kt`, `MapModel.kt`, `FollowedRoute.kt`, `WorkoutEvents.kt`, `NavigationBars.kt`, `WorkoutScreens.kt`); style checks gate CI | open |
| 15 | iPhone app | Its build after the last merges (built by the session on its branch only) | to rerun |
| 16 | old data | History entries of drives: the walking icon, "Navigation stopped" | open |

### C10. Only walking and cycling routes (the owner, 2026-12-20)

The apps are not for other kinds of routing. What stays: moving freely with no route (the map, the position, a
recording), and routes on foot (with the hike) and by bicycle. Everything else goes, on both watches, as the car
went (B6):

- The transit route type ("tram") and any other type left in the pickers of both apps; their icons, presets,
  options, strings (through the strings workflow) and tests; the core's watch paths that exist only for them.
- A route of a removed kind is not sent from the phone at all (the owner, 2026-12-20): the phones' "Send to watch"
  is offered only for routes on foot and by bicycle, and the watches ignore any other kind an older phone app
  still sends. This also takes back today's handling of the phone's car route (shown without Start): the car route
  no longer reaches the watch; remove that path and its tests on both watches.
- Stored values (route type codes across JNI, ObjC and saved files, old history entries) must not shift: check as
  review 3 did for the car.
- To settle before the work: whether the ruler (a measuring tool, not a route) stays — kept unless the owner says
  otherwise; whether "every platform" also means the phone apps of the fork — assumed the watches only, the phones
  being shared OM code.
- Then the spec (`WEARABLES_FEATURES.md`), the parity table and a run on the two sizes of each platform.

### D. The formulas not built yet

From [11_opus_specs.md](wearables_review/11_opus_specs.md); their inputs go through the journal, so that a
replay gives the same numbers:

| Order | What | The user's gain | Check |
|---|---|---|---|
| 1 | `cumAscent[i]` in `ElevationProfile` | one value of the climb left everywhere | C++ tests |
| 2 | The arrival with the pauses: ρ = (ρ0·T0 + T_paused) / (T0 + T_moving); the sunset warning when the arrival is after sunset − max(20 min, 0.1·T_left) | an arrival that holds on a hike with rests; with it, question B4 | C++ tests |
| 3 | The barometric height: Δh = 29.27·T·ln(p_ref / p), a 2 m dead band, the offset tied to the terrain with a slow correction | the height and the climb in a recording without a route | a real watch |
| 4 | The heading as a circular mean with a 1.0 / 0.5 m/s hysteresis | a calmer map and beam | simulator |
| 5 | The battery: a Gamma-Poisson drain estimate with forgetting (half-life 30–45 min) | this is step 14 | a real watch |

### E. The plan's own steps

| Step | State | Note |
|---|---|---|
| 14 | after D5 | the core estimate is D5; then the charge on the navigation screen of both apps |
| 13 | left | the WidgetKit extension also unblocks the Control Center control of step 4; on Wear OS the Tile and complications are W6 |
| 15 | left | the workout mirrored on the iPhone, a Live Activity |
| 16 | left | guidance beside another workout app |
| 17 | left | safety without a server |
| 19 | watches done | left: the phones (`libs/drape_frontend`, a branch of its own), a walk with a compass |
| W6–W7 | left | Wear OS glanceables and the release |
| 18 | later | workout analysis, after all of the above |

Older debts, when their area is touched: fewer taps at bends of tracks; a grade scale for short rides; round trips
that look alike on flat ground; a run preset.

### F. Upstream

On 2026-12-20 `origin/master` is 14 commits ahead of `wearables` and does not merge cleanly. Merge it in a branch
of its own and rerun the three builds and the guidance simulations before it goes into `wearables`.

### G. After the parity

When both apps do the same from the same core: the user cuts both alike for the own navigation app.

### H. Neon Blue and Roadster on the wrist

After G. Both views are planned for offline cycling navigation. Keep the existing view as the default.
See the [study](wearables_research/neon_side.md) for the firmware, palettes, camera positions and test cases.

1. [Neon Blue](wearables_research/screens/popka_neon_blue.png) on round Wear OS watches. Use the Side layout.
   Show the next turn and distance, speed and distance left in the left panel. Shift the rider into the map on
   the right. Highlight the route in green over blue streets. Show the current street below the rider when known.
2. [Roadster](wearables_research/screens/popka_roadster.png) on the same ride. Fill the screen with a dark map,
   red streets and a pale route with a red outline. Center the rider, facing up. Hide the permanent panel and
   street label. Keep turn alerts, GPS loss and off-route warnings available.
3. Adapt both views to Apple Watch. Switching views must preserve guidance, route progress and recording.
   Replay the same ride offline on two sizes per platform. Check taps, turns, stops, rerouting and arrival.
   Compare readability, frame times and battery use against the default view on real watches. Record the
   results and update the specs and parity table.

An ESP32-S3 device with a route prepared by the phone is a separate possibility covered in the study.

### I. Walking between GPS fixes

**Open research task.** On Apple Watch and Wear OS, keep the position mark moving smoothly and accurately
between sparse fixes. A walker on a straight trail should see steady progress without requesting precise
GPS every few seconds. The mark should stop with the walker and follow real turns, including a departure
from the planned trail. See the [design, evidence and experiments](wearables_research/gps_between_fixes.md).

1. **Measure the baseline.** Compare all GPS modes with the watch's distance estimate and calibrated
   steps. Time the gap between each sensor reading and its delivery, including wrist down and wake.
   The current 20 m filter can leave the mark waiting about 15 s after a short glide at 1.2 m/s.
2. **Estimate travel in the shared core.** Compare step distance and course with a short speed-only
   prediction. Try [Breadcrumb Trek](wearables_research/gps_between_fixes.md#breadcrumb-trek) to separate
   walking direction from wrist rotation. Check stops, reversals, poles and magnetic interference.
   Keep independent estimates for free recording and for detecting a departure from the route.
   In [navigation experiments](wearables_research/gps_between_fixes.md#алгоритм-навигации-для-trilvo),
   compare step-and-heading PDR with and without an extended Kalman filter for GPS corrections.
   Test ambiguous matches against RouteFollower, keeping an off-route option at every fork.
3. **Move the mark and camera.** Try [PopkaStudio](wearables_research/gps_between_fixes.md#popkastudio)
   along-route motion when the route match is reliable. Advance in meters along the line, ease small
   corrections, smooth rotation separately and prepare the next map image ahead of the walker. Compare
   the default view and the views from H. Stop animating when the map is hidden.
4. **Adapt GPS requests.** Try 15–30 s on a clear straight and 1–3 s near turns as experiments. Request
   precision before a fork, allowing for fix latency, or when motion conflicts with the route. Limit
   prediction when confidence falls. Check how long it takes to obtain the real positions needed
   by RouteFollower to confirm a departure. Never feed an animated point back as a fix, trigger arrival from
   it, or let it suppress GPS loss or off-route alerts.
5. **Measure the cost on real watches.** Follow the [watch test plan](wearables_research/gps_between_fixes.md#нагрузка-на-часы)
   on an older and a recent device per platform. Start with system step totals and an event-driven
   filter. Measure the extra cost of raw motion sensors, map matching and animation separately. Check
   background delivery, wake-up latency, CPU time, peak memory and heat. Keep guidance working with the
   wrist down, a metrics page over the map, delayed steps or a hot watch.
6. **Verify the trade-off.** Replay 25 m and 80 m switchbacks, stops, signal loss, late fixes and wrong
   turns on both platforms. Repeat the same walk on real watches. Report battery use per hour, frame
   times, freezes and jumps, position and distance errors, track shape, missed turns, false alarms and
   time to detect a departure. Decide separately for each platform and test cycling without step inputs.
