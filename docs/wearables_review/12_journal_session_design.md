# 12. Design of `ActivityJournal` and `WorkoutSession`

Step 2 of `11_opus_specs.md` §4, written 2026-12-19 at `e7613419`. Signatures and formats only; the formulas are those
of 11 §2 and are cited, not repeated. Nothing was built. Read: 11, the V-01/05/10/12/28 rows of 09, `workout_events`,
`workout_route`, `workout_metrics`, `workout_analysis`, `power_policy`, and the two app excerpts named in the task.
New files: `libs/wearable/activity_journal.{hpp,cpp}`, `workout_session.{hpp,cpp}` and their `_tests.cpp`.

**Clocks today.** watchOS passes the wall clock everywhere (`CLLocation.timestamp`, `.now`, `Date` arithmetic in
`elapsedSeconds`, `setPaused`): a time sync mid-hike moves pauses and laps. Wear passes the monotonic clock
(`location.elapsedRealtimeNanos`, `SystemClock.elapsedRealtime()`), wall time only for the start, the end and the
Health samples. The design takes Wear's choice for both.

## 1. `ActivityJournal`

**Time base.** Every record carries `t`: milliseconds since the workout's start on the platform's monotonic clock that
keeps counting in sleep, `uint32` (49 days). Wall time appears only in the header and in `Anchor` records and never
enters a formula. Platforms pass raw monotonic seconds; the session subtracts its own offset.

**File.** One file, path given by the platform (`<files>/workout.journal`). It exists from the start to the saved
summary: its presence at launch is the unfinished workout. Little-endian, no padding, no checksum.

Header (`headerSize` lets a later version add fields; a reader rejects only a greater `version`):

| Offset | Field | Type | Notes |
|---|---|---|---|
| 0 | magic | 4 bytes | `OMAJ` |
| 4 | version | u8 | 1 |
| 5 | headerSize | u16 | from offset 0; records begin there |
| 7 | kind, vehicle | u8, u8 | `WorkoutKind`, `routing::VehicleType` |
| 9 | flags | u8 | bit 0 auto-pause on, bit 1 free workout (no route) |
| 10 | wallStartMs | i64 | Unix ms at `t = 0`, the first anchor |
| 18 | lapUnitMeters | f32 | 0: no distance laps |
| 22 | distanceFilter | u16 | the first `PowerPlan`'s filter, 0.1 m |
| 24 | routeId | u16 size + UTF-8 | empty for a free workout |

Record: `len u8` (payload bytes), `type u8`, `t u32`, payload. Unknown types are skipped by `len`. `0xFFFF` and
`INT16_MIN` mean unknown; values saturate one below.

| Type | Payload | Bytes with the 6-byte prefix |
|---|---|---|
| 1 Fix | lat, lon `i32` (deg × 1e7); altitude `f32` m as the OS gives it (NaN none); hAcc, vAcc `u16` 0.1 m; speed, speedAcc `u16` 0.01 m/s; course `u16` 0.01°; demAltitude `i16` m; demSlope `u8` % (255 none) | 31 |
| 2 HeartRate | `u16` 0.1 bpm | 8 |
| 3 Pressure | `u32` 0.1 Pa | 10 |
| 4 User | action `u8`: 1 ManualPause, 2 ManualResume, 3 Lap, 4 End | 7 |
| 5 Plan | distanceFilter `u16` 0.1 m | 8 |
| 6 Anchor | wallMs `i64`, flags `u8` (bit 0: written after a relaunch) | 15 |

Type 0 is invalid, so a zero-filled tail ends the read. The DEM height and slope at the fix are inputs the bridge fills
from the map (they cannot be recomputed in a test without maps); 11 §2 "Altitude" needs them, so they are in the
format now and no version bump follows in step 4. Size: 8 h at 1 Hz is 0.89 MB of fixes; a 1 Hz barometer adds
0.29 MB, so platforms deliver pressure at 1 Hz at most.

