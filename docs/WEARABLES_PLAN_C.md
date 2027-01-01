# Wearables: the work plan for section C

**Done, kept as history. What is ahead: [WEARABLES_NEXT.md](WEARABLES_NEXT.md).**

Written 2026-12-21 before any agent got a task. It says what is built in which order, who touches which files and how
each piece is checked, so that sessions working at the same time never meet in a file. The items it refers to (C0–C10,
the rows of C9) are in [WEARABLES_PLAN.md](WEARABLES_PLAN.md#next-the-order-from-2026-12-20).

## What the app is for

Hiking and cycling touring, offline, on the wrist. The map is there to walk and ride by without a network, not for
full car-style navigation. The phone is a reference beside it and the link to the cloud and to everything else.

What follows from it, and orders the work:

1. An outing is never lost and its numbers are right: recording, recovery, distance, time, climb.
2. The maps are on the watch and stay usable: download, free space, a damaged file, a failure told.
3. Following a trail, a track or a route on foot or by bicycle is calm and correct; no other kinds of routes.
4. The link to the phone is manual and small; it never interrupts what the watch does.

## Who does what

| Role | Model, effort | Does | Never does |
|---|---|---|---|
| Verifier | Fable, medium | research of causes, the specs given to coders, the split into lanes, the verdict on every report, how to fix | code |
| Coder | Opus, high | one lane of one wave, on both watches, with its tests; a re-read of its own diff; one smoke check on the smallest watches when told | test broadly; touch a file of another lane |
| Reviewer | Opus, high | reads the wave's diff, read-only; findings with `file:line`, a scenario and a fix | edit |
| Tester | Opus, medium (low for reruns and screenshots) | after all waves: every scenario on the devices, the parity table, findings only | edit, commit |

Every result goes up: the coder's report, the reviewer's findings and the tester's report are read by the verifier, and
only its verdict closes a wave.

## Rules for every task

- **Core first.** Rules, thresholds, state machines, formats and numbers live in `libs/wearable` with C++ tests. The
  platforms hold only sensors, system services and the screens. A rule written in Swift or Kotlin is a finding.
- **Both watches in one task.** A coder builds its piece on watchOS and on Wear OS in the same session, from one spec,
  so the behaviour cannot drift. The screens may differ; the behaviour, the logic and the numbers may not.
- **When one platform cannot.** The coder stops that piece and reports what the system forbids. The verifier then
  proposes a way round or the removal on both; nothing ships on one watch only without the owner's word.
- **Guidance never regresses:** every guidance simulation and the real-map walks are rerun in each core task.
- **Strings.** A coder adds its strings to `data/strings/strings.txt` next to the neighbouring key of its own lane and
  commits only that file; it regenerates in its worktree to build but does not commit the output. After the wave is
  merged, the regenerated files are committed once, as `[strings] Regenerated`. This keeps the generated files, which
  every lane would otherwise change, out of the merges.
- **Devices, to save tokens (the owner, 2026-12-21).** A coder does not test broadly. When its code and unit tests
  are done it reports, and on the verifier's word (one coder at a time, so two builds never share a device) it runs
  one smoke check: the smallest watch of each platform only (SE 40 mm, `OM_Wear_small_round`), only the paths it
  changed, at most ten minutes of device time and a handful of screenshots. The full run of every scenario is one
  separate session per platform after all waves, on the smallest and the largest watch, with the paired phone for
  the phone lane.
- **Branches.** `wearables-integration-3`, cut from `wearables`; each coder in its own worktree branch from it; merged
  there after the wave's gate; `wearables` only on the owner's word. Nothing is pushed.

## Lanes: who owns which files

A file belongs to one lane. Two coders run at the same time only in different lanes. A coder that needs a line in
another lane's file says so in its report instead of editing it.

| Lane | Core | watchOS | Wear OS |
|---|---|---|---|
| **NAV** — following, the workout, recovery | `guidance`, `route_follower`, `route_builder`, `route_generator`, `map_matching`, `workout_*`, `position_quality`, `activity_journal`, `voice_notices`, `power_policy` | `Navigator.swift`, `WorkoutSession.swift`, `VoiceGuide.swift`, `MWMWatchRouter.*` | `route/*`, `AppSession.kt`, `WearRouter*`, `WearSession*`, `RouterNative.kt`, `SessionNative.kt` |
| **MAPS** — the maps on the watch | `wearable_framework`, `maps_catalog` | `MapDownloader.swift`, the maps part of `ListScreens.swift`, `MWMWatchMapsCatalog.*` | `maps/*`, `ui/MapsScreens.kt`, `ui/MapsState.kt`, `WearCatalogJni.cpp` |
| **SCREEN** — what is drawn over the map | `position_mark`, `user_layer` | `NavigationViews.swift`, `MapScreen.swift`, `PlaceScreen.swift`, `WorkoutSummary.swift`, `Marquee.swift` | `ui/NavigationBars.kt`, `ui/NavigationScreen.kt`, `ui/MapScreen.kt`, `ui/RouteScreens.kt`, `ui/PlaceScreen.kt`, `ui/MapCards.kt`, `ui/SummaryScreens.kt`, `ui/WorkoutScreens.kt` |
| **PHONE** — the link to the phone | — | `PhoneLink.swift`, `iphone/Maps/**/WatchService.swift` and the phone's route preview and navigation controls | `PhoneRoute.kt`, `android/sdk/wear/**`, `android/libs/wear-protocol/**`, the phone app's route preview and navigation controls |
| **TESTS** — the parity harness | `wearable_tests/*` (new files only) | a debug replay entry | a debug replay entry |

Shared by all and therefore touched by one coder at a time, named in the wave: `MapModel.swift`, `MapModel.kt`,
`OrganicMapsWatchApp.swift`, `ui/AppState.kt`, `ui/WearApp.kt`, `data/strings/strings.txt`.

## The waves

Each wave: at most two coders, in different lanes. Then its gate.

### Wave 1: less to carry, maps that hold

| Task | Lane | Items | Why now |
|---|---|---|---|
| **1A. Only walking and cycling** | NAV, SCREEN, PHONE and the shared files (alone in them) | C10; the phone's car and transit routes no longer sent or shown; history entries of old drives (C9-16); the walk's type decides its Health kind, its pages and its auto-pause, not the map style (C0-7) | removing first: nothing later is fixed in code that goes away (the transit result equal to walking, the car route without its line) |
| **1B. Maps offline** | MAPS | free space checked before a download, with the reason told (F10, on both: neither watch checks today); progress of a download, cancel from the catalog, the reason of a failure (F14, U3, U4); the damaged row on 40 and 49 mm (C0-6); a damaged file with an unknown name (wearos-2 N4) | the hiker's base; touches no file of 1A |

Meanwhile the verifier studies the cause of C0-1 (the recovered navigation leading back) in the code, so that wave 2
starts from a spec, not from a search.

### Wave 2: an outing that survives and is right

| Task | Lane | Items |
|---|---|---|
| **2A. Recovery and the rebuild policy in the core** | NAV (alone in it) and the shared files | C0-1, C0-2, C0-4, C0-5, C0-8; C1 (the same kind of route after a recovery; the pauses 10/30/60/120 s, the 50 m before a retry and the give-up, and the auto-pause ticker, moved from `Navigator.swift` and `Navigator.kt` into the core); one prompt after a reroute, not four (wearos-2 N3); the C7 remainders (a short loop resumed on the way back, the second kill, the age of a position, the end of a recovered workout, laps after a recovery, the approach journaled) |
| **2B. The link to the phone** | PHONE | "Send to watch" during a running navigation on both phones (C9-5), offered only on foot and by bicycle; the phone lost mid-navigation told, the watch's own GPS offered (F31); a failed map transfer told (F29); "Stop on phone" with the phone away (N6); one tap to follow the phone's route (F28) |

The cause of C0-1, found by the verifier in the code before the wave: `Guidance::Update`
(`libs/wearable/guidance.cpp`) ends the approach only within 25 m of the route's first point
(`kStartReachedMeters`) or at the approach's own end. A recovered navigation follows its line as a track, and a track
is guided by "an approach to its first point"; that point lies behind the user, so walking on along the route moves
away from it: "To the start" grows, "turn around" is spoken and the route is never entered. The same rule holds
anyone who joins a route somewhere after its start on the approach forever (first run, watchOS U14). The fix for 2A,
in the core: the approach also ends when the position is matched onto the route itself and moves along it, and the
route goes on from that point; a recovered line is entered at its journaled progress with no approach to its first
point. Tests: joining the route 300 m after its start from the side; a recovery in the middle of a route, of a track
and of a loop; the approach still leading to a far start when the user is nowhere near the route.

2B does not edit `Navigator.*`; what it needs there it describes, and 2A or wave 3 adds it.

### Wave 3: a calm screen, and the proof of parity

| Task | Lane | Items |
|---|---|---|
| **3A. The screen while following** | SCREEN and the shared files | the turn panel only shortly before a turn on watchOS, as on Wear OS (C2); a notice on the screen when off the route or the wrong way on Wear OS, as on watchOS (F9); the route's ends and the pin clear of the controls (C3); the recovery question: its wording for a navigation, the order and look of its buttons, its text on 40 mm (C0-3); "Waiting for GPS…" and the off-route number that fit (V-45); the route type buttons on 40 mm; coordinates at font 1.3; a manual pause and a Stop that does not jump (U5); map taps in the Ultra's bottom area (F17) |
| **3B. Parity harness and the missing tests** | TESTS, and one debug entry in each bridge | one journal replayed through the core, the watchOS bridge and the Wear OS bridge gives the same snapshot and events (the owner's definition of parity); the tests the reviews named: the recovery flow with a fake session, `fromNearest` on real geometry, the bridges' replay (C8) |

### Wave 4: the numbers and the debts

| Task | Lane | Items |
|---|---|---|
| **4A. Numbers that agree** | NAV | the summary's length against its splits and the road types of a walk (C4, C0-5 if left); the climb left as one value (`cumAscent`, D1); a position that jumps while standing (F7); the arrival at the chosen point (F15); "Recalculating" each minute outside the maps (F14) |
| **4B. Style gate** | all Kotlin, alone, last | `detekt` green on `:wear` and `:sdk:wear:core` (C9-14); Opus at medium |

Left for after C, as planned: the formulas D2–D5, steps 13–17, the upstream merge.

## The gate of a wave

1. Each coder reports: commits, tests, what it could not do, what a device must show; then, one after the other,
   its smoke check on the smallest watches.
2. The verifier merges the wave's branches into `wearables-integration-3`, commits the regenerated strings, and runs
   the core tests, the Wear checks and the watchOS build.
3. The reviewer reads the wave's diff.
4. The verifier reads the reports and writes the verdict: what is closed, what goes back to the coder in the same
   lane, what moves to a later wave. P0 and P1 are fixed before the next wave starts; P2 may move.

## State on 2026-12-21, and what is owed

Waves 1–4 are built, reviewed and merged in `wearables-integration-3`; `detekt` (4B) is the last coding task.

**The closing run is postponed by the owner (2026-12-21):** it is made once, after most of the tasks of the next
stages (D, E) are closed, not after C alone. Until then nothing of C counts as seen on a device beyond each coder's
one smoke check on the smallest watches. Owed to that run, by name:

- every row of C0 and C9 in [WEARABLES_PLAN.md](WEARABLES_PLAN.md), none of them closed by a device yet;
- the phone link: the manual "Send to watch" (route preview and running navigation), accept / not now, the X asking
  hide or stop, the phone lost and the hand-over to the watch's own GPS, stop across app versions (the Apple side
  needs a paired iPhone simulator);
- the join onto a route (loop, out-and-back, lollipop, a river route), a recovery on each, and the rebuild giving up
  and retrying;
- a GPS gap while walking (pause, withdrawal, Health against the summary), a red light, a bus leg; "Waiting for
  GPS…" in each GPS mode;
- the maps: no space, resume after a lost network on watchOS (the 206 answer), a download finished while the app
  was terminated, a damaged file;
- the screen: the turn panel far and near, the manual pause, overviews of routes, lists, tracks and trails on the
  smallest and the largest watch, the recovery question, taps in the Ultra's bottom area;
- the largest watches: nothing of C was run on the Ultra 49 mm or `OM_Wear_xl_round`;
- CI: the changed workflows have never run (they need a push), and whether the fork has the runners.

## The closing run, after wave 4

One tester per platform runs every scenario of both first reports and of the waves on the smallest and the largest
watch, and fills the **parity table**, one row per behaviour:

| Behaviour | watchOS | Wear OS | Same? | If not: why, and what is proposed |
|---|---|---|---|---|

The verifier reads both reports; each row of C0 and C9 is then closed with the run that showed it, or carried over
by name. What the run finds goes back to a coder in the lane it belongs to, and only those paths are rerun.

## Decided by the owner on 2026-12-21

- Two workout kinds only: a walk and a ride. No hike as a kind (its menu entry, preset, Health kind and the
  auto-pause exception go); following a hiking trail or a track on foot is a walk. Hiking trails as map content stay.
  A walk and a hike are the same: the walk keeps the hike's fields (climb, height, descent, time to sunset) beside
  its own, from one definition in the core.
- Planned for later, not in C: a carried load (a backpack's weight) for walks, changing the energy spent.

## To settle with the owner, not blocking wave 1

- The ruler stays (a measuring tool, not a route) unless told otherwise.
- The subway layer of the map (the rail lines of the transit data): a layer, not a route. Kept until told; it is the
  natural next thing to remove with transit.
- "Every platform" in C10 is read as both watches; the phone apps keep their routes, only what they send changes.
