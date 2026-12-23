# wearable_tests: the parity harness

The owner's parity (docs/WEARABLES_PLAN_C.md): one recorded outing gives the same figures and events on both watches.
A workout's journal (`activity_journal`) is every input of the outing as it came, so the same file is a field log, a
recovery and a test fixture.

## What proves what

Each fixture is an outing run live through the core (`parity_fixtures.cpp`, the GPS simulator's positions). Its
expectation is what the core showed **live**: the snapshot each 10 s (as a screen reads it each second, the shown moving
time latched) with the outing the arrival's rests come from (`RestRatio::GetOuting`), every event as it was taken, the
header, the summary, every pause, lap by hand, sample and point of the way, the progress; on a guided outing the
guidance's state at every position, its arrival with the rests (the outing passed to it as both routers pass it) and its
rebuilds.

| Test | Proves |
|---|---|
| `Parity_ExpectationsAreTheLiveRun` | the committed `.expected` is what today's core shows live for the outing |
| `Parity_JournalDrivenThroughTheCoreIsTheLiveRun` | the journal driven record by record through the core's calls (`Drive`, the same driver as the bridges') shows the same; the guidance fed the journal's positions too |
| `Parity_ReplayIsTheLiveRun` | a replay of the journal cut at every probe (what a recovery sees) shows the live snapshot and outing, so a recovery gives the same arrival; the whole replay the live events and every final value |
| `Parity_TornTailIsCutOff` | a journal killed in a record is read without it and recovered with its tail cut |
| `WearBridge_FixturesDrivenAsTheCore` | the Wear OS bridge's JNI functions (`WearSessionJni.cpp`, built for the host against the JDK's `jni.h`) driven as `Workout.kt` calls them show the same; `track_walk` also through the router's JNI as `Guide.kt` calls it; the raw values kept in `<name>.wear` |
| `SessionParityTest.kt` (`android/wear/src/test/.../core`) | `<name>.wear` read with the app's layout constants and `NavigationState.read` is `<name>.expected` |
| `WatchBridge_FixturesDrivenAsTheCore` | the watchOS bridge (`MWMWatchRouter.mm`, built for the Mac) driven as `Navigator.swift` calls it shows the same; its guidance states' conversion (`MWMWatchNavigationState`) on the guided fixtures |
| `SidePanel_FixtureIsTheCore`, `*Bridge_SidePanelIsTheCore`, `SidePanelParityTest.kt` | the side panel and the notices: the core, both bridges and Kotlin's layouts give the committed answer to each input of `side_panel.expected` (every row and missing value, every state of the map, and the minutes of five outings) |
| `EnumNames_FixtureIsTheCore`, `EnumNamesTest.kt` | the enums Kotlin follows by number have the core's entries in the core's order (`enums.expected`); the Objective-C ones are compared entry by entry as they are compiled |
| `*Bridge_RebuildIsTheCore`, `*Bridge_HandOverAndResumeAreTheCore` | the rebuild, the hand-over line and the recovery's course pass through both bridges unchanged |
| `*Bridge_CardsFollowTheWayBack` | the cards through both bridges for a session: Back enabled as `GetBackChoices` tells |
| `RecoveryFlow_*` | the recovery flow both apps run on the core: nothing to adopt; Continue, Save, Delete; a second kill; a kill while saving |
| `ResumeRealMap_*` | the resume and hand-over lines on the real map's geometry, committed as `real_walk.line` (no map needed) |