```cpp
namespace wearable::activity_journal
{
uint8_t constexpr kVersion = 1;
uint32_t constexpr kFlushIntervalMs = 30'000;

struct Header { WorkoutKind m_kind; routing::VehicleType m_vehicle; bool m_autoPause; bool m_isFree;
                int64_t m_wallStartMs; double m_lapUnitMeters; double m_distanceFilterMeters; std::string m_routeId; };
struct Fix { double m_lat, m_lon; std::optional<double> m_altitude, m_horizontalAccuracy, m_verticalAccuracy,
             m_speed, m_speedAccuracy, m_course, m_demAltitude, m_demSlope; };
struct HeartRate { double m_bpm; };
struct Pressure { double m_pascals; };
enum class UserAction : uint8_t { ManualPause = 1, ManualResume, Lap, End };
struct Plan { double m_distanceFilterMeters; };
struct Anchor { int64_t m_wallMs; bool m_isRelaunch; };
struct Record { uint32_t m_timeMs; std::variant<Fix, HeartRate, Pressure, UserAction, Plan, Anchor> m_data; };

struct Contents { Header m_header; std::vector<Record> m_records;
                  uint64_t m_validBytes;  // The end of the last whole record: a writer reopening truncates to it.
                  bool m_hasTornTail; };
// None without a file, with a wrong magic or a greater version. Stops silently at the first incomplete or type 0
// record: a torn tail is expected. Never throws on the records.
std::optional<Contents> Read(std::string const & path);

class Writer
{
public:
  static std::unique_ptr<Writer> Create(std::string const & path, Header const & header);  // truncates, flushes
  static std::unique_ptr<Writer> Reopen(std::string const & path, uint64_t validBytes);
  // Buffers the record in memory and returns it as a reader will decode it (quantized).
  Record Append(Record const & record);
  // One write of the buffer, then a sync to the disk. Append calls it itself for User and Anchor records and when
  // kFlushIntervalMs of record time passed since the last one, writing an Anchor first.
  void Flush(int64_t wallNowMs);
};
}  // namespace wearable::activity_journal
```

To check when implementing: that `FileWriter` can append and that its `Flush` reaches the disk (`fsync`), not only the
C library's buffer; a dead battery is one of V-01's cases.

## 2. `WorkoutSession`

**The rule that makes replay equal live:** every input becomes a `Record` first, `Writer::Append` quantizes it, and the
one private `Apply(Record)` consumes the quantized record. `Replay` calls the same `Apply`. `Tick` is not journaled, so
it may only fire events whose effective time is fixed by records (the silent pause is dated at the last fix), and
`Apply` runs the same deadline check with the record's `t` before applying it. Snapshot values that depend on `now`
(elapsed time, current speed going stale) are pure functions of the state and `now`.

```cpp
namespace wearable
{
class WorkoutSession
{
public:
  struct Config { WorkoutKind m_kind; routing::VehicleType m_vehicle; bool m_autoPause; bool m_isFree;
                  double m_lapUnitMeters; double m_distanceFilterMeters; std::string m_routeId; };
  enum class State : uint8_t { Running, AutoPaused, ManuallyPaused, Ended };
  struct Event
  {
    enum class Type : uint8_t { Paused, Resumed, Lap, BackAtStart };
    Type m_type;
    double m_seconds;   // The effective session time, not the time it was noticed.
    bool m_byUser;      // A manual pause or a lap by hand.
    workout_events::Lap m_lap;
  };
  struct Snapshot
  {
    State m_state;
    double m_movingSeconds, m_totalSeconds, m_meters;
    std::optional<double> m_currentSpeed, m_averageSpeed;      // m/s; pace is 1000 / v on the platform's label
    std::optional<double> m_altitude, m_ascent, m_descent, m_heartRate;
    int m_lapCount;
  };
  struct TrackPoint { double m_lat, m_lon; std::optional<double> m_altitude; double m_seconds; };
  struct Summary
  {
    int64_t m_wallStartMs, m_wallEndMs;
    double m_movingSeconds, m_totalSeconds, m_meters;
    std::optional<double> m_ascent, m_descent, m_averageHeartRate, m_maxHeartRate;
    std::vector<WorkoutPoint> m_samples;                  // for workout_analysis: splits, zones, terrain
    std::vector<TrackPoint> m_track;                      // the positions WorkoutRouteFilter kept
    std::vector<workout_events::Lap> m_handLaps;
    std::vector<std::pair<double, double>> m_pauses;      // session seconds, auto and manual
  };

  // An empty journalPath: nothing is written (tests).
  WorkoutSession(Config const & config, std::string const & journalPath, double monoNow, int64_t wallNowMs);
  // The state the records lead to; writes nothing, leaves no events.
  static std::unique_ptr<WorkoutSession> Replay(activity_journal::Contents const & contents);
  // Read, truncate the torn tail, Replay, append Anchor{relaunch}, go on writing. None without a usable journal.
  static std::unique_ptr<WorkoutSession> Recover(std::string const & journalPath, double monoNow, int64_t wallNowMs);

  void OnFix(double mono, activity_journal::Fix const & fix);
  void OnHeartRate(double mono, double bpm);
  void OnPressure(double mono, double pascals);
  void OnPowerPlan(double mono, PowerPlan const & plan);   // only the distance filter is used and journaled
  void SetPaused(double mono, bool paused);                // by the user
  workout_events::Lap MarkLap(double mono);
  void End(double mono, int64_t wallNowMs);                // writes End, flushes; the platform deletes the file
  void Tick(double monoNow, int64_t wallNowMs);            // each second with the screen on, else at the deadline

  Snapshot GetSnapshot(double monoNow) const;
  std::vector<Event> TakeEvents();
  std::optional<double> GetNextDeadline() const;           // monotonic seconds of the next silent-pause check
  Summary GetSummary() const;
  int64_t ToWallMs(double sessionSeconds) const;           // by the latest anchor, for Health's pause events
};
}  // namespace wearable
```

