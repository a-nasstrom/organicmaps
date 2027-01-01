# Wearables: where the work stands and how to continue

The entry point for the next sessions on the watch apps (written 2026-12-15, renewed 2027-01-02). It says what is done, what was
decided and why, and where everything is; **what is ahead is in [WEARABLES_NEXT.md](WEARABLES_NEXT.md)**. The details are in the
documents it links:

| Document | What it holds |
|---|---|
| [WEARABLES.md](WEARABLES.md) | Architecture (`libs/wearable`, `cpu_render`, the platform contract), power, builds, the repository workflow, the roadmap |
| [WEARABLES_NEXT.md](WEARABLES_NEXT.md) | What is ahead, in its order; what was put off and what was decided against |
| [WEARABLES_RELEASE.md](WEARABLES_RELEASE.md) | What is needed before the stores |
| [WEARABLES_PLAN.md](WEARABLES_PLAN.md) | The Apple Watch feature plan, steps 0–19, the rules for every step and the progress table |
| [WEARABLES_PLAN_C.md](WEARABLES_PLAN_C.md), [_D](WEARABLES_PLAN_D.md), [_H](WEARABLES_PLAN_H.md), [WEARABLES_RUN_FIXES.md](WEARABLES_RUN_FIXES.md) | History: how the stages after the steps were decided, built and checked |
| [WEARABLES_FEATURES.md](WEARABLES_FEATURES.md) | The spec of every feature built: what the user sees, the rules, core and platform code, tests, regression checks |
| [WEARABLES_REFERENCES.md](WEARABLES_REFERENCES.md) | Where the ideas, rules and formulas come from |
| [WEARABLES_WEAROS.md](WEARABLES_WEAROS.md) | The Wear OS research, its steps W1–W7 and the parity table |
| [wearables_research/](wearables_research/README.md) | The research reports and notes (Russian), what each concluded and what was taken |
| [iphone/Watch/README.md](../iphone/Watch/README.md), [libs/wearable/README.md](../libs/wearable/README.md) | The watchOS app's files, the core's files |
| [MAPS_GENERATOR_PLAN.md](MAPS_GENERATOR_PLAN.md) | Own maps: what is open, the pieces, what the builds showed; the guide of a build is [OWN_MAPS_BUILD.md](OWN_MAPS_BUILD.md) |

## Branches

- `wearables`: the fork's own master, the state taken as true. Nothing is committed on it directly; every
  change goes in a `wearables-<platform>-<topic>` branch cut from it and is merged back with `--no-ff`
  after the checks (see [WEARABLES.md](WEARABLES.md), "Repository workflow (fork)").
- `wearables-spike-watchos`: where steps 0–12 of the Apple Watch app were developed; merged into
  `wearables` and kept as it is.
- `master` mirrors upstream; improvements for upstream are cherry-picked onto a branch from
  `origin/master` only for the pull request.

## The Apple Watch plan