What a bridge does not tell is left out on both sides, named in its test (`kUntold`): on Wear OS the header's way of
travel, auto-pause and distance filter, and the pauses' session seconds (it tells their wall times); on watchOS also a
snapshot's heart rate and laps' count, an event's time, the summary's times (its snapshot tells them; the paused time
is checked against them), the pauses (Health's session keeps its own) and a sample's wall time.

Not proven here: the Swift and Kotlin code around the bridges (`Navigator.*`, `Workout.kt`, `Guide.kt`) beyond the
calls the tests make as they do, the system's Health sessions and the screens; on watchOS the router's own `update:`
and its pace (it needs a map object), on Wear OS the guidance of a route with an approach or by the roads (its router
builds those from maps). They stay for the devices.

Each bridge test lists in its header comment the mutations of the bridge that were tried and failed it.

## Findings

Tests of the right behaviour that fail today run with `WEARABLE_FINDINGS=1`; without it they log the finding.

- R-1, fixed: the moving time shown live is latched each second, a replay's at the records; a stop told late and dated
  back is followed in the journal by the time shown until then (`activity_journal::Shown`), so a replay cut anywhere
  shows what was shown. After a kill only the time shown since the last record (at most kAliveSeconds) is not kept.
- R-2, fixed (`Parity_RelaunchPauseIsTold`): the pause of a relaunch is told to the app as a Paused event at the kill.
- R-3, fixed (`Parity_WithdrawnPauseIsTold`): a pause the silence began and returning positions withdrew is told as
  Paused, then Withdrawn; the replay derives both from the same records, so it lists them as the live run did.

## Fixtures

`data/test_data/wearable/parity`: `<name>.journal`, `<name>.expected`, `<name>.wear`, and `real_walk.line`. Text, one
line per value group, `none` for a value not known (a NaN fails); compared within 1e-6 relative, wall times to the
millisecond.

| Fixture | The outing |
|---|---|
| `walk_stops` | a walk with a stop with the GPS silent, a pause and a lap by hand, a wait at a crossing with jitter |
| `ride` | a ride up a hill, a red light, down again; laps of a kilometer |
| `route_walk` | a guided walk: off the approach (a new approach built), the route's start, a detour beside the track (its way back shown), back on it, the finish |
| `road_reroute` | a route by the roads, off it: rebuilt from the user (again while the walker keeps off it), the finish |
| `track_walk` | a track entered at the user, a detour beside it, back, its end (also driven through the Wear OS router) |
| `kill_recover` | a walk killed in the middle, relaunched two minutes later, continued |
| `torn_tail` | a walk killed while a position was written: the last record torn |
| `saving_stand` | battery saving: a walk, a stand of ten minutes with jitter then the GPS's rest, on again |
| `gps_lost` | the GPS lost for four minutes while the motion says moving: auto-paused 15 s in, the pause withdrawn when positions come back (no rest) |
| `baro_walk` | a walk with the barometer: up a hill, a stand while the weather falls 1 hPa (no climb), down with the sensor silent for 150 s (the GPS's heights count meanwhile); the terrain's height under each position |
| `back_walk` | a walk with three marks, one told twice at its spot, the GPS lost for five minutes, a kill and 150 m not recorded: the marks kept, what Back offers, the ways back to each with their breaks |
| `walk_rests` | a guided walk with rests: a pause by hand of 5 min, a stop at a corner the motion tells still, a lunch of 20 min by hand (a rest of 15); the arrival counts them |

After a deliberate change of the core's rules, write them anew and read the diff of the `.expected` files before
committing it. Nothing is written without the variable, which names the repository's root; with `OMIM_ROUTE_MAP` the
real-map walk's line is built anew from the map:

```bash
WEARABLE_REGENERATE_FIXTURE=$PWD OMIM_ROUTE_MAP=<path to Austria_Carinthia.mwm> build-claude/wearable_tests --filter='Parity_ExpectationsAreTheLiveRun|ResumeRealMap_GoesOn.*'
WEARABLE_REGENERATE_FIXTURE=$PWD build-claude/wearable_tests --filter='WearBridge_Fixtures.*'
WEARABLE_REGENERATE_FIXTURE=$PWD build-claude/wearable_tests --filter='SidePanel_FixtureIsTheCore|EnumNames.*'
```

## A field log as a fixture

A journal exists while an outing runs and after a kill; it is deleted once the summary is saved. To keep one, take the
file before ending the outing, or kill the app during it:

- watchOS: `workout.journal` in the app's Application Support folder (`Navigator.journalURL`); from a simulator,
  `xcrun simctl get_app_container <udid> app.organicmaps.watchkitapp data`, then `Library/Application Support/`.
- Wear OS: `workout.journal` in the app's files folder (`AppSession.kt`):
  `adb exec-out run-as <applicationId> cat files/workout.journal > field.journal` on a debug build.

Then copy it to `data/test_data/wearable/parity/<name>.journal`, add `<name>` to `FixtureNames()` and to `NAMES` in
`SessionParityTest.kt`, and regenerate. A field log has no live run here: its expectation is its journal driven
through the core's calls (a relaunch in it is a kill and a recovery), so check its numbers against what the watch
showed before committing it. A field log holds no route: its guidance is not replayed.

## In CI

The tests need no map, no device and no Debug build. The Wear OS bridge test needs a JDK's headers: without them the
configuration warns, and fails when the `CI` variable is set. The repository's workflows decide when they run (the
report of 3B names the paths they leave out).