Not thread-safe: the platform calls it on one queue. Energy and steps stay with the platform's sensors.

**Owns, with these changes** (all inside the core, 11 §2 by section name):

- `AutoPause`: gains `distanceFilterMeters` and `SetDistanceFilter(meters, now)` (re-arm), and `Update`/`Tick` return
  `struct Result { Event m_event; double m_time; double m_awayMeters; }`. Effective time: `m_slowSince` for a slow
  stop, the last fix for a silent one, the moved-back time for a resume ("Auto-pause", "Distance"). Not fed while
  the user's pause lasts; re-armed at the manual resume.
- `WorkoutRouteFilter`: the step gate of "Distance"; `Add(info, paused)` keeps no point and adds nothing while paused;
  `Resume(info, awayMeters)` adds `away`; `Restart()` after a manual pause (a gap in the way, no meters).
- `Laps`, `BackAtStart` (only when `m_isFree`): unchanged, fed moving time and meters when not paused.
- `workout_metrics::GetClimbs(points, deadBand)`: the dead band becomes a parameter ("Altitude").

**Replaces:** `workout_metrics::GetCurrentSpeed` (by "Current speed and pace", state kept in the session: the EMA and
a `(t, d)` window of 30 s); the platforms' pause clocks, tickers, sample recorders and live-value code (§5). New
private parts: `PauseClock` (moving time and the pause list), the sampler (a `WorkoutPoint` each 5 s or 25 m, today's
cadence), `AltitudeSource`. Until step 4 `AltitudeSource` keeps today's rule (GPS height when vAcc <= 20 m, else the
DEM height) behind one function; step 4 replaces its body with the barometer and changes nothing else.

## 3. Recovery

`Recover` treats the time between the last record and the relaunch as a pause: the anchor's `t` is the last record's
`t` plus the wall time passed since the last anchor, less the record time since it, floored at 0. This is the one use
of wall time, and it lands in paused time. A journal that ends with `End` recovers as `State::Ended`: the app crashed
while saving, so it saves the summary without asking.

**watchOS.** At launch, if the journal exists: `Recover`, then show Resume / Save / Discard. In
`WKApplicationDelegate.handleActiveWorkoutRecovery()` call `HKHealthStore.recoverActiveWorkoutSession` and re-attach
`associatedWorkoutBuilder()` and its `HKLiveWorkoutDataSource`; with no session returned (after a reboot) Save builds
the workout from the summary with `HKWorkoutBuilder` and `HKWorkoutRouteBuilder`. Monotonic clock: `ContinuousClock`
or `clock_gettime(CLOCK_MONOTONIC)`; a fix's time is the clock now less `Date.now - location.timestamp` clamped to
0…5 s, as `CLLocation` has no monotonic stamp. All API names here: to check in docs.

**Wear OS.** At the first activity start, if the journal exists: `Recover` over JNI, then the same three choices.
Resume starts `NavigationService` from the foreground (API 34+ refuses a location service started from the background)
and asks `ExerciseClient.getCurrentExerciseInfoAsync()`: with `OWNED_EXERCISE_IN_PROGRESS` set the update callback
again, else start a new exercise. `START_NOT_STICKY` stays. Clock: `SystemClock.elapsedRealtime()`, a fix's time is
`location.elapsedRealtimeNanos`. All API names here: to check in docs.

