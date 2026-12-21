# wearable_tests: the parity harness

The owner's parity (docs/WEARABLES_PLAN_C.md): one recorded outing gives the same figures and events on both watches.
A workout's journal (`activity_journal`) is every input of the outing as it came, so the same file is a field log, a
recovery and a test fixture.

## What proves what

| Test | Proves | Runs |
|---|---|---|
| `parity_tests.cpp` | each fixture replays through the core to its `<name>.expected`; the same outing run live through today's core gives the same; each fixture still holds what it is for | always |
| `wear_bridge_tests.cpp` | the Wear OS bridge's JNI functions (`WearSessionJni.cpp`, `WearRouterJni.cpp`, built for the host against the JDK's `jni.h`) return the core's values for each fixture, kept in `<name>.wear`; the rebuild, the hand-over and the recovery course pass through unchanged | with a JDK on the build machine, Debug |
| `SessionParityTest.kt` (`android/wear/src/test/.../core`) | `<name>.wear` read with the app's own layout constants (`SessionNative.Snapshot`, `.Summary`, the event and sample sizes) is `<name>.expected` | `:wear:testGoogleDebugUnitTest` |
| `watch_bridge_tests.mm` | the watchOS bridge (`MWMWatchRouter.mm`, built for the Mac) gives the core's values through its own classes for each fixture; the rebuild, the hand-over and the recovery course pass through unchanged | on macOS, Debug |
| `recovery_flow_tests.cpp` | the recovery flow both apps run on the core: nothing to adopt; Continue, Save, Delete; a second kill; a kill while saving | always |
| `resume_real_map_tests.cpp` | the resume line and the hand-over line on the real map's geometry | with `OMIM_ROUTE_MAP` |

Not proven here: the Swift and Kotlin code that calls the bridges (`Navigator.swift`, `Navigator.kt`, `Workout.kt`) and
the system's Health sessions; they stay for the devices. The watchOS bridge does not pass an event's time, the heart
rate and lap count of a snapshot, nor the pauses of a summary (Swift takes them from Health's session); those are
compared on Wear OS only.

Findings are tests of the right behaviour that fail today: they run with `WEARABLE_FINDINGS=1` and only log
otherwise (`Finding_*` in `parity_tests.cpp`).

## Fixtures

In `data/test_data/wearable/parity`: `<name>.journal` (the outing), `<name>.expected` (what the core replays it to: the
header, the snapshot at the end, the summary, the pauses, the laps by hand, the last sample and position, the events,
the progress; for `route_walk` the guidance's notices, banners and rebuilds), `<name>.wear` (what the Wear OS bridge
returns). Text, one line per value group, `none` for a value not known; compared within 1e-6 (wall times to the
millisecond).

| Fixture | The outing |
|---|---|
| `walk_stops` | a walk with a stop with the GPS silent, a pause and a lap by hand, a wait at a crossing with jitter |
| `ride` | a ride up a hill, a red light, down again; laps of a kilometer |
| `route_walk` | a guided walk: off the approach (a new approach built), the route's start, a detour beside the track (its way back shown), back on it, the finish |
| `kill_recover` | a walk killed in the middle, relaunched two minutes later, continued |
| `saving_stand` | battery saving: a walk, a stand of ten minutes with jitter then the GPS's rest, on again |
| `gps_lost` | the GPS lost for four minutes while the motion says moving (finding P-1) |

The outings are built by `parity_fixtures.cpp` with the GPS simulator (`gps_simulator.*`) through the core. After a
deliberate change of the core's rules, write them anew from the repository's root and read the diff of the
`.expected` files before committing it:

```bash
WEARABLE_REGENERATE_FIXTURE=1 build-claude/wearable_tests --filter='Parity_FixturesReplay.*|WearBridge_Fixtures.*'
```

## A field log as a fixture

A journal exists while an outing runs and after a kill; it is deleted once the summary is saved. To keep one, take the
file before ending the outing, or kill the app during it:

- watchOS: `workout.journal` in the app's Application Support folder (`Navigator.journalURL`); from a simulator,
  `xcrun simctl get_app_container <udid> app.organicmaps.watchkitapp data`, then `Library/Application Support/`.
- Wear OS: `workout.journal` in the app's files folder (`AppSession.kt`):
  `adb exec-out run-as <applicationId> cat files/workout.journal > field.journal` on a debug build.

Then:

1. Copy it to `data/test_data/wearable/parity/<name>.journal`. An outing killed and not recovered replays as it was
   at the kill (running, no End): that is a fixture of a recovery.
2. Add `<name>` to `FixtureNames()` in `parity_fixtures.cpp` and to `NAMES` in `SessionParityTest.kt`. A name with no
   outing in `Generate()` is a field log, taken as it is.
3. Write its `.expected` and `.wear` with the regeneration above, and read them: they are what today's core makes of
   the field log, so check its numbers against what the watch showed before committing them.
4. If it shows a defect, keep the fixture and add a `Finding_*` test of the right behaviour.

The journal's format is `activity_journal.hpp` (docs/wearables_review/12_journal_session_design.md §1): positions,
heart rate, pressure, the power plan, the motion, the progress along a followed line, the user's pauses and laps,
the wall-time anchors, all with their monotonic times. A field log holds no route: a guided outing's guidance can be
replayed only with its line, kept apart (the app's `workout.route`).