| Step | | What it gave the user | Spec |
|---|---|---|---|
| 0 | done | Specs of what existed; the GPS simulator | [FEATURES](WEARABLES_FEATURES.md) |
| 1 | done | The workout's route saved in Health | [Workout route](WEARABLES_FEATURES.md#workout-route) |
| 2 | done | Off-route alerts that can be trusted, the point ahead to rejoin, the rebuild from it | [Off the route](WEARABLES_FEATURES.md#off-the-route), [Rerouting](WEARABLES_FEATURES.md#rerouting) |
| — | done | The approach to a far start; the position and map turn gliding; frames by the compositor; Always On without the map | [Approach](WEARABLES_FEATURES.md#approach-to-the-start), [Always On](WEARABLES_FEATURES.md#always-on) |
| 3 | done | Ready to go: the maps a route or track needs, downloaded on the watch | [Ready to go](WEARABLES_FEATURES.md#ready-to-go) |
| 4 | done | Double Tap, the Ultra's Action button | [Hands-free shortcuts](WEARABLES_FEATURES.md#hands-free-shortcuts) |
| 5 | done | Metric pages by activity, large type, fields changed by holding | [Metric pages](WEARABLES_FEATURES.md#metric-pages) |
| 6 | done | Ahead: water, toilets, shelters, huts, viewpoints, peaks, marks, stops on the route | [Ahead](WEARABLES_FEATURES.md#ahead) |
| 7 | done | The route's time at the user's own pace by grade (climbs tried and dropped) | [Personal time](WEARABLES_FEATURES.md#personal-time-on-the-route) |
| 8 | done | Spoken turns in the phone's words | [Voice instructions](WEARABLES_FEATURES.md#voice-instructions) |
| 9 | done | A finish after sunset or in the dark warned of; "Until sunset" field | [Finish after sunset](WEARABLES_FEATURES.md#finish-after-sunset) |
| 10 | done | Chevrons along the route; banners pass touches | [Route chevrons](WEARABLES_FEATURES.md#route-chevrons) |
| 11 | done | Auto-pause, laps (a setting, off by default), short workouts, back at the start | [Auto-pause, laps](WEARABLES_FEATURES.md#auto-pause-laps-short-workouts) |
| 12 | done | Round trips in a direction, distinct variants with their shapes, ranked by the surface and the climb asked, from any start | [Round trip variants](WEARABLES_FEATURES.md#round-trip-variants) |
| 13 | partly | Signs of the watch face, the card of the Smart Stack, the tile; left: Control Center controls | [From the watch face and a tile](WEARABLES_FEATURES.md#from-the-watch-face-and-a-tile) |
| 14 | dropped | Battery in sight: whether the charge lasts to the finish (the owner, 2026-12-21) | [Plan](WEARABLES_PLAN.md#step-14-battery-in-sight) |
| 15 | put off | The workout mirrored on the iPhone (a Live Activity of the iPhone's own navigation is done) | [Plan](WEARABLES_PLAN.md#step-15-the-workout-mirrored-on-the-iphone) |
| 16 | put off | Guidance alongside another workout app | [Plan](WEARABLES_PLAN.md#step-16-alongside-another-workout-app) |
| 17 | put off | Safety without a server | [Plan](WEARABLES_PLAN.md#step-17-safety-without-a-server) |
| 18 | put off | Workout analysis, from the screenshots below | [Plan](WEARABLES_PLAN.md#step-18-workout-analysis) |
| 19 | watches done | Off navigation the dot with a beam where the user looks; navigating and moving the arrow where the user goes; left: a real watch's walk, both phones | [Plan](WEARABLES_PLAN.md#step-19-where-the-user-looks-and-where-the-user-goes) |

### What the steps left open

- Step 5: a run preset (no running workout yet); values formatted by the platforms, not by the core.
- Step 4: the Control Center control is to go into the widget extension, which step 13 made.
- Checked only in the simulator, a real watch needed: the route saved in Health (step 1), Double Tap and
  the Action button (step 4), the large font's two fields, map transfer from the phone and background
  downloads (roadmap 4), power use.
- The roadmap's "Left" in [WEARABLES.md](WEARABLES.md): app icon, curved road names, road shields, symbols
  along lines, labels out of the clock area, drawing while dragging, route labels on trails, the subway
  layer; an SVG backend with golden images.

### Found in the last steps, not done

- **The cycling grade fits sportives, not short rides.** British Cycling's score (km × climb in km, bands
  100/200/300/450) grades a 30 km ride with 670 m of climbing "Easy"; so the round trip difficulty does
  little by bicycle under about 60 km. Research a scale for shorter rides before changing it.
- **Round trip shapes look alike on flat ground.** Square loops to one side, each scaled to its cell,
  look similar even when they share under a quarter of their way; drawing them at one scale or naming a
  street of each could tell them apart.
- **The watch's `Stepper` on a stored value went past its bound** (the grade became 6). The two
  steppers of the round trip screen are clamped; any new stepper on `@AppStorage` needs the same.

## The Wear OS app

Steps W1–W7 of [WEARABLES_WEAROS.md](WEARABLES_WEAROS.md), on the same core through JNI
(`android/wear/src/main/cpp`), checked on the three round emulators (192, 227, 240 dp):

| Step | | What it gave the user |
|---|---|---|
| W1.1–W1.3 | done | The map, the position with the look's triangle, the compass, smooth movement, the menu, layers, settings |
| W1.4 | done | A place by a tap or a long tap with its ring, its card and page, the heart of My places |
| W1.5 | done | The edge of the maps, the missing map's card, the hint without maps |
| W2.1 | done | Maps downloaded by the watch (WorkManager, a dataSync service, Wi-Fi asked for), the catalog, search, deletion |
| W2.2 | done | Updates, Update All, terrain with every map, terrain in Layers |
| W3.1 | done | Search by name, address, coordinates and the phone's categories |
| W3.2 | done | Routes on foot, by bicycle, by car, by transit and the ruler, through stops; the overview, roads to avoid, the maps a route needs |
| W3.3 | done | The navigation screen: the next turn, what is left along the rim, the map along the way, taps on the wrist, the stop |
| W3.4 | done | Guidance: off the route, rerouting, the wrong way, stops, the approach, the arrival, the learned pace |
| W3.5 | done | Navigation with the wrist down and behind the watch face, its sign there, GPS accuracy, rests |
| W3.6 | done | The turns spoken in the phone's words, or not (a setting); what lies ahead on the route |
| W3.7 | done | Trails around and on the map, followed; round trips; back to the start |
| W4.1 | done | Recording without a route, each navigation a workout; heart rate, steps and calories; the fields to choose |
| W4.2 | done | Auto-pause, laps, the end offered back at the start; the summary with charts, zones and splits; the last 30, their ways on the map |
| W4.3 | done | Workouts with their ways saved to Health Connect on the phone, when turned on |
| W4.4 | done | The main action by the double pinch (Wear OS 7) or an extra button, which also records and marks places |
| W5.1 | done | The phone's bookmark lists on the watch, its share sheet for the position and places, a recording saved as a track |
| W5.2 | done | The phone's route and its guidance on the watch's map, followed on the watch; maps sent from the phone; standalone |
| W6 | done | The tile and the marks of the watch face |
| W7 | left | [Release](WEARABLES_RELEASE.md) |

Left open there: a really outdated map replaced on update (the servers keep only the current data);
the phone's guidance reaches a watch only while its app is in front, as on watchOS. To check
on a real watch: the taps before turns, the pause of the GPS on a rest and the battery with the wrist down, the
heart rate, the steps and the auto-pause. The screens are drawn smaller on watches narrower than 227 dp, as watchOS draws its 40 mm
watch. On both watches names and the titles of rows in menus, settings and lists run along one line (`MarqueeText`),
the screens' titles too (`ScreenTitle` on watchOS, where the system runs a long one once and leaves it cut). Only what
explains them stands in several lines of whole words (`RowText` on watchOS): hints under a row, notices, the titles of
a summary's figures.

### Parity check on 2026-12-18

The Apple Watch app (SE 40 mm, Series 12 46 mm, Ultra 49 mm) against the Wear OS app (192, 227 and 240 dp, Wear
OS 6 and 7.1, English and Russian), each screen through, and their code side by side. Brought into line on Wear
OS: the place's buttons along the rim under its card on the map (the place lifted over them), the mark of a
route point on its card, no card while a route is built, the menu's first row (stop or cancel with where it
leads, or the phone's route with what is left) and its title, the settings' order, the maximum heart rate from
120 with Auto, the names' placement in the phone's order, deleting a bookmark or a track, a list shown when one
of its bookmarks becomes a stop, a trail's length without heights, an outdated map updated from the catalog,
the approach taken into the workout or not, the route's points along a track, the empty finish chosen on the
map, the user's position as the start's icon, the heart rate under the navigation, the lowest and highest heights
in the summary, a recording's summary titled as one with Show on map before Save. On the Apple Watch: Voice and
Repeat under the navigation gone, as on Wear OS. Left apart on purpose: Wear OS shares through the phone, asks
for its sensors rather than Health, has Health Connect and the gesture hints, and shows the phone's route when it
opens while the phone navigates, as its old navigation screen did.

### Found on 2026-12-16, fixed

- **The Apple Watch did not say "You have arrived"** to its end: the navigation's end silenced it. It is said after
  it now; to be heard on a real watch.
- **The Wear OS watch wrote units and fractions in English** in every language: the core's short strings were not
  translated there.

### Found on 2026-12-15, fixed

- **The place search crashed on a region's name** on both watches ("Papa" finding the town of Pápa in
  the World map): `PlaceSearch` gave the country info no affiliations. They are read from
  `countries.json` (`PlaceSearch_RegionName`).
- **The watchOS app stopped at launch on watchOS 27.3**: the map's Digital Crown made the system's crown
  indicator window inside SwiftUI's update. A first frame without the navigation stack takes the crown
  ([iphone/Watch/README.md](../iphone/Watch/README.md), "Known"). Crown turns from automation reach no app
  in the 27.3 simulator: the crown is to be checked by hand.
- **A long tap near a route's point chose its letter** on both watches, a place named "A". The letters are
  no targets of a tap now (`OverlayPlacer_LabelsThatAreNoTargets`).
- **A route from a region without its map on the watch stopped the app** on both watches, also when rebuilt
  while navigating out of the maps: the router looked up the region's number among the watch's maps. It
  tells the maps needed now (`RouteBuilder_StartWithoutItsMap`).
- **`run_core_tests.sh` no longer linked**: it compiled a few files of `libs/wearable` chosen when it
  was written. It takes all of them and the watch app's libraries; `cpu_render_tests` and
  `wearable_tests` pass on the watch simulator again.

## Decisions and the user's preferences

They hold for the next steps (the reasons are in the specs and the plan):

- Every step: core logic in `libs/wearable` with C++ tests in `libs/wearable/wearable_tests`; its spec
  in [WEARABLES_FEATURES.md](WEARABLES_FEATURES.md); the progress row in [WEARABLES_PLAN.md](WEARABLES_PLAN.md);
  the READMEs; a check in the simulator; commit and push when the step is done.
- Check every watch change on the smallest and the largest size of each platform: SE 40 mm and Ultra 49 mm, the small and the xl round
  Wear OS; the others only when needed. Layouts break differently ("10 km" broke into letters only on 40 mm; the turn panel
  overlapped the Ultra's buttons).
- Guidance must never regress: study the open navigation engines first, rerun the guidance simulations
  and the real-map tests after each change.
- Metrics from published formulas with their sources; our own choices marked as such.
- No hardcoded strings: watch strings tagged `apple-watch` in `data/strings/strings.txt`, all 60
  languages, Ukrainian and Belarusian use "мапа"; the regenerated files in a separate `[strings]
  Regenerated` commit.
- Ferrostar: ideas only, not its core. No own live location sharing (it needs a server).
- Taste: a small, quiet screen. Thin one-line banners; no shading of climbs, markers or lists that the
  chart's grade colors and the terrain already show; small map buttons near the rim; laps off by
  default; auto-pause off for hikes; controls that change values as steppers with a visible scale.

## How to work on it

- Build and test the core: `cmake --build build-<name> --target wearable_tests`, then run it with
  `OMIM_ROUTE_MAP` (and `OMIM_LOOP_MAP` for the round trips) set to a downloaded `Austria_Carinthia.mwm`;
  without them the real-map tests are skipped.
- Build the watch app: `xcodebuild -workspace xcode/omim.xcworkspace -scheme OMapsWatch -configuration
  Debug -destination 'id=<simulator>' build`; install on each size with `xcrun simctl install`.
- Walks in the simulator: `build-<name>/wearable_gps_simulator --noise N --step M lat,lon ...` gives the
  points for `xcrun simctl location <device> start --speed=… --interval=1 …`; `simctl location set` to
  stand. The test area is Klagenfurt and Villach (Carinthia).
- Run the core tests on the watch simulator: `iphone/Watch/scripts/run_core_tests.sh Debug`.
- Wear OS: [WEARABLES_WEAROS.md](WEARABLES_WEAROS.md) (emulators, the three round sizes); build with
  `./gradlew :wear:assembleGoogleDebug -Parm64` (`-Parm32` for real watches, which run 32-bit), check with
  `:wear:ktlintCheck :wear:detektCheck :wear:testGoogleDebugUnitTest :wear:lintGoogleDebug`.

## Screenshots kept for later

- In the repository, [wearables_research/screens/](wearables_research/screens/): design boards of the
  watch app from the simulator (the overview, place card buttons, the compass and marks, heart rate
  zones); the user's example of the position's mark for step 19.
- Kept locally, not in the repository (they show the user's own workouts, places and heart rate):
  `reports/analysis-screens/` in the working copy, from the user's messages:
  - 2026-12-08, 9 photos: a phone's workout summary (laps, pace, climbing, heart rate, cadence, the
    map and chart) and a phone planner's route card (weather at the start and the end, surfaces and way
    types as rings, the elevation profile, a tour type and pace). Asked: what post-workout analytics,
    charts or metrics could be reused, since every outing is a workout.
  - 2026-12-14, 20 images: a running analysis app (the route colored by speed and its replay; pace and
    movement, halves and negative split, VO2max; 1 km splits and segments with heart rate, cadence and
    power; heart rate and its zones, by activity, effort ratings; power zones, normalized power,
    intensity and variability; cadence, ground contact, stride, vertical oscillation; muscle load;
    TRIMP, CTL/ATL fitness and fatigue, decoupling, efficiency factor, heart rate recovery; readiness
    and ACWR; planned workouts with warm-up, repeats and cool-down) and watch apps (a strength workout's
    metrics; navigation with a pill of the next turn's distance over the map and a bar of duration,
    heart rate and distance). Asked: keep them as the last step, after the plan. They became
    [step 18](WEARABLES_PLAN.md#step-18-workout-analysis).