## 4. Tests

`activity_journal_tests.cpp`: round trip of every record type with unknown and saturated values; torn tail (cut the
file at every byte of the last two records: all whole records come back, `m_validBytes` is right, no throw); zero
tail; an unknown type skipped; wrong magic and a greater version rejected, a longer header accepted; `Reopen` after a
torn tail then append reads back whole; flush by record time and at once for User; 8 h at 1 Hz stays under 1 MB.

`workout_session_tests.cpp`, traces from `gps_simulator`:

- Replay equals live: a live run with 1 Hz ticks, then `Replay` of its journal: equal summary, snapshot and events.
  The same after cutting the journal at 20 offsets and feeding the rest.
- Recover: the gap is paused; a wall clock moved by an hour mid-workout changes no moving time and no lap; a
  journal ending in `End` gives `Ended`.
- Auto-pause: Saving (20 m) at 1 m/s and Low Power (10 m) at 0.6 m/s give no pause; a stop is dated at the last fix,
  a slow stop at `m_slowSince`; a plan change re-arms; bicycle bases; none while the user's pause lasts.
- Distance: 10 min standing with 3 m jitter at A = 10 m adds under 10 m; nothing while paused; a resume adds `away`
  and moves the resume time back, capped; a manual pause adds nothing; a confirmed jump is still not counted.
- Speed: none after `max(3 s, 2 D / v)` without a fix; a speed with accuracy over 1 m/s is ignored; 20 m/s has a
  value (V-12); without Doppler it decays to zero at a stop; average speed only while moving.
- Laps and the start: a unit lap keeps its interpolation, a hand lap, none while paused; back at the start told once.
- One committed journal with its expected summary, replayed by the core test and by each bridge's test (slices 4, 5).

## 5. Slices

Each from `wearables`, merged back `--no-ff`, compiling and tested alone, in this order.

| # | Branch | Content | Deletes |
|---|---|---|---|
| 1 | `wearables-core-activity-journal` | `activity_journal.*`, its tests | nothing |
| 2 | `wearables-core-workout-session` | `AutoPause` and `WorkoutRouteFilter` changes, `WorkoutSession` with pauses, distance, laps, sampling, journal, `Replay`, `Recover`; current speed still by `GetCurrentSpeed` | nothing in the apps; the old `AutoPause`/`Add` signatures (bridges adapted in the same commit, mechanically) |
| 3 | `wearables-core-live-speed` | "Current speed and pace" in the session; `GetClimbs` dead band | `workout_metrics::GetCurrentSpeed` and its bridge entries |
| 4 | `wearables-wearos-workout-session` | JNI for the session, `Workout.kt` as a thin caller, recovery at launch, the fixture test | `WorkoutClock`, the pause ticker and `SILENT_MS` in `WorkoutEvents.kt`, `Recorder`, the distance in the way class, `nativeCurrentSpeed`, `nativeClimbs` |
| 5 | `wearables-watchos-workout-session` | ObjC++ wrapper, `Navigator` as a thin caller, recovery at launch | `pausedSeconds`/`pauseStart`/`pauseTicker`, `setUpWorkoutEvents`, `handleWorkoutEvents`, `updateLiveValues`, `record`, `WatchAutoPause`/`WatchLaps`/`WatchBackAtStart`, `WorkoutSummary.climbs`, the recorder's sampling |

Slices 4 and 5 wait until the three sessions now editing `android/wear`, `iphone/Watch` and the bridges are merged.
Step 4 of 11 (barometer, arrival, `cumAscent`) follows slice 3 in the same core files and needs no format change.

## 6. Open questions for the owner

1. The time between a crash and the relaunch is counted as a pause. Agreed, or should it count as workout time?
2. Summary distance (README decision 3): the session always computes its own. Proposal: show ours on both watches
   and let HealthKit keep its own figure inside Health.
3. After a reboot there is no HealthKit session to recover. Should Save write a new workout to Health built from the
   journal (proposed), or keep the outing only in the app's history?
4. Keep finished journals as field logs? They hold positions. Proposal: delete on save; keep the last five only
   under a debug setting.
5. After a relaunch, always ask Resume / Save / Discard (proposed), or resume silently when the gap is short?
