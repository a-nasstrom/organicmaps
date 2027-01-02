#include "testing/testing.hpp"

#include "wearable/map_matching.hpp"
#include "wearable/wearable_tests/gps_simulator.hpp"
#include "wearable/workout_analysis.hpp"
#include "wearable/workout_route.hpp"
#include "wearable/workout_session.hpp"

#include "indexer/data_source.hpp"
#include "platform/platform.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>

#include <unistd.h>
#include <fstream>
#include <iterator>
#include <random>

namespace workout_session_tests
{
using namespace wearable;
using namespace wearable::activity_journal;
using State = WorkoutSession::State;
using EventType = WorkoutSession::Event::Type;

double constexpr kLat = 46.62;
double constexpr kLon = 14.30;
double constexpr kMonoStart = 5000;
int64_t constexpr kWallStart = 1'766'000'000'000;

std::string TempPath(std::string const & name)
{
  auto const path = std::filesystem::temp_directory_path() /
                    ("wearable_session_" + std::to_string(getpid()) + "_" + name + ".journal");
  std::filesystem::remove(path);
  return path.string();
}

// A position some meters east and north of the start.
Fix At(double east, double north, std::optional<double> speed = {}, double accuracy = 5)
{
  Fix fix;
  fix.m_lat = kLat + north / 111'320.0;
  fix.m_lon = kLon + east / (111'320.0 * std::cos(kLat * M_PI / 180));
  fix.m_horizontalAccuracy = accuracy;
  fix.m_altitude = 500 + east * 0.05;
  fix.m_verticalAccuracy = 8;
  if (speed)
  {
    fix.m_speed = *speed;
    fix.m_speedAccuracy = 0.3;
  }
  return fix;
}

// What a workout is fed: at seconds since its start.
struct Input
{
  enum class Kind
  {
    Fix,
    HeartRate,
    Plan,
    // The plan of a rest: coarse positions, none passed on.
    RestPlan,
    // The motion coprocessor: m_value 1 still, 0 moving, negative not known any more (its updates stopped).
    Motion,
    Pause,
    Resume,
    Lap,
  };
  double m_seconds = 0;
  Kind m_kind = Kind::Fix;
  Fix m_fix;
  double m_value = 0;
};

// A walk of 20 min: 10 min at 1.4 m/s, 3 min standing with the GPS silent, on again; the saving GPS from 15 min on
// (a position each 15 s), a pause by the user, a lap by hand. The heart each 5 s.
std::vector<Input> Walk()
{
  std::vector<Input> inputs;
  double east = 0;
  for (int t = 0; t <= 1200; ++t)
  {
    bool const standing = t >= 600 && t < 780;
    bool const userPause = t >= 1000 && t < 1060;
    if (!standing && !userPause && t > 0)
      east += 1.4;
    if (t % 5 == 0)
      inputs.push_back({double(t), Input::Kind::HeartRate, {}, 120.0 + (t % 60) / 6.0});
    if (t == 900)
      inputs.push_back({double(t), Input::Kind::Plan, {}, 20});
    if (t == 1000)
      inputs.push_back({double(t), Input::Kind::Pause, {}, 0});
    if (t == 1060)
      inputs.push_back({double(t), Input::Kind::Resume, {}, 0});
    if (t == 1100)
      inputs.push_back({double(t), Input::Kind::Lap, {}, 0});
    if (standing || userPause || (t >= 900 && t % 15 != 0))
      continue;
    // The GPS's error wanders by a meter or two.
    inputs.push_back({double(t), Input::Kind::Fix, At(east + 1.5 * std::sin(t * 0.1), 1.5 * std::cos(t * 0.07), 1.4)});
  }
  return inputs;
}

struct Run
{
  std::vector<WorkoutSession::Event> m_events;
};

// Feeds the inputs from `fromSeconds` up to `toSeconds`, with a tick each second, as a screen on.
void Feed(WorkoutSession & session, std::vector<Input> const & inputs, double fromSeconds, double toSeconds,
          double monoStart, int64_t wallStart, Run & run, double wallShiftAt = -1, int64_t wallShiftMs = 0)
{
  auto const wall = [&](double seconds)
  { return wallStart + std::llround(seconds * 1000) + (wallShiftAt >= 0 && seconds >= wallShiftAt ? wallShiftMs : 0); };
  size_t i = 0;
  for (double t = fromSeconds; t <= toSeconds; t += 1)
  {
    for (; i < inputs.size() && inputs[i].m_seconds <= t; ++i)
    {
      auto const & input = inputs[i];
      if (input.m_seconds < fromSeconds)
        continue;
      double const mono = monoStart + input.m_seconds;
      switch (input.m_kind)
      {
      case Input::Kind::Fix: session.OnFix(mono, input.m_fix); break;
      case Input::Kind::HeartRate: session.OnHeartRate(mono, input.m_value); break;
      case Input::Kind::Plan:
      case Input::Kind::RestPlan:
      {
        PowerPlan plan;
        plan.m_distanceFilterMeters = input.m_value;
        plan.m_location = input.m_kind == Input::Kind::RestPlan ? LocationAccuracy::Coarse : LocationAccuracy::Precise;
        session.OnPowerPlan(mono, plan);
        break;
      }
      case Input::Kind::Motion:
        session.OnMotion(mono, input.m_value < 0 ? std::nullopt : std::optional<bool>(input.m_value != 0));
        break;
      case Input::Kind::Pause: session.SetPaused(mono, true); break;
      case Input::Kind::Resume: session.SetPaused(mono, false); break;
      case Input::Kind::Lap: session.MarkLap(mono); break;
      }
    }
    session.Tick(monoStart + t, wall(t));
    for (auto & event : session.TakeEvents())
      run.m_events.push_back(event);
  }
}

WorkoutSession::Config WalkConfig()
{
  WorkoutSession::Config config;
  config.m_kind = WorkoutKind::Walk;
  config.m_vehicle = routing::VehicleType::Pedestrian;
  config.m_autoPause = true;
  config.m_isFree = true;
  config.m_lapUnitMeters = 500;
  config.m_distanceFilterMeters = 5;
  return config;
}

// The walk's live run into the journal at `path`.
std::unique_ptr<WorkoutSession> LiveWalk(std::string const & path, Run & run)
{
  auto session = std::make_unique<WorkoutSession>(WalkConfig(), path, kMonoStart, kWallStart);
  Feed(*session, Walk(), 0, 1200, kMonoStart, kWallStart, run);
  session->End(kMonoStart + 1200, kWallStart + 1'200'000);
  for (auto & event : session->TakeEvents())
    run.m_events.push_back(event);
  return session;
}

size_t Count(std::vector<WorkoutSession::Event> const & events, EventType type, bool byUser)
{
  return std::count_if(events.begin(), events.end(),
                       [&](auto const & e) { return e.m_type == type && e.m_byUser == byUser; });
}

UNIT_TEST(WorkoutSession_LiveWalk)
{
  Run run;
  auto const session = LiveWalk("", run);
  auto const summary = session->GetSummary();
  // One silent stop, dated at the last position before it, and resumed by walking off; one pause by the user.
  TEST_EQUAL(Count(run.m_events, EventType::Paused, false), 1, (run.m_events));
  TEST_EQUAL(Count(run.m_events, EventType::Resumed, false), 1, (run.m_events));
  TEST_EQUAL(Count(run.m_events, EventType::Paused, true), 1, (run.m_events));
  TEST_EQUAL(Count(run.m_events, EventType::Lap, true), 1, (run.m_events));
  auto const silent = *std::find_if(run.m_events.begin(), run.m_events.end(),
                                    [](auto const & e) { return e.m_type == EventType::Paused; });
  TEST_EQUAL(silent.m_seconds, 599.0, ());
  TEST_EQUAL(summary.m_pauses.size(), 2, (summary.m_pauses));
  // Standing 3 min and the user's minute: 4 min paused, the resume moved back by the way off the stop.
  TEST_ALMOST_EQUAL_ABS(summary.m_totalSeconds - summary.m_movingSeconds, 240.0, 3.0, (summary.m_pauses));
  TEST_ALMOST_EQUAL_ABS(summary.m_totalSeconds, 1200.0, 1e-9, ());
  // 1.4 m/s over 960 s of walking, less the 21 m from the last position before the user's pause to the first after
  // it: a gap in the way.
  TEST_ALMOST_EQUAL_ABS(summary.m_meters, 1323.0, 10.0, ());
  TEST_EQUAL(summary.m_handLaps.size(), 1, ());
  TEST_GREATER(Count(run.m_events, EventType::Lap, false), 1, ());
  TEST(summary.m_ascent && *summary.m_ascent > 50, (summary.m_ascent));
  TEST(summary.m_averageHeartRate && summary.m_maxHeartRate, ());
  TEST_EQUAL(summary.m_wallStartMs, kWallStart, ());
  TEST_EQUAL(summary.m_wallEndMs, kWallStart + 1'200'000, ());
  TEST_EQUAL(session->GetState(), State::Ended, ());
  // The samples dated back to the session's time: past each pause by its length.
  double paused = 0;
  for (auto const & [from, to] : summary.m_pauses)
  {
    double const movingAtPause = from - paused;
    TEST_ALMOST_EQUAL_ABS(session->GetSessionSecondsAtMoving(movingAtPause), from, 1e-9, ());
    paused += to - from;
    TEST_ALMOST_EQUAL_ABS(session->GetSessionSecondsAtMoving(movingAtPause + 1), to + 1, 1e-9, ());
  }
  TEST_ALMOST_EQUAL_ABS(session->GetSessionSecondsAtMoving(summary.m_movingSeconds), 1200.0, 1e-9, ());
}

// The journal of the live run replays to the same summary, snapshot and events.
UNIT_TEST(WorkoutSession_ReplayEqualsLive)
{
  auto const path = TempPath("replay");
  Run run;
  auto const live = LiveWalk(path, run);
  auto const contents = Read(path);
  TEST(contents, ());
  TEST(!contents->m_hasTornTail, ());
  std::vector<WorkoutSession::Event> events;
  auto const replay = WorkoutSession::Replay(*contents, &events);
  TEST_EQUAL(replay->GetSummary(), live->GetSummary(), ());
  TEST_EQUAL(replay->GetSnapshot(0), live->GetSnapshot(kMonoStart + 2000), ());
  TEST_EQUAL(events, run.m_events, ());
  std::filesystem::remove(path);
}

// A replayed snapshot equals the live one; its shown time holds what each record would have shown, at least the live
// one, which looked only at this time.
void TestReplayed(WorkoutSession::Snapshot replayed, WorkoutSession::Snapshot const & live)
{
  TEST_GREATER_OR_EQUAL(replayed.m_shownMovingSeconds, live.m_shownMovingSeconds, ());
  replayed.m_shownMovingSeconds = live.m_shownMovingSeconds;
  TEST_EQUAL(replayed, live, ());
}

// Mid-walk, the journal's state equals the live one at the same time: snapshots are pure functions of the state.
UNIT_TEST(WorkoutSession_ReplayEqualsLiveMidway)
{
  auto const path = TempPath("midway");
  auto const inputs = Walk();
  for (double const stop : {300.0, 610.0, 620.0, 700.0, 781.0, 950.0, 1030.0})
  {
    Run run;
    auto live = std::make_unique<WorkoutSession>(WalkConfig(), path, kMonoStart, kWallStart);
    Feed(*live, inputs, 0, stop, kMonoStart, kWallStart, run);
    auto const liveSnapshot = live->GetSnapshot(kMonoStart + stop);
    auto const liveSummary = live->GetSummary();
    live.reset();  // Flushes, as the kill that follows a flush.
    auto const contents = Read(path);
    TEST(contents, ());
    auto const replay = WorkoutSession::Replay(*contents);
    // The replay's clock starts at 0.
    TestReplayed(replay->GetSnapshot(stop), liveSnapshot);
    TEST_EQUAL(replay->GetSummary().m_meters, liveSummary.m_meters, (stop));
    TEST_EQUAL(replay->GetSummary().m_samples, liveSummary.m_samples, (stop));
  }
  std::filesystem::remove(path);
}

// Cut at 20 offsets, recovered there and fed the rest: no throw, the way and the time close to the whole walk's.
UNIT_TEST(WorkoutSession_CutAndRecover)
{
  auto const path = TempPath("cut");
  Run run;
  auto const whole = LiveWalk(path, run)->GetSummary();
  std::ifstream file(path, std::ios::binary);
  std::vector<uint8_t> const bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  auto const inputs = Walk();
  for (size_t i = 1; i <= 20; ++i)
  {
    size_t const size = 100 + (bytes.size() - 100) * i / 21 + i % 7;
    {
      std::ofstream cut(path, std::ios::binary | std::ios::trunc);
      cut.write(reinterpret_cast<char const *>(bytes.data()), static_cast<std::streamsize>(size));
    }
    auto const contents = Read(path);
    TEST(contents, (size));
    double const lastSeconds = contents->m_records.empty() ? 0 : contents->m_records.back().m_timeMs / 1000.0;
    // Relaunched at once on a restarted monotonic clock, the wall clock as it was.
    double const mono = 50;
    auto session = WorkoutSession::Recover(path, mono, kWallStart + std::llround(lastSeconds * 1000));
    TEST(session, (size));
    TEST_EQUAL(session->GetState(), State::ManuallyPaused, (size));
    session->SetPaused(mono, false);
    Run rest;
    Feed(*session, inputs, std::floor(lastSeconds) + 1, 1200, mono - lastSeconds, kWallStart, rest);
    session->End(mono - lastSeconds + 1200, kWallStart + 1'200'000);
    auto const summary = session->GetSummary();
    // The last position 15 s before the end, as the silence's stop on foot: told at the last second or not, so the
    // workout ends at the end or where that stop began.
    TEST_LESS_OR_EQUAL(summary.m_totalSeconds, whole.m_totalSeconds + 1, (size));
    TEST_GREATER_OR_EQUAL(summary.m_totalSeconds, whole.m_totalSeconds - 16, (size));
    TEST_LESS_OR_EQUAL(summary.m_movingSeconds, whole.m_movingSeconds + 1, (size));
    // The step over the relaunch is not counted: up to a minute of walking at most (the user's pause).
    TEST_ALMOST_EQUAL_ABS(summary.m_meters, whole.m_meters, 90.0, (size));
    TEST_LESS_OR_EQUAL(summary.m_meters, whole.m_meters + 1, (size));
    // Recovered once more after the end: the same.
    auto const again = WorkoutSession::Recover(path, 0, 0);
    TEST(again, ());
    TEST_EQUAL(again->GetState(), State::Ended, ());
    TEST_EQUAL(again->GetSummary(), summary, (size));
  }
  std::filesystem::remove(path);
}

// Killed 10 min in, relaunched an hour later after a reboot: the hour is a pause, the user goes on.
UNIT_TEST(WorkoutSession_RecoverGapIsPaused)
{
  auto const path = TempPath("gap");
  auto const inputs = Walk();
  Run run;
  {
    WorkoutSession live(WalkConfig(), path, kMonoStart, kWallStart);
    Feed(live, inputs, 0, 300, kMonoStart, kWallStart, run);
    // Killed: the destructor's flush stands for the last periodic one.
  }
  int64_t const relaunchWall = kWallStart + 300'000 + 3'600'000;
  auto session = WorkoutSession::Recover(path, 12 /* rebooted */, relaunchWall);
  TEST(session, ());
  auto snapshot = session->GetSnapshot(12);
  TEST_EQUAL(snapshot.m_state, State::ManuallyPaused, ());
  TEST_ALMOST_EQUAL_ABS(snapshot.m_totalSeconds, 3900.0, 1.0, ());
  TEST_ALMOST_EQUAL_ABS(snapshot.m_movingSeconds, 300.0, 1.0, ());
  // The relaunch's pause is told (finding R-2), from the last record before the kill.
  auto const events = session->TakeEvents();
  TEST_EQUAL(events.size(), 1, ());
  TEST_EQUAL(events.front().m_type, WorkoutSession::Event::Type::Paused, ());
  TEST_ALMOST_EQUAL_ABS(events.front().m_seconds, 300.0, 1.0, ());
  // Health's times by the relaunch's anchor.
  TEST_EQUAL(session->ToWallMs(snapshot.m_totalSeconds), relaunchWall, ());
  TEST_EQUAL(session->ToWallMs(100), kWallStart + 100'000, ());

  session->SetPaused(12, false);
  for (int t = 1; t <= 60; ++t)
    session->OnFix(12 + t, At(420 + 1.4 * t, 0, 1.4));
  session->End(72, relaunchWall + 60'000);
  auto const summary = session->GetSummary();
  TEST_ALMOST_EQUAL_ABS(summary.m_movingSeconds, 360.0, 1.0, ());
  TEST_ALMOST_EQUAL_ABS(summary.m_totalSeconds, 3960.0, 1.0, ());
  TEST_EQUAL(summary.m_wallEndMs, relaunchWall + 60'000, ());
  TEST_EQUAL(summary.m_pauses.back(), std::make_pair(300.0, 3900.0), ());
  // The way restarts at the first position after the relaunch: the 0-420 m and 420-504 m are counted, not the gap.
  TEST_ALMOST_EQUAL_ABS(summary.m_meters, 420.0 + 1.4 * 59, 10.0, ());
  std::filesystem::remove(path);
}

// A journal that ends with End: killed while saving, recovered as ended.
UNIT_TEST(WorkoutSession_RecoverEnded)
{
  auto const path = TempPath("ended");
  Run run;
  auto const summary = LiveWalk(path, run)->GetSummary();
  auto const recovered = WorkoutSession::Recover(path, 1, kWallStart + 5'000'000);
  TEST(recovered, ());
  TEST_EQUAL(recovered->GetState(), State::Ended, ());
  TEST_EQUAL(recovered->GetSummary(), summary, ());
  TEST(!WorkoutSession::Recover(TempPath("none"), 1, 1), ());
  std::filesystem::remove(path);
}

// The wall clock set an hour on mid-walk (a sync from the phone): no change in the moving time or the laps.
UNIT_TEST(WorkoutSession_WallClockJump)
{
  auto const inputs = Walk();
  Run plain;
  WorkoutSession a(WalkConfig(), "", kMonoStart, kWallStart);
  Feed(a, inputs, 0, 1200, kMonoStart, kWallStart, plain);
  Run shifted;
  WorkoutSession b(WalkConfig(), "", kMonoStart, kWallStart);
  Feed(b, inputs, 0, 1200, kMonoStart, kWallStart, shifted, 500, 3'600'000);
  TEST_EQUAL(a.GetSnapshot(kMonoStart + 1200), b.GetSnapshot(kMonoStart + 1200), ());
  TEST_EQUAL(plain.m_events, shifted.m_events, ());
  TEST_EQUAL(a.GetSummary().m_handLaps, b.GetSummary().m_handLaps, ());
}

// The saving GPS for a walker at 1 m/s and the low power one at 0.6 m/s: positions each 20 s and 17 s, no pause.
UNIT_TEST(WorkoutSession_NoPauseWithDistanceFilter)
{
  for (auto const [filter, speed] : {std::pair{20.0, 1.0}, std::pair{10.0, 0.6}})
  {
    auto config = WalkConfig();
    config.m_distanceFilterMeters = filter;
    WorkoutSession session(config, "", 0, kWallStart);
    double const step = filter / speed;
    double next = 0;
    for (int t = 0; t < 900; ++t)
    {
      if (t >= next)
      {
        session.OnFix(t, At(speed * t, 0, speed));
        next += step;
      }
      session.Tick(t, kWallStart + t * 1000);
    }
    auto const events = session.TakeEvents();
    TEST_EQUAL(Count(events, EventType::Paused, false), 0, (filter, events));
    TEST_EQUAL(session.GetSnapshot(900).m_state, State::Running, (filter));
  }
}

// A slow stop at its start; a plan change re-arms the wait; no auto-pause while the user's pause lasts.
UNIT_TEST(WorkoutSession_AutoPause)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  for (int t = 0; t < 60; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  // Slower than 0.5 m/s from 60 s: paused at 60 s, told at 68 s.
  for (int t = 60; t <= 70; ++t)
    session.OnFix(t, At(84 + 0.2 * (t - 60), 0, 0.2));
  auto events = session.TakeEvents();
  TEST_EQUAL(events.size(), 1, (events));
  TEST_EQUAL(events[0].m_seconds, 60.0, ());
  TEST_EQUAL(session.GetState(), State::AutoPaused, ());
  // Off again: two fast positions.
  session.OnFix(71, At(90, 0, 1.4));
  session.OnFix(72, At(95, 0, 1.4));
  events = session.TakeEvents();
  TEST_EQUAL(events.size(), 1, (events));
  TEST_EQUAL(events[0].m_type, EventType::Resumed, ());
  TEST_EQUAL(session.GetState(), State::Running, ());

  // The saving plan at 80 s, the last position at 72 s: the wait is 60 s from the change. Before it, the speed goes
  // at 72 + 2 * 20 m / v.
  PowerPlan plan;
  plan.m_distanceFilterMeters = 20;
  session.OnPowerPlan(80, plan);
  double const speedGoes = *session.GetNextDeadline(80);
  TEST_LESS(speedGoes, 140.0, ());
  TEST_ALMOST_EQUAL_ABS(speedGoes, 72 + 40 / *session.GetSnapshot(80).m_currentSpeed, 1e-9, ());
  TEST(!session.GetSnapshot(speedGoes + 0.1).m_currentSpeed, ());
  TEST_ALMOST_EQUAL_ABS(*session.GetNextDeadline(speedGoes + 0.1), 140.0, 1e-9, ());
  // The ticker of both watches: a little after the deadline; running, at least each kAliveSeconds.
  TEST_ALMOST_EQUAL_ABS(session.GetTickDelay(100), WorkoutSession::kAliveSeconds, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(session.GetTickDelay(139), 1.05, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(session.GetTickDelay(141), 0.05, 1e-9, ());
  for (int t = 81; t < 140; ++t)
    session.Tick(t, kWallStart);
  TEST(session.TakeEvents().empty(), ());
  // Due but not told: the snapshot shows the stop already.
  TEST_EQUAL(session.GetSnapshot(140.5).m_state, State::AutoPaused, ());
  session.Tick(141, kWallStart);
  events = session.TakeEvents();
  TEST_EQUAL(events.size(), 1, (events));
  TEST_EQUAL(events[0].m_seconds, 72.0, ());

  // The user's pause: standing for long tells nothing more.
  WorkoutSession user(WalkConfig(), "", 0, kWallStart);
  user.OnFix(0, At(0, 0, 1.4));
  user.SetPaused(1, true);
  for (int t = 2; t < 300; ++t)
  {
    user.OnFix(t, At(1.4, 0, 0));
    user.Tick(t, kWallStart);
  }
  events = user.TakeEvents();
  TEST_EQUAL(events.size(), 1, (events));
  TEST(events[0].m_byUser, ());
  TEST(!user.GetNextDeadline(300), ());
  TEST_EQUAL(user.GetSnapshot(300).m_meters, 0.0, ());

  // Bicycle: the silent stop at 10 s with the precise GPS.
  auto ride = WalkConfig();
  ride.m_vehicle = routing::VehicleType::Bicycle;
  WorkoutSession bike(ride, "", 0, kWallStart);
  bike.OnFix(0, At(0, 0, 6));
  TEST_ALMOST_EQUAL_ABS(*bike.GetNextDeadline(0), 3.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(*bike.GetNextDeadline(4), 10.0, 1e-9, ());
}

// The kind is the way of travel chosen: a walk or a ride, both following the auto-pause setting.
UNIT_TEST(WorkoutSession_KindIsTheWayOfTravel)
{
  using routing::VehicleType;
  using workout_session::GetKind;
  TEST_EQUAL(GetKind(VehicleType::Pedestrian), WorkoutKind::Walk, ());
  TEST_EQUAL(GetKind(VehicleType::Bicycle), WorkoutKind::Ride, ());
  // The numbers journals keep: 1 was the hike, retired.
  TEST_EQUAL(static_cast<int>(WorkoutKind::Walk), 0, ());
  TEST_EQUAL(static_cast<int>(WorkoutKind::Ride), 2, ());

  // The hardware buttons start the kind last chosen in the menu; a walk before any and for the retired hike.
  using workout_session::GetStartKind;
  TEST_EQUAL(GetStartKind(-1), WorkoutKind::Walk, ());
  TEST_EQUAL(GetStartKind(0), WorkoutKind::Walk, ());
  TEST_EQUAL(GetStartKind(1), WorkoutKind::Walk, ());
  TEST_EQUAL(GetStartKind(2), WorkoutKind::Ride, ());
  TEST_EQUAL(GetStartKind(3), WorkoutKind::Walk, ());

  for (auto const kind : {WorkoutKind::Walk, WorkoutKind::Ride})
  {
    auto config = WalkConfig();
    config.m_kind = kind;
    TEST(WorkoutSession(config, "", 0, kWallStart).GetHeader().m_autoPause, (kind));
    config.m_autoPause = false;
    TEST(!WorkoutSession(config, "", 0, kWallStart).GetHeader().m_autoPause, (kind));
  }
}

// Killed on the approach to the route's start: the journal of the header alone keeps the outing, still waiting for
// its route, nothing counted (C7).
UNIT_TEST(WorkoutSession_KilledOnTheApproach)
{
  auto const path = TempPath("approach");
  auto config = WalkConfig();
  config.m_isFree = false;
  config.m_routeId = "0;0;0;Hut";
  TEST(WorkoutSession::JournalWaiting(config, path, kWallStart), ());
  auto recovered = WorkoutSession::Recover(path, 100, kWallStart + 600'000);
  TEST(recovered, ());
  TEST(recovered->IsWaitingForRoute(), ());
  TEST_EQUAL(recovered->GetHeader().m_routeId, "0;0;0;Hut", ());
  TEST_EQUAL(recovered->GetSnapshot(100).m_meters, 0.0, ());
  // The session from the route's start writes anew: not waiting.
  {
    WorkoutSession started(config, path, 200, kWallStart + 700'000);
    started.OnFix(200, At(0, 0, 1.4));
  }
  auto again = WorkoutSession::Recover(path, 300, kWallStart + 800'000);
  TEST(again && !again->IsWaitingForRoute(), ());
}

// A recovered workout saved the next morning ends where it was left, not at the relaunch: it is not a day long in
// Health (review 2).
UNIT_TEST(WorkoutSession_SavedAfterARecoveryEndsAtTheKill)
{
  auto const path = TempPath("saved");
  auto config = WalkConfig();
  config.m_autoPause = false;
  {
    WorkoutSession session(config, path, 0, kWallStart);
    for (int t = 0; t <= 100; ++t)
      session.OnFix(t, At(1.4 * t, 0, 1.4));
  }
  // Relaunched 10 h later, saved at once.
  auto recovered = WorkoutSession::Recover(path, 50, kWallStart + 36'000'000);
  TEST(recovered, ());
  recovered->End(51, kWallStart + 36'001'000);
  auto const summary = recovered->GetSummary();
  TEST_ALMOST_EQUAL_ABS(static_cast<double>(summary.m_wallEndMs - summary.m_wallStartMs), 100'000.0, 1000.0, ());
  TEST_ALMOST_EQUAL_ABS(summary.m_movingSeconds, 100.0, 1.0, ());
  TEST_ALMOST_EQUAL_ABS(summary.m_totalSeconds, 100.0, 1.0, ());
}

// Ended while paused, the last sample has the height where the user stopped, however long ago, not the one here and
// now: the chart, the highest point and the climb go by it. A climb of 60 m in 10 min, the GPS 45 m above the terrain.
UNIT_TEST(WorkoutSession_EndedAtTheHeightOfTheStop)
{
  auto const pressureAt = [](double height) { return 101'325 * std::exp(-height / 8434); };
  auto const fixAt = [](double t, double height)
  {
    auto fix = At(1.4 * t, 0, t < 600 ? 1.4 : 0);
    fix.m_altitude = height;
    return fix;
  };
  // The last position at 596 s: no sample is due at it, the end makes one.
  int constexpr kStop = 599;
  for (bool const hasBarometer : {true, false})
  {
    auto const walk = [&](WorkoutSession & session)
    {
      for (int t = 0; t <= kStop; ++t)
      {
        double const height = 500 + 0.1 * t;
        if (hasBarometer)
          session.OnPressure(t, pressureAt(height));
        if (t % 4 != 0)
          continue;
        session.OnFix(t, fixAt(t, height + 45));
        session.OnTerrain(t, At(1.4 * t, 0).m_lat, At(1.4 * t, 0).m_lon, height);
      }
    };
    // Of the terrain, or of the GPS.
    double const top = hasBarometer ? 560 : 605;
    auto const check = [&](WorkoutSession const & session, std::string const & name)
    {
      auto const summary = session.GetSummary();
      TEST_ALMOST_EQUAL_ABS(*summary.m_samples.back().m_altitude, top, 1.5, (name, hasBarometer));
      auto const terrain = workout_analysis::GetTerrain(summary.m_samples);
      TEST_ALMOST_EQUAL_ABS(*terrain.m_maxAltitude, top, 1.5, (name, hasBarometer));
      TEST_ALMOST_EQUAL_ABS(*summary.m_ascent, 60.0, 5.0, (name, hasBarometer));
      TEST_LESS(*summary.m_descent, 1, (name, hasBarometer));
    };

    for (int const minutes : {5, 15})
    {
      WorkoutSession session(WalkConfig(), "", 0, kWallStart);
      walk(session);
      int const end = kStop + minutes * 60;
      for (int t = kStop + 1; t <= end; ++t)
      {
        if (hasBarometer)
          session.OnPressure(t, pressureAt(560));
        session.Tick(t, kWallStart + t * 1000);
      }
      session.End(end, kWallStart + end * 1000);
      check(session, std::to_string(minutes));
    }

    // Killed on the way, launched 10 h later at home, 400 m lower.
    auto const path = TempPath("height_of_stop");
    {
      WorkoutSession session(WalkConfig(), path, 0, kWallStart);
      walk(session);
    }
    auto recovered = WorkoutSession::Recover(path, 50, kWallStart + 36'600'000);
    TEST(recovered, ());
    for (int t = 50; t <= 120; ++t)
    {
      if (hasBarometer)
        recovered->OnPressure(t, pressureAt(160));
      recovered->OnFix(t, fixAt(kStop, 205));
    }
    recovered->End(121, kWallStart + 36'671'000);
    check(*recovered, "recovered");
    std::filesystem::remove(path);
  }
}

// A stop told late is dated back to its start: the moving time drops by its wait, the shown one does not, and holds
// until the moving time catches up (C0-8, wearos-2 N7).
UNIT_TEST(WorkoutSession_ShownTimeNeverRunsBack)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  for (int t = 0; t < 60; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  double lastShown = 0;
  for (int t = 60; t <= 120; ++t)
  {
    session.OnFix(t, At(84 + (t < 90 ? 0.2 * (t - 60) : 6 + 1.4 * (t - 90)), 0, t < 90 ? 0.2 : 1.4));
    auto const snapshot = session.GetSnapshot(t);
    TEST_GREATER_OR_EQUAL(snapshot.m_shownMovingSeconds, lastShown, (t));
    TEST_GREATER_OR_EQUAL(snapshot.m_shownMovingSeconds, snapshot.m_movingSeconds, (t));
    lastShown = snapshot.m_shownMovingSeconds;
  }
  // Paused back at 60 s with a wait of some 8 s, resumed: the moving time has caught up with what was shown.
  auto const end = session.GetSnapshot(120);
  TEST_LESS(end.m_movingSeconds, 120.0 - 25, ());
  TEST_ALMOST_EQUAL_ABS(end.m_shownMovingSeconds, end.m_movingSeconds, 1e-9, ());
}

// The same late stop, killed after it while standing and recovered: the shown time does not step back (review 5,
// P2-2), it is derived from the journal as it was shown.
UNIT_TEST(WorkoutSession_ShownTimeKeptAcrossARecovery)
{
  auto const path = TempPath("shown");
  double shown = 0;
  {
    WorkoutSession session(WalkConfig(), path, 0, kWallStart);
    for (int t = 0; t < 60; ++t)
      session.OnFix(t, At(1.4 * t, 0, 1.4));
    for (int t = 60; t <= 85; ++t)
    {
      session.OnFix(t, At(84 + 0.2 * (t - 60), 0, 0.2));
      shown = session.GetSnapshot(t).m_shownMovingSeconds;
    }
    TEST_GREATER(shown, session.GetSnapshot(85).m_movingSeconds + 3, ());
  }
  auto recovered = WorkoutSession::Recover(path, 500, kWallStart + 400'000);
  TEST(recovered, ());
  auto const snapshot = recovered->GetSnapshot(500);
  TEST_GREATER_OR_EQUAL(snapshot.m_shownMovingSeconds, shown - 1, ());
}

// A snapshot for a time ahead (watchOS's TimelineView draws a minute ahead with the wrist down) shows that time but
// is not latched: the shown time now is not one from the future (review 5, P2-2).
UNIT_TEST(WorkoutSession_FutureSnapshotIsNotLatched)
{
  auto config = WalkConfig();
  config.m_autoPause = false;
  WorkoutSession session(config, "", 0, kWallStart);
  for (int t = 0; t <= 30; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  auto const ahead = session.GetSnapshot(36, false /* isNow */);
  TEST_GREATER(ahead.m_shownMovingSeconds, 33, ());
  TEST_LESS(session.GetSnapshot(31).m_shownMovingSeconds, 32, ());
}

// A bike at a 40 s red light, the 5 m filter giving no position while it stands and the motion still saying moving
// (Wear OS's says still only 30-60 s after the last trigger): paused 10 s in by the silence, dated back to the
// arrival, as before; the positions come back at the light, so the pause stays (review 6 P1-1).
UNIT_TEST(WorkoutSession_RedLightWithTheMotionLagging)
{
  auto config = WalkConfig();
  config.m_kind = WorkoutKind::Ride;
  config.m_vehicle = routing::VehicleType::Bicycle;
  WorkoutSession session(config, "", 0, kWallStart);
  session.OnMotion(0, false);
  for (int t = 0; t <= 60; ++t)
    session.OnFix(t, At(5.0 * t, 0, 5.0));
  for (int t = 61; t < 100; ++t)
    session.Tick(t, kWallStart + t * 1000);
  auto const waiting = session.GetSnapshot(71);
  TEST_EQUAL(waiting.m_state, WorkoutSession::State::AutoPaused, ());
  TEST_ALMOST_EQUAL_ABS(waiting.m_movingSeconds, 60.0, 1.0, ());
  // Green: off again from the light.
  for (int t = 100; t <= 130; ++t)
    session.OnFix(t, At(300 + 5.0 * (t - 100), 0, 5.0));
  auto const riding = session.GetSnapshot(130);
  TEST_EQUAL(riding.m_state, WorkoutSession::State::Running, ());
  TEST_LESS(riding.m_movingSeconds, 130.0 - 35, ());
  TEST_EQUAL(session.GetSummary().m_pauses.size(), 1, ());
}

// A walk through a tunnel, the GPS silent for 2 min while the motion says walking: paused by the silence on the way
// (the screens told so), and when positions come back 168 m on, that pause is withdrawn: none in the end, the moving
// time and the way take the tunnel in (review 6 P1-1, finding P-1).
UNIT_TEST(WorkoutSession_TunnelWalk)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  session.OnMotion(0, false);
  for (int t = 0; t <= 60; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  for (int t = 61; t < 180; ++t)
    session.Tick(t, kWallStart + t * 1000);
  TEST_EQUAL(session.GetSnapshot(179).m_state, WorkoutSession::State::AutoPaused, ());
  for (int t = 180; t <= 240; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  auto const out = session.GetSnapshot(240);
  TEST_EQUAL(out.m_state, WorkoutSession::State::Running, ());
  TEST_ALMOST_EQUAL_ABS(out.m_movingSeconds, 240.0, 1.0, ());
  TEST_ALMOST_EQUAL_ABS(out.m_meters, 1.4 * 240, 10.0, ());
  TEST(session.GetSummary().m_pauses.empty(), ());
  // Told: the pause, then its withdrawal (finding R-3).
  auto const events = session.TakeEvents();
  TEST_EQUAL(events.size(), 2, ());
  TEST_EQUAL(events[0].m_type, WorkoutSession::Event::Type::Paused, ());
  TEST_EQUAL(events[1].m_type, WorkoutSession::Event::Type::Withdrawn, ());
  TEST_EQUAL(events[0].m_seconds, events[1].m_seconds, ());
}

// A bus taken during a walk: 3 km in 5 min with the GPS silent and the motion saying moving. Faster than a walk goes:
// Run report W7 (Wear OS): the workout's time counted while the first start's access questions were up. The watches
// begin a workout anew when the last question is answered unless it counted a way already (HasCountedWay).
UNIT_TEST(WorkoutSession_HasCountedWay)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  TEST(!session.HasCountedWay(), ());
  session.OnFix(1, At(0, 0, 0.0));
  session.OnFix(5, At(1, 0, 0.0));
  TEST(!session.HasCountedWay(), ("Standing: no way"));
  for (int t = 6; t < 30; ++t)
    session.OnFix(t, At(1.4 * (t - 5), 0, 1.4));
  TEST(session.HasCountedWay(), ());
}

// Run report W4 (Wear OS P2-8): after a kill and Continue the best pace was slower than the average. The best pace (the
// fastest half minute) and the average come from the same counted way and moving time, across a recovery too.
UNIT_TEST(WorkoutSession_BestPaceAcrossARecovery)
{
  for (double const killAt : {30.0, 200.0, 401.0})
    for (bool const walksOn : {false, true})
    {
      auto const path = TempPath("best_pace");
      double constexpr kSpeed = 2.6;
      auto session = std::make_unique<WorkoutSession>(WalkConfig(), path, kMonoStart, kWallStart);
      session->OnMotion(kMonoStart, false);
      for (double t = 1; t <= killAt; t += 1)
      {
        session->OnFix(kMonoStart + t, At(kSpeed * t, 0, kSpeed));
        session->Tick(kMonoStart + t, kWallStart + static_cast<int64_t>(t * 1000));
      }
      session.reset();
      double const back = killAt + 90;
      session = WorkoutSession::Recover(path, kMonoStart + back, kWallStart + static_cast<int64_t>(back * 1000));
      TEST(session, ());
      session->SetPaused(kMonoStart + back, false);
      for (double t = back + 1; t <= back + 400; t += 1)
      {
        // Standing while the app was away, or walking on: its way is a pause's, not counted.
        session->OnFix(kMonoStart + t, At(kSpeed * (walksOn ? t : t - 90), 0, kSpeed));
        session->Tick(kMonoStart + t, kWallStart + static_cast<int64_t>(t * 1000));
      }
      session->End(kMonoStart + back + 400, kWallStart + static_cast<int64_t>((back + 400) * 1000));
      auto const summary = session->GetSummary();
      double const average = summary.m_meters / summary.m_movingSeconds;
      double const best = workout_analysis::GetMaxSpeed(summary.m_samples);
      TEST_GREATER_OR_EQUAL(best, average, (killAt, walksOn, best, average));
      TEST_ALMOST_EQUAL_ABS(average, kSpeed, 0.15, (killAt, walksOn));
      std::filesystem::remove(path);
    }
}

// Run report W3 (watchOS F7): the road types, the saved track and the distance disagreed (700 m of types for 630 m, a
// track of 730 m for 340 m): the track drew the jumps, the gaps not counted and the way walked in a pause by hand. One
// source for all: the distance, the splits, the track within its stretches and the road types (scaled to the way)
// agree, with an auto-pause, a pause by hand walked on, a bus across a gap of the GPS, a jump and a bus with the GPS on
// inside.
UNIT_TEST(WorkoutSession_WayAgrees)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  session.OnMotion(0, false);
  double east = 0;
  int t = 0;
  auto const walk = [&](int seconds, double speed)
  {
    for (int end = t + seconds; t < end; ++t)
    {
      east += speed;
      session.OnFix(t + 1, At(east, 0.3 * std::sin(t * 0.7), speed));
      session.Tick(t + 1, kWallStart + (t + 1) * 1000);
    }
  };
  walk(120, 1.4);
  // A stop of a minute: auto-paused, off again.
  walk(60, 0);
  walk(120, 1.4);
  // A pause by hand, walked on 100 m.
  session.SetPaused(t, true);
  walk(70, 1.4);
  session.SetPaused(t, false);
  walk(120, 1.4);
  // A bus across a gap of 3 min: 1.8 km.
  t += 180;
  east += 1800;
  walk(120, 1.4);
  // A jump of 800 m, confirmed by the next positions.
  east += 800;
  walk(120, 1.4);
  // A bus of 3 min with the GPS on (review 9 P1-B: the position that declared it stayed in the track, a line of 600 m).
  walk(180, 10);
  walk(120, 1.4);
  session.End(t, kWallStart + t * 1000);
  auto const summary = session.GetSummary();

  std::vector<std::vector<m2::PointD>> stretches;
  double trackMeters = 0;
  for (size_t i = 0; i < summary.m_track.size(); ++i)
  {
    auto const & p = summary.m_track[i];
    if (p.m_startsStretch)
      stretches.emplace_back();
    else
      trackMeters += mercator::DistanceOnEarth(stretches.back().back(), mercator::FromLatLon(p.m_lat, p.m_lon));
    stretches.back().push_back(mercator::FromLatLon(p.m_lat, p.m_lon));
  }
  TEST_GREATER_OR_EQUAL(stretches.size(), 3, ());
  TEST_ALMOST_EQUAL_ABS(trackMeters, summary.m_meters, 1.0, ());
  double splits = 0;
  for (auto const & split : workout_analysis::GetSplits(summary.m_samples, 1000))
    splits += split.m_meters;
  TEST_ALMOST_EQUAL_ABS(splits, summary.m_meters, 1.0, ());
  TEST_ALMOST_EQUAL_ABS(summary.m_samples.back().m_distance, summary.m_meters, 1.0, ());
  // Neither the buses nor the jump nor the pause by hand: the walking only, some 1.4 m/s for 720 s.
  TEST_ALMOST_EQUAL_ABS(summary.m_meters, 1.4 * 720, 40.0, ());
  FrozenDataSource noMaps;
  auto const composition = GetWayComposition(stretches, noMaps);
  TEST_ALMOST_EQUAL_ABS(composition.GetTotalMeters(), summary.m_meters, 1.0, ());
}

// Run report W2 (watchOS, D4) and review 9 P1-1: a vehicle with the GPS on is a pause, a person's speed never.
namespace vehicle
{
struct Leg
{
  double m_seconds;
  double m_speed;
  // m/s up; the pressure each second follows it when `pressure` is on.
  double m_climb = 0;
};

struct Outing
{
  WorkoutSession::Summary m_summary;
  std::vector<WorkoutSession::Event> m_events;
  // The snapshot's meters each second: what the screen shows.
  std::vector<double> m_shownMeters;
};

// `sensors` off: the GPS tells no speed and the motion nothing, as the simulators and some fixes of Wear OS.
Outing Ride(std::vector<Leg> const & legs, bool isBicycle, bool autoPause = true, bool pressure = false,
            bool sensors = true)
{
  auto config = WalkConfig();
  config.m_autoPause = autoPause;
  if (isBicycle)
  {
    config.m_kind = WorkoutKind::Ride;
    config.m_vehicle = routing::VehicleType::Bicycle;
  }
  WorkoutSession session(config, "", 0, kWallStart);
  if (sensors)
    session.OnMotion(0, false);
  Outing outing;
  double t = 0;
  double east = 0;
  double height = 800;
  for (auto const & leg : legs)
  {
    for (double end = t + leg.m_seconds; t < end; t += 1)
    {
      east += leg.m_speed;
      height += leg.m_climb;
      if (pressure)
        session.OnPressure(t + 1, 101'325 * std::exp(-height / 8434));
      session.OnFix(t + 1, At(east, 0, sensors ? std::optional<double>(leg.m_speed) : std::nullopt));
      session.Tick(t + 1, kWallStart + static_cast<int64_t>((t + 1) * 1000));
      outing.m_shownMeters.push_back(session.GetSnapshot(t + 1).m_meters);
      for (auto const & event : session.TakeEvents())
        outing.m_events.push_back(event);
    }
  }
  session.End(t, kWallStart + static_cast<int64_t>(t * 1000));
  for (auto const & event : session.TakeEvents())
    outing.m_events.push_back(event);
  outing.m_summary = session.GetSummary();
  return outing;
}

size_t CountPaused(Outing const & outing)
{
  return std::count_if(outing.m_events.begin(), outing.m_events.end(),
                       [](WorkoutSession::Event const & e) { return e.m_type == EventType::Paused; });
}
}  // namespace vehicle

// Review 9 P1-1: a vehicle is a speed the kind cannot hold, 8 m/s on foot and 28 m/s by bicycle, for 60 s. A bus at
// 10 m/s for 3 min recorded as a walk is not counted: one pause from its start (Health dates its pause there too), the
// way since the walk went on counted again. A car at 30 m/s recorded as a ride neither.
UNIT_TEST(WorkoutSession_BusWithTheGpsOnIsNotCounted)
{
  for (bool const autoPause : {true, false})
  {
    auto const bus = vehicle::Ride({{120, 1.4}, {180, 10}, {120, 1.4}}, false, autoPause);
    auto const & summary = bus.m_summary;
    TEST_ALMOST_EQUAL_ABS(summary.m_meters, 1.4 * 240, 15.0, (autoPause));
    TEST_EQUAL(summary.m_pauses.size(), 1, (autoPause));
    TEST_ALMOST_EQUAL_ABS(summary.m_pauses[0].first, 120.0, 6.0, (autoPause));
    TEST_EQUAL(vehicle::CountPaused(bus), 1, (autoPause));
    // Told once, dated at the stretch's start, as Health is paused from there.
    for (auto const & event : bus.m_events)
      if (event.m_type == EventType::Paused)
        TEST_EQUAL(event.m_seconds, summary.m_pauses[0].first, ());
    TEST_ALMOST_EQUAL_ABS(summary.m_movingSeconds, 240.0, 10.0, (autoPause));
    for (size_t i = 1; i < summary.m_samples.size(); ++i)
      TEST_LESS_OR_EQUAL(summary.m_samples[i - 1].m_time, summary.m_samples[i].m_time, (i));
    for (auto const & split : workout_analysis::GetSplits(summary.m_samples, 1000))
      TEST_LESS(split.m_meters / split.m_seconds, 2.0, ("No split of a bus"));
    // While held, the screen's distance runs on; taken back in one step when it is a vehicle.
    TEST_GREATER(bus.m_shownMeters[150], bus.m_shownMeters[120] + 250, ());
    TEST_LESS(bus.m_shownMeters[200], 1.4 * 130, ());
  }
  auto const car = vehicle::Ride({{120, 6}, {180, 30}, {120, 6}}, true);
  TEST_ALMOST_EQUAL_ABS(car.m_summary.m_meters, 6.0 * 240, 40.0, ());
  TEST_EQUAL(car.m_summary.m_pauses.size(), 1, ());
}

// Review 9 P1-C: the stop detector did not see the held way: without the GPS's own speed it told a stop after some 28
// s, the way was released and counted, and it started over. The same outing without speeds is the same summary.
UNIT_TEST(WorkoutSession_BusWithoutSpeedFields)
{
  std::vector<vehicle::Leg> const legs = {{120, 1.4}, {180, 10}, {120, 1.4}};
  for (bool const autoPause : {true, false})
  {
    auto const with = vehicle::Ride(legs, false, autoPause);
    auto const without = vehicle::Ride(legs, false, autoPause, false, false /* sensors */);
    TEST_ALMOST_EQUAL_ABS(without.m_summary.m_meters, with.m_summary.m_meters, 5.0, (autoPause));
    TEST_ALMOST_EQUAL_ABS(without.m_summary.m_movingSeconds, with.m_summary.m_movingSeconds, 3.0, (autoPause));
    TEST_EQUAL(without.m_summary.m_pauses.size(), 1, (autoPause));
    TEST_EQUAL(without.m_events.size(), with.m_events.size(), (autoPause, without.m_events));
    TEST_EQUAL(vehicle::CountPaused(without), 1, (autoPause, without.m_events));
  }
  // What counts still does, with no pause told.
  auto const reps = vehicle::Ride({{90, 1.5}, {120, 6.7}, {90, 1.5}, {30, 9}, {90, 1.5}}, false, true, false, false);
  TEST_ALMOST_EQUAL_ABS(reps.m_summary.m_meters, 270 * 1.5 + 120 * 6.7 + 30 * 9, 15.0, ());
  TEST_EQUAL(vehicle::CountPaused(reps), 0, (reps.m_events));
}

// Review 9 P2: a lap by hand inside a stretch held aside is what the screen shows then. A vehicle told after it takes
// its part out of the summary's laps and the next one begins where the vehicle did: the laps add up to the way and the
// moving time, as they do after a sprint. The moving time shown goes back in the same step as the distance (the one
// time it does: it would stand still for a minute after the bus), live and in a replay alike.
UNIT_TEST(WorkoutSession_LapAndTimeAroundAHeldStretch)
{
  for (bool const isBus : {true, false})
  {
    auto const path = TempPath("held_lap");
    WorkoutSession session(WalkConfig(), path, 0, kWallStart);
    double east = 0;
    int t = 0;
    double shownBefore = 0;
    auto const go = [&](int seconds, double speed)
    {
      for (int const end = t + seconds; t < end;)
      {
        ++t;
        east += speed;
        session.OnFix(t, At(east, 0, speed));
        session.Tick(t, kWallStart + t * 1000);
        auto const snapshot = session.GetSnapshot(t);
        if (snapshot.m_state == State::Running)
          shownBefore = snapshot.m_shownMovingSeconds;
        else
          TEST_ALMOST_EQUAL_ABS(snapshot.m_shownMovingSeconds, snapshot.m_movingSeconds, 1e-6, (t));
      }
    };
    go(120, 1.4);
    go(20, 10);
    auto const lap = session.MarkLap(t);
    // The way shown at the lap, the held part in it.
    TEST_ALMOST_EQUAL_ABS(lap.m_meters, 1.4 * 120 + 200, 5.0, ());
    TEST_ALMOST_EQUAL_ABS(lap.m_seconds, 140.0, 0.1, ());
    if (isBus)
    {
      go(120, 10);
      TEST_GREATER(shownBefore, 170, ());
      TEST_ALMOST_EQUAL_ABS(session.GetSnapshot(t).m_shownMovingSeconds, 120.0, 5.0, ());
    }
    go(120, 1.4);
    session.MarkLap(t);
    session.End(t, kWallStart + t * 1000);
    auto const summary = session.GetSummary();
    TEST_EQUAL(summary.m_handLaps.size(), 2, ());
    double meters = 0, seconds = 0;
    for (auto const & l : summary.m_handLaps)
    {
      meters += l.m_meters;
      seconds += l.m_seconds;
    }
    TEST_ALMOST_EQUAL_ABS(meters, summary.m_meters, 0.5, (isBus));
    TEST_ALMOST_EQUAL_ABS(seconds, summary.m_movingSeconds, 0.5, (isBus));
    TEST_ALMOST_EQUAL_ABS(summary.m_handLaps[0].m_meters, 1.4 * 120 + (isBus ? 0 : 200), 10.0, (isBus));
    TEST_ALMOST_EQUAL_ABS(summary.m_handLaps[1].m_seconds, 120.0, 5.0, (isBus));
    TEST_EQUAL(WorkoutSession::Replay(*Read(path))->GetSummary(), summary, (isBus));
    std::filesystem::remove(path);
  }
}

// What a person of the kind holds counts, without a word: a sprint of 15 s at 9 m/s, 800 m repeats at 6.7 m/s, a road
// descent by bicycle at 22 m/s for 2 min; above 28 m/s, a descent the barometer tells (the height falling faster than
// 5% of the speed). A train recorded as a ride at 25 m/s on the flat counts too: below what tells a vehicle by speed.
UNIT_TEST(WorkoutSession_SprintsRepeatsAndDescentsCount)
{
  auto const sprint = vehicle::Ride({{120, 4}, {15, 9}, {120, 4}}, false);
  TEST_ALMOST_EQUAL_ABS(sprint.m_summary.m_meters, 4.0 * 240 + 9 * 15, 15.0, ());
  TEST(sprint.m_summary.m_pauses.empty(), ());
  std::vector<vehicle::Leg> repeats;
  for (int i = 0; i < 4; ++i)
    repeats.insert(repeats.end(), {{90, 1.5}, {120, 6.7}});
  auto const reps = vehicle::Ride(repeats, false);
  TEST_ALMOST_EQUAL_ABS(reps.m_summary.m_meters, 4 * (90 * 1.5 + 120 * 6.7), 30.0, ());
  TEST_EQUAL(vehicle::CountPaused(reps), 0, ());
  auto const descent = vehicle::Ride({{120, 8}, {120, 22}, {120, 8}}, true);
  TEST_ALMOST_EQUAL_ABS(descent.m_summary.m_meters, 8.0 * 240 + 22 * 120, 40.0, ());
  TEST_EQUAL(vehicle::CountPaused(descent), 0, ());
  auto const steep = vehicle::Ride({{120, 8}, {120, 30, -3}, {120, 8}}, true, true, true /* pressure */);
  TEST_ALMOST_EQUAL_ABS(steep.m_summary.m_meters, 8.0 * 240 + 30 * 120, 40.0, ());
  TEST_EQUAL(vehicle::CountPaused(steep), 0, ());
  auto const train = vehicle::Ride({{120, 8}, {300, 25}, {120, 8}}, true, true, true /* pressure */);
  TEST_ALMOST_EQUAL_ABS(train.m_summary.m_meters, 8.0 * 240 + 25 * 300, 60.0, ());
}

// Run report P1-1 (Wear OS, 169 mi in 4 min): positions from two sources in turn, one of them standing still with a
// speed field, the other far away, the workout auto-paused at the first. Each switch was a resume from the stop with
// its whole distance counted (the auto-pause's way from the stop has no bound), and positions older than the last one
// were dated anew after a stop told by the silence and taken. A resume farther than the way of travel goes in the time
// is a jump, not distance; an older position is dropped.
UNIT_TEST(WorkoutSession_TwoSourcesInTurn)
{
  for (double const away : {3'000.0, 60'000.0})
  {
    WorkoutSession session(WalkConfig(), "", 0, kWallStart);
    for (int t = 0; t <= 60; ++t)
      session.OnFix(t, At(1.4 * t, 0, 1.4));
    // Standing at 84 m: auto-paused.
    for (int t = 61; t <= 100; t += 2)
      session.OnFix(t, At(84, 0, 0.0));
    TEST_EQUAL(session.GetState(), State::AutoPaused, ());
    double const before = session.GetSnapshot(100).m_meters;
    for (int t = 101; t <= 340; ++t)
    {
      if (t % 2 == 0)
      {
        // The emulator's GPS: still, with a speed field.
        session.OnFix(t, At(84 + away, 0, 1.4));
      }
      else
      {
        // The test provider: at the stop, its times 30 s behind.
        session.OnFix(t - 30, At(84, 0, 0.0));
      }
      session.Tick(t, kWallStart + t * 1000);
    }
    auto const out = session.GetSnapshot(340);
    TEST_LESS(out.m_meters - before, 100.0, (away, out.m_meters));
    for (auto const & sample : session.GetSummary().m_samples)
      TEST_LESS(sample.m_distance, before + 100, (away));
  }
}

// Times going back: a position older than the last one taken is dropped, also after a stop told by the GPS's silence
// set the records' floor past it.
UNIT_TEST(WorkoutSession_OlderPositionIsDropped)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  session.OnMotion(0, true);
  for (int t = 0; t <= 60; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  for (int t = 61; t <= 120; ++t)
    session.Tick(t, kWallStart + t * 1000);
  auto const track = session.GetTrack().size();
  // From another source, 50 s old and 500 m away.
  session.OnFix(10, At(1.4 * 60 + 500, 0, 1.4));
  TEST_EQUAL(session.GetTrack().size(), track, ());
  TEST_ALMOST_EQUAL_ABS(session.GetSnapshot(120).m_meters, 84.0, 5.0, ());
}

// the gap stays a pause and its way is not counted; the walk goes on from where the bus left the user.
UNIT_TEST(WorkoutSession_BusLegIsNotCounted)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  session.OnMotion(0, false);
  for (int t = 0; t <= 60; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  for (int t = 61; t < 360; ++t)
    session.Tick(t, kWallStart + t * 1000);
  for (int t = 360; t <= 420; ++t)
    session.OnFix(t, At(3084 + 1.4 * (t - 360), 0, 1.4));
  auto const out = session.GetSnapshot(420);
  TEST_EQUAL(out.m_state, WorkoutSession::State::Running, ());
  TEST_ALMOST_EQUAL_ABS(out.m_movingSeconds, 120.0, 2.0, ());
  TEST_ALMOST_EQUAL_ABS(out.m_meters, 1.4 * 120, 10.0, ());
  TEST_EQUAL(session.GetSummary().m_pauses.size(), 1, ());
}

// Review 7 P1-1: runners record as a walk. A run at 4 m/s losing the GPS under trees (15 s) and in a tunnel (40 s) is
// counted whole, auto-pause on and off: across a gap the bound is 1.5 x the user's own speed before it (6 m/s here),
// not a walk's 3 m/s.
UNIT_TEST(WorkoutSession_RunAcrossGapsIsCounted)
{
  for (bool const autoPause : {true, false})
  {
    for (int const gap : {15, 40})
    {
      auto config = WalkConfig();
      config.m_autoPause = autoPause;
      WorkoutSession session(config, "", 0, kWallStart);
      session.OnMotion(0, false);
      int const lost = 180;
      int const end = lost + gap + 60;
      for (int t = 0; t <= end; ++t)
      {
        if (t <= lost || t >= lost + gap)
          session.OnFix(t, At(4.0 * t, 0, 4.0));
        session.Tick(t, kWallStart + t * 1000);
      }
      auto const out = session.GetSnapshot(end);
      TEST_EQUAL(out.m_state, State::Running, (autoPause, gap));
      TEST_ALMOST_EQUAL_ABS(out.m_movingSeconds, static_cast<double>(end), 1.0, (autoPause, gap));
      TEST_ALMOST_EQUAL_ABS(out.m_meters, 4.0 * end, 10.0, (autoPause, gap));
      TEST(session.GetSummary().m_pauses.empty(), (autoPause, gap));
    }
  }
}

// Less than 30 s of history before the gap: the upper bound (6 m/s on foot), so a run that loses the GPS soon after
// its start keeps its way too.
UNIT_TEST(WorkoutSession_RunGapSoonAfterTheStart)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  session.OnMotion(0, false);
  for (int t = 0; t <= 80; ++t)
  {
    if (t <= 20 || t >= 40)
      session.OnFix(t, At(5.0 * t, 0, 5.0));
    session.Tick(t, kWallStart + t * 1000);
  }
  auto const out = session.GetSnapshot(80);
  TEST_ALMOST_EQUAL_ABS(out.m_meters, 5.0 * 80, 10.0, ());
  TEST(session.GetSummary().m_pauses.empty(), ());
}

// A fast descent by bicycle: 14 m/s, then 16 m/s across a 12 s gap. The bound is 1.5 x 14, capped at 20 m/s: counted.
UNIT_TEST(WorkoutSession_FastDescentByBicycleIsCounted)
{
  for (bool const autoPause : {true, false})
  {
    auto config = WalkConfig();
    config.m_kind = WorkoutKind::Ride;
    config.m_vehicle = routing::VehicleType::Bicycle;
    config.m_autoPause = autoPause;
    WorkoutSession session(config, "", 0, kWallStart);
    session.OnMotion(0, false);
    double east = 0;
    for (int t = 0; t <= 192; ++t)
    {
      double const speed = t <= 120 ? 14.0 : 16.0;
      east += t == 0 ? 0 : speed;
      if (t <= 140 || t >= 152)
        session.OnFix(t, At(east, 0, speed));
      session.Tick(t, kWallStart + t * 1000);
    }
    auto const out = session.GetSnapshot(192);
    TEST_ALMOST_EQUAL_ABS(out.m_meters, east, 30.0, (autoPause));
    TEST_ALMOST_EQUAL_ABS(out.m_movingSeconds, 192.0, 1.0, (autoPause));
    TEST(session.GetSummary().m_pauses.empty(), (autoPause));
  }
}

// The user's pause (SetPaused): walking on does not resume it, nor does the auto-pause's end; it also holds over a stop
// the auto-pause had begun; only the user's resume ends it. Killed while paused by the user, the recovery keeps it
// the user's; killed while running, the relaunch's pause is not the user's (the recovery's question asks).
UNIT_TEST(WorkoutSession_PausedByUser)
{
  auto const path = TempPath("byuser");
  {
    WorkoutSession session(WalkConfig(), path, 0, kWallStart);
    for (int t = 0; t < 30; ++t)
      session.OnFix(t, At(1.4 * t, 0, 1.4));
    session.SetPaused(30, true);
    TEST(session.IsPausedByUser(), ());
    for (int t = 31; t < 60; ++t)
      session.OnFix(t, At(1.4 * t, 0, 1.4));
    auto const walked = session.GetSnapshot(60);
    TEST_EQUAL(walked.m_state, WorkoutSession::State::ManuallyPaused, ());
    TEST_ALMOST_EQUAL_ABS(walked.m_movingSeconds, 30.0, 1.0, ());
    session.SetPaused(60, false);
    TEST(!session.IsPausedByUser(), ());
    TEST_EQUAL(session.GetSnapshot(60).m_state, WorkoutSession::State::Running, ());
    // Standing: auto-paused; paused by the user then, walking on does not resume it.
    for (int t = 61; t < 120; ++t)
      session.OnFix(t, At(84, 0, 0));
    TEST_EQUAL(session.GetSnapshot(120).m_state, WorkoutSession::State::AutoPaused, ());
    session.SetPaused(120, true);
    for (int t = 121; t < 150; ++t)
      session.OnFix(t, At(84 + 1.4 * (t - 120), 0, 1.4));
    TEST_EQUAL(session.GetSnapshot(150).m_state, WorkoutSession::State::ManuallyPaused, ());
    TEST(session.IsPausedByUser(), ());
  }
  auto recovered = WorkoutSession::Recover(path, 500, kWallStart + 400'000);
  TEST(recovered, ());
  TEST_EQUAL(recovered->GetSnapshot(500).m_state, WorkoutSession::State::ManuallyPaused, ());
  TEST(recovered->IsPausedByUser(), ());

  auto const running = TempPath("running");
  {
    WorkoutSession session(WalkConfig(), running, 0, kWallStart);
    for (int t = 0; t < 30; ++t)
      session.OnFix(t, At(1.4 * t, 0, 1.4));
  }
  recovered = WorkoutSession::Recover(running, 500, kWallStart + 400'000);
  TEST(recovered, ());
  TEST_EQUAL(recovered->GetSnapshot(500).m_state, WorkoutSession::State::ManuallyPaused, ());
  TEST(!recovered->IsPausedByUser(), ());
  recovered->SetPaused(501, false);
  TEST_EQUAL(recovered->GetSnapshot(501).m_state, WorkoutSession::State::Running, ());
}

// The summary describes what was walked: its distance is the sum of its splits and of its road types' lengths, also
// after the position jumped 27 km away and back (watchos F10, watchos-2 N3).
UNIT_TEST(WorkoutSession_SummaryAddsUp)
{
  auto config = WalkConfig();
  config.m_autoPause = false;
  WorkoutSession session(config, "", 0, kWallStart);
  int t = 0;
  for (; t < 300; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  // A jump of the position 27 km off, confirmed there by a few positions, and back.
  for (int i = 0; i < 4; ++i, ++t)
    session.OnFix(t, At(27'000 + i, 0, 1.4));
  for (int i = 0; t < 640; ++t, ++i)
    session.OnFix(t, At(420 + 1.4 * i, 0, 1.4));
  session.End(640, kWallStart + 640'000);
  auto const summary = session.GetSummary();
  double splits = 0;
  for (auto const & split : workout_analysis::GetSplits(summary.m_samples, 1000))
    splits += split.m_meters;
  TEST_ALMOST_EQUAL_ABS(splits, summary.m_meters, 1e-6, ());
  std::vector<m2::PointD> track;
  for (auto const & point : summary.m_track)
    track.push_back(mercator::FromLatLon(point.m_lat, point.m_lon));
  double pieces = 0;
  for (auto const & piece : map_matching::MatchTrack(track, [](m2::RectD const &, auto const &) {}))
    pieces += piece.m_meters;
  TEST_LESS(summary.m_meters, 1500.0, ());
  TEST_ALMOST_EQUAL_ABS(pieces, summary.m_meters, 0.05 * summary.m_meters, ());
}

// A pause by the silence while the motion says moving is provisional until it is settled: Health is not paused for it
// meanwhile (it may be withdrawn, the tunnel); settled as a stop (the red light: the positions come back where they
// stopped), Health takes it dated at the pause's start, as the core (review 6 follow-up).
UNIT_TEST(WorkoutSession_ProvisionalPause)
{
  {
    WorkoutSession session(WalkConfig(), "", 0, kWallStart);
    session.OnMotion(0, false);
    for (int t = 0; t <= 60; ++t)
      session.OnFix(t, At(1.4 * t, 0, 1.4));
    TEST(!session.IsPauseProvisional(), ());
    for (int t = 61; t < 180; ++t)
      session.Tick(t, kWallStart + t * 1000);
    TEST_EQUAL(session.GetState(), WorkoutSession::State::AutoPaused, ());
    TEST(session.IsPauseProvisional(), ());
    TEST_ALMOST_EQUAL_ABS(*session.GetPauseStartSeconds(), 60.0, 1e-6, ());
    // Withdrawn: never a pause for Health.
    session.OnFix(180, At(1.4 * 180, 0, 1.4));
    TEST(!session.IsPauseProvisional(), ());
    TEST(!session.GetPauseStartSeconds(), ());
  }
  {
    auto config = WalkConfig();
    config.m_kind = WorkoutKind::Ride;
    config.m_vehicle = routing::VehicleType::Bicycle;
    WorkoutSession session(config, "", 0, kWallStart);
    session.OnMotion(0, false);
    for (int t = 0; t <= 60; ++t)
      session.OnFix(t, At(5.0 * t, 0, 5.0));
    for (int t = 61; t < 100; ++t)
      session.Tick(t, kWallStart + t * 1000);
    TEST(session.IsPauseProvisional(), ());
    // Back at the light: a stop for sure, dated at the arrival.
    session.OnFix(100, At(301, 0, 0.0));
    TEST_EQUAL(session.GetState(), WorkoutSession::State::AutoPaused, ());
    TEST(!session.IsPauseProvisional(), ());
    TEST_ALMOST_EQUAL_ABS(*session.GetPauseStartSeconds(), 60.0, 1e-6, ());
  }
  {
    // Still by the motion during the silence: a stop for sure at once.
    WorkoutSession session(WalkConfig(), "", 0, kWallStart);
    session.OnMotion(0, false);
    for (int t = 0; t <= 60; ++t)
      session.OnFix(t, At(1.4 * t, 0, 1.4));
    for (int t = 61; t < 90; ++t)
      session.Tick(t, kWallStart + t * 1000);
    TEST(session.IsPauseProvisional(), ());
    session.OnMotion(90, true);
    TEST(!session.IsPauseProvisional(), ());
  }
}

// Review 7 P2: a pause by the GPS's silence while the motion still says moving (Wear OS's "still" comes 30-60 s late)
// is provisional, and the watches hold Health's pause back meanwhile.
// - A red light of 40 s: the first position after it settles the pause as a stop, one position before the walk
//   resumes it (the watch then pauses Health dated back, then resumes it); the Resumed tells nothing more.
// - A bus taken meanwhile: the position after it settles the pause and ends it at once. That Resumed tells the pause's
//   start (m_settledSince): the watch adds the pause and the resume to Health, which had none of it.
UNIT_TEST(WorkoutSession_ProvisionalPauseEndedByAResumeIsSettled)
{
  for (double const away : {16.0, 19.0})
  {
    WorkoutSession session(WalkConfig(), "", 0, kWallStart);
    session.OnMotion(0, false);
    for (int t = 0; t <= 60; ++t)
      session.OnFix(t, At(1.4 * t, 0, 1.4));
    for (int t = 61; t < 100; ++t)
      session.Tick(t, kWallStart + t * 1000);
    TEST(session.IsPauseProvisional(), ());
    session.TakeEvents();
    session.OnFix(100, At(84 + away, 0, 1.4));
    TEST_EQUAL(session.GetState(), State::AutoPaused, (away));
    TEST(!session.IsPauseProvisional(), (away));
    TEST_ALMOST_EQUAL_ABS(*session.GetPauseStartSeconds(), 60.0, 1e-6, (away));
    for (int t = 101; t <= 110; ++t)
      session.OnFix(t, At(84 + away + 1.4 * (t - 100), 0, 1.4));
    TEST_EQUAL(session.GetState(), State::Running, (away));
    auto const events = session.TakeEvents();
    TEST_EQUAL(events.size(), 1, (events));
    TEST_EQUAL(events[0].m_type, EventType::Resumed, ());
    TEST(!events[0].m_settledSince, ());
  }

  // A city bus at 5 m/s, the motion moving all along: settled at its resume.
  WorkoutSession bus(WalkConfig(), "", 0, kWallStart);
  bus.OnMotion(0, false);
  for (int t = 0; t <= 60; ++t)
    bus.OnFix(t, At(1.4 * t, 0, 1.4));
  for (int t = 61; t < 360; ++t)
    bus.Tick(t, kWallStart + t * 1000);
  TEST(bus.IsPauseProvisional(), ());
  bus.TakeEvents();
  bus.OnFix(360, At(84 + 1500, 0, 1.4));
  TEST_EQUAL(bus.GetState(), State::Running, ());
  auto const events = bus.TakeEvents();
  TEST_EQUAL(events.size(), 1, (events));
  TEST_EQUAL(events[0].m_type, EventType::Resumed, ());
  auto const pauses = bus.GetSummary().m_pauses;
  TEST_EQUAL(pauses.size(), 1, ());
  TEST_EQUAL(events[0].m_settledSince, std::optional<double>(pauses[0].first), ());
  TEST_EQUAL(events[0].m_seconds, pauses[0].second, ());
}

// Auto-pause off: a subway ride during a walk, the GPS silent 5 min and the position 2 km on (6.7 m/s). Faster than a
// walk goes across a gap (3 m/s): the gap is a pause after all and its way is not counted; a lap taken by hand in it
// gets none of its time (review 6 follow-up).
UNIT_TEST(WorkoutSession_SubwayWithoutAutoPause)
{
  auto config = WalkConfig();
  config.m_autoPause = false;
  WorkoutSession session(config, "", 0, kWallStart);
  for (int t = 0; t <= 60; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  auto const lap = session.MarkLap(200);
  TEST_ALMOST_EQUAL_ABS(lap.m_seconds, 200.0, 1e-6, ("live, the lap ran on"));
  for (int t = 360; t <= 420; ++t)
    session.OnFix(t, At(2084 + 1.4 * (t - 360), 0, 1.4));
  auto const snapshot = session.GetSnapshot(420);
  TEST_ALMOST_EQUAL_ABS(snapshot.m_movingSeconds, 120.0, 1.0, ());
  TEST_ALMOST_EQUAL_ABS(snapshot.m_meters, 1.4 * 120, 10.0, ());
  session.End(420, kWallStart + 420'000);
  auto const summary = session.GetSummary();
  TEST_EQUAL(summary.m_pauses.size(), 1, ());
  TEST_EQUAL(summary.m_handLaps.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(summary.m_handLaps[0].m_seconds, 60.0, 1e-6, ("none of the gap"));
}

// A city bus at 5 m/s inside a gap, auto-pause on: not counted either.
UNIT_TEST(WorkoutSession_CityBusIsNotCounted)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  session.OnMotion(0, false);
  for (int t = 0; t <= 60; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  for (int t = 61; t < 360; ++t)
    session.Tick(t, kWallStart + t * 1000);
  for (int t = 360; t <= 420; ++t)
    session.OnFix(t, At(84 + 1500 + 1.4 * (t - 360), 0, 1.4));
  auto const out = session.GetSnapshot(420);
  TEST_ALMOST_EQUAL_ABS(out.m_movingSeconds, 120.0, 2.0, ());
  TEST_ALMOST_EQUAL_ABS(out.m_meters, 1.4 * 120, 10.0, ());
}

// Running and standing with the GPS silent (auto-pause off), killed: the recovered moving time lacks at most
// kAliveSeconds of what was shown (watchos-2 N2: 2:28 before the kill, 1:45 after).
UNIT_TEST(WorkoutSession_KillLosesLittleTime)
{
  auto const path = TempPath("alive");
  auto config = WalkConfig();
  config.m_autoPause = false;
  double shown = 0;
  {
    WorkoutSession session(config, path, 0, kWallStart);
    for (int t = 0; t < 60; ++t)
      session.OnFix(t, At(1.4 * t, 0, 1.4));
    for (int t = 60; t <= 98; ++t)
      session.Tick(t, kWallStart + t * 1000);
    shown = session.GetSnapshot(99).m_shownMovingSeconds;
  }
  auto recovered = WorkoutSession::Recover(path, 500, kWallStart + 400'000);
  TEST(recovered, ());
  double const moving = recovered->GetSnapshot(500).m_movingSeconds;
  TEST_GREATER_OR_EQUAL(moving, shown - WorkoutSession::kAliveSeconds - 1, (shown));
  TEST_LESS_OR_EQUAL(moving, shown, ());
}

// A navigation killed on the approach to its route's start, and after it, with the workout counting the approach and
// waiting for the start: on the approach it is led to the start again, what is measured stays; after it never back.
UNIT_TEST(WorkoutSession_ResumedOnTheApproach)
{
  auto const path = TempPath("approach");
  auto const point = [](double east)
  {
    auto const fix = At(east, 0);
    return ms::LatLon(fix.m_lat, fix.m_lon);
  };
  // The route from 400 m to 1400 m east of where the user starts.
  std::vector<ms::LatLon> const line = {point(400), point(900), point(1400)};
  auto config = WalkConfig();
  config.m_isFree = false;
  for (bool const waits : {false, true})
  {
    for (double const walked : {280.0, 700.0})
    {
      bool const isOnApproach = walked < 400;
      // Counted from the route's start when the workout waits for it.
      double const from = waits ? 400 : 0;
      if (waits && isOnApproach)
      {
        TEST(WorkoutSession::JournalWaiting(config, path, kWallStart), ());
      }
      else
      {
        WorkoutSession session(config, path, 0, kWallStart);
        for (int t = 0; from + 1.4 * t <= walked; ++t)
        {
          session.OnProgress(t, std::max(from + 1.4 * t - 400, 0.0));
          session.OnFix(t, At(from + 1.4 * t, 0, 1.4));
        }
      }
      auto const session = WorkoutSession::Recover(path, 50, kWallStart + 600'000);
      TEST(session, (waits, walked));
      TEST_EQUAL(session->IsWaitingForRoute(), waits && isOnApproach, (walked));
      TEST_ALMOST_EQUAL_ABS(session->GetSnapshot(50).m_meters, std::max(walked - from, 0.0), 10.0, (waits, walked));
      auto const passed = session->GetPassedMeters().value_or(0);
      for (bool const byRoads : {false, true})
      {
        auto const course = GetResumeCourse(line, byRoads, isOnApproach, passed, point(walked));
        TEST_EQUAL(course.m_start.has_value(), byRoads && isOnApproach, (waits, walked));
        TEST_EQUAL(course.m_hasApproach, !byRoads && isOnApproach, (waits, walked));
        if (!byRoads)
          TEST_LESS(ms::DistanceOnEarth(course.m_line.front(), point(std::max(walked, 400.0))), 10, (waits, walked));
      }
      std::filesystem::remove(path);
    }
  }
}

// watchos-2 N9: walking at 1.5 m/s far from any route and outside the maps, with the saving GPS's positions every
// 20 m: never "Paused".
UNIT_TEST(WorkoutSession_WalkingWithSparsePositionsIsNotPaused)
{
  auto config = WalkConfig();
  config.m_distanceFilterMeters = 20;
  WorkoutSession session(config, "", 0, kWallStart);
  PowerPlan plan;
  plan.m_distanceFilterMeters = 20;
  session.OnPowerPlan(0, plan);
  for (int i = 0; i * 13.3 < 600; ++i)
  {
    double const t = i * 13.3;
    session.OnFix(t, At(20.0 * i, 0, 1.5, 10));
    for (double tick = t + 1; tick < t + 13.3; ++tick)
      session.Tick(tick, kWallStart);
    TEST_EQUAL(session.GetSnapshot(t + 13).m_state, State::Running, (t));
  }
}

// The way: no jitter counted standing, nothing while paused, the way from a stop added on resume, none for a
// manual pause.
UNIT_TEST(WorkoutSession_Distance)
{
  auto config = WalkConfig();
  config.m_autoPause = false;
  WorkoutSession standing(config, "", 0, kWallStart);
  // Wandering within 3 m.
  for (int t = 0; t < 600; ++t)
    standing.OnFix(t, At(1.5 * std::sin(t * 0.7), 1.5 * std::cos(t * 1.3), {}, 10));
  TEST_LESS(standing.GetSnapshot(600).m_meters, 10.0, ());

  WorkoutSession paused(WalkConfig(), "", 0, kWallStart);
  paused.OnFix(0, At(0, 0, 1.4));
  paused.OnFix(10, At(14, 0, 1.4));
  paused.SetPaused(11, true);
  for (int t = 12; t < 100; ++t)
    paused.OnFix(t, At(14 + 1.4 * (t - 11), 0, 1.4));
  TEST_ALMOST_EQUAL_ABS(paused.GetSnapshot(100).m_meters, 14.0, 0.1, ());
  paused.SetPaused(100, false);
  paused.OnFix(101, At(200, 0, 1.4));
  paused.OnFix(105, At(205.6, 0, 1.4));
  // A gap in the way after the user's pause.
  TEST_ALMOST_EQUAL_ABS(paused.GetSnapshot(105).m_meters, 19.6, 0.1, ());
  TEST_EQUAL(paused.GetTrack().size(), 4, ());

  // Auto-paused, then off again 30 m and 31.4 m away: the way from the stop is added and the resume moved back.
  WorkoutSession resumed(WalkConfig(), "", 0, kWallStart);
  resumed.OnFix(0, At(0, 0, 1.4));
  resumed.OnFix(5, At(7, 0, 1.4));
  resumed.Tick(30, kWallStart);
  TEST_EQUAL(resumed.GetState(), State::AutoPaused, ());
  resumed.OnFix(60, At(37, 0, -1));
  TEST_EQUAL(resumed.GetState(), State::AutoPaused, ());
  resumed.OnFix(61, At(38.4, 0, -1));
  auto const events = resumed.TakeEvents();
  TEST_EQUAL(events.size(), 2, (events));
  TEST_EQUAL(events[1].m_type, EventType::Resumed, ());
  // 31.4 m at a brisk 1 m/s: left 31.4 s before, not before the last position at the stop (5 s).
  TEST_ALMOST_EQUAL_ABS(events[1].m_seconds, 61 - 31.4, 0.5, ());
  TEST_ALMOST_EQUAL_ABS(resumed.GetSnapshot(61).m_meters, 38.4, 0.2, ());
}

// The current speed: by Doppler with a known accuracy, gone without positions, by the way without Doppler.
UNIT_TEST(WorkoutSession_CurrentSpeed)
{
  auto config = WalkConfig();
  config.m_autoPause = false;
  WorkoutSession session(config, "", 0, kWallStart);
  for (int t = 0; t <= 20; ++t)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  TEST_ALMOST_EQUAL_ABS(*session.GetSnapshot(20).m_currentSpeed, 1.4, 1e-6, ());
  // No position for max(3 s, 2 * 5 m / 1.4 m/s): not known.
  TEST(session.GetSnapshot(23).m_currentSpeed, ());
  TEST(!session.GetSnapshot(28).m_currentSpeed, ());

  // An accuracy over 1 m/s is ignored: the way over 30 s instead, none before.
  WorkoutSession noisy(config, "", 0, kWallStart);
  for (int t = 0; t <= 40; ++t)
  {
    auto fix = At(1.4 * t, 0, 9.0);
    fix.m_speedAccuracy = 3;
    noisy.OnFix(t, fix);
    if (t == 20)
      TEST(!noisy.GetSnapshot(t).m_currentSpeed, ());
  }
  TEST_ALMOST_EQUAL_ABS(*noisy.GetSnapshot(40).m_currentSpeed, 1.4, 0.1, ());
  // Without positions the way's speed decays, and goes once the next position was due: 2 * 5 m / 1.4 m/s.
  TEST_ALMOST_EQUAL_ABS(*noisy.GetSnapshot(45).m_currentSpeed, 1.4 * 25 / 30, 0.1, ());
  TEST(!noisy.GetSnapshot(48).m_currentSpeed, ());

  // 20 m/s by bicycle has a value (V-12).
  auto rideConfig = config;
  rideConfig.m_vehicle = routing::VehicleType::Bicycle;
  WorkoutSession ride(rideConfig, "", 0, kWallStart);
  for (int t = 0; t <= 60; ++t)
    ride.OnFix(t, At(20 * t, 0, 20));
  TEST_ALMOST_EQUAL_ABS(*ride.GetSnapshot(60).m_currentSpeed, 20.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(*ride.GetSnapshot(60).m_averageSpeed, 20.0, 0.2, ());

  // Smoothed by time: half way to a new speed after tau * ln 2.
  WorkoutSession step(config, "", 0, kWallStart);
  step.OnFix(0, At(0, 0, 1.0));
  step.OnFix(1, At(3, 0, 3.0));
  TEST_ALMOST_EQUAL_ABS(*step.GetSnapshot(1).m_currentSpeed, 1 + 2 * (1 - std::exp(-0.2)), 1e-6, ());
}

// Laps: by the unit with the time shared, by hand; none while paused. Back at the start told once.
UNIT_TEST(WorkoutSession_LapsAndStart)
{
  auto config = WalkConfig();
  config.m_autoPause = false;
  config.m_lapUnitMeters = 100;
  WorkoutSession session(config, "", 0, kWallStart);
  for (int t = 0; t <= 30; ++t)
    session.OnFix(t, At(5 * t, 0, 5));
  auto events = session.TakeEvents();
  TEST_EQUAL(Count(events, EventType::Lap, false), 1, (events));
  TEST_ALMOST_EQUAL_ABS(events[0].m_lap.m_meters, 100.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(events[0].m_lap.m_seconds, 20.0, 0.2, ());
  session.SetPaused(31, true);
  for (int t = 32; t <= 60; ++t)
    session.OnFix(t, At(5 * t, 0, 5));
  events = session.TakeEvents();
  TEST_EQUAL(Count(events, EventType::Lap, false), 0, (events));
  auto const hand = session.MarkLap(61);
  TEST_EQUAL(hand.m_number, 2, ());
  TEST_EQUAL(session.GetSnapshot(61).m_lapCount, 2, ());

  // A loop: 400 m out and back over 12 min.
  config.m_lapUnitMeters = 0;
  WorkoutSession loop(config, "", 0, kWallStart);
  int told = 0;
  for (int t = 0; t <= 720; t += 2)
  {
    double const east = t <= 360 ? 400.0 * t / 360 : 400.0 * (720 - t) / 360;
    loop.OnFix(t, At(east, 0, 1.1));
    for (auto const & event : loop.TakeEvents())
      told += event.m_type == EventType::BackAtStart ? 1 : 0;
  }
  TEST_EQUAL(told, 1, ());
  // A route followed, not free: never told.
  config.m_isFree = false;
  WorkoutSession route(config, "", 0, kWallStart);
  for (int t = 0; t <= 720; t += 2)
    route.OnFix(t, At(t <= 360 ? 400.0 * t / 360 : 400.0 * (720 - t) / 360, 0, 1.1));
  TEST(route.TakeEvents().empty(), ());
}

// Golden replays of the scenario checks of 2026-12-19 (reports/integration-check, watchOS and Wear OS F4-F7): each
// run live into a journal, stopped at the probes, replayed from the file to the same snapshot and events.

// A normal deviate from a standard engine, the same with every library.
class Noise
{
public:
  explicit Noise(uint32_t seed) : m_engine(seed) {}
  // The GPS's error walking: it wanders, each position close to the last one's.
  m2::PointD Wander(double sigma)
  {
    m_wander = m_wander * 0.9 + m2::PointD((*this)(0.44 * sigma), (*this)(0.44 * sigma));
    return m_wander;
  }
  double operator()(double sigma)
  {
    double const u1 = (m_engine() + 1.0) / (static_cast<double>(std::mt19937::max()) + 2.0);
    double const u2 = m_engine() / (static_cast<double>(std::mt19937::max()) + 1.0);
    return sigma * std::sqrt(-2 * std::log(u1)) * std::cos(2 * M_PI * u2);
  }

private:
  std::mt19937 m_engine;
  m2::PointD m_wander = m2::PointD::Zero();
};

Input FixAt(double seconds, Fix const & fix)
{
  return {seconds, Input::Kind::Fix, fix, 0};
}

struct Golden
{
  std::unique_ptr<WorkoutSession> m_live;
  Run m_run;
};

// The inputs live to `endSeconds`, checked against the journal's replay at each probe and at the end.
Golden RunGolden(WorkoutSession::Config const & config, std::vector<Input> const & inputs, double endSeconds,
                 std::vector<double> const & probes, std::string const & name)
{
  auto const path = TempPath(name);
  for (double const probe : probes)
  {
    Run run;
    auto live = std::make_unique<WorkoutSession>(config, path, kMonoStart, kWallStart);
    Feed(*live, inputs, 0, probe, kMonoStart, kWallStart, run);
    auto const liveSnapshot = live->GetSnapshot(kMonoStart + probe);
    auto const liveSummary = live->GetSummary();
    live.reset();
    auto const contents = Read(path);
    TEST(contents, (name, probe));
    // A stop told by a Tick is not in the file until a later record: the snapshot shows it all the same.
    auto const replay = WorkoutSession::Replay(*contents);
    TestReplayed(replay->GetSnapshot(probe), liveSnapshot);
    TEST_EQUAL(replay->GetSummary().m_meters, liveSummary.m_meters, (name, probe));
    TEST_EQUAL(replay->GetSummary().m_samples, liveSummary.m_samples, (name, probe));
  }
  Golden golden;
  golden.m_live = std::make_unique<WorkoutSession>(config, path, kMonoStart, kWallStart);
  Feed(*golden.m_live, inputs, 0, endSeconds, kMonoStart, kWallStart, golden.m_run);
  golden.m_live->End(kMonoStart + endSeconds, kWallStart + std::llround(endSeconds * 1000));
  for (auto & event : golden.m_live->TakeEvents())
    golden.m_run.m_events.push_back(event);
  auto const contents = Read(path);
  TEST(contents, (name));
  std::vector<WorkoutSession::Event> events;
  TEST_EQUAL(WorkoutSession::Replay(*contents, &events)->GetSummary(), golden.m_live->GetSummary(), (name));
  TEST_EQUAL(events, golden.m_run.m_events, (name));
  std::filesystem::remove(path);
  return golden;
}

// V-05 (watchOS F4, Wear OS F5): battery saving (a distance filter of 20 m) and a steady walk at 1 m/s, a position
// each 20 s, with the GPS's speed (watchOS) and without (Wear OS's test provider): never paused.
UNIT_TEST(WorkoutSession_GoldenSavingWalk)
{
  for (bool const doppler : {true, false})
  {
    auto config = WalkConfig();
    config.m_distanceFilterMeters = 20;
    config.m_lapUnitMeters = 0;
    std::vector<Input> inputs;
    for (int t = 0; t <= 240; t += 20)
      inputs.push_back(FixAt(t, At(t, 0, doppler ? std::optional<double>(1.0) : std::nullopt)));
    auto const golden = RunGolden(config, inputs, 240, {30, 95, 170}, doppler ? "saving_doppler" : "saving_plain");
    auto const summary = golden.m_live->GetSummary();
    TEST_EQUAL(Count(golden.m_run.m_events, EventType::Paused, false), 0, (doppler, golden.m_run.m_events));
    TEST(summary.m_pauses.empty(), (doppler, summary.m_pauses));
    TEST_ALMOST_EQUAL_ABS(summary.m_movingSeconds, 240.0, 1e-9, (doppler));
    TEST_ALMOST_EQUAL_ABS(summary.m_meters, 240.0, 0.5, (doppler));
  }
}

// V-10 (Wear OS F6): 2 min of walking at 1.4 m/s, 300 positions around one point (4 m of error each way, an
// accuracy of 5 m, without the GPS's speed), 5 min of walking on. The standing adds next to nothing, with auto-pause
// or without; the walks count in full.
UNIT_TEST(WorkoutSession_GoldenStandingJitter)
{
  Noise noise(42);
  std::vector<Input> inputs;
  double east = 0;
  for (int t = 0; t <= 720; ++t)
  {
    bool const standing = t > 120 && t <= 420;
    if (t > 0 && !standing)
      east += 1.4;
    // Standing, each position on its own: the harshest jitter.
    auto const error = standing ? m2::PointD(noise(4), noise(4)) : noise.Wander(1.5);
    inputs.push_back(FixAt(t, At(east + error.x, error.y)));
  }
  // The motion coprocessor moving through the walks and still while standing (review 2 R3-3): no step of the stop is
  // kept, the way from the last kept position counted once moving again.
  auto still = inputs;
  still.push_back({0, Input::Kind::Motion, {}, 0});
  still.push_back({121, Input::Kind::Motion, {}, 1});
  still.push_back({421, Input::Kind::Motion, {}, 0});
  std::stable_sort(still.begin(), still.end(),
                   [](auto const & a, auto const & b) { return a.m_seconds < b.m_seconds; });
  for (bool const autoPause : {true, false})
  {
    auto config = WalkConfig();
    config.m_autoPause = autoPause;
    config.m_lapUnitMeters = 0;
    auto const golden =
        RunGolden(config, still, 720, {125, 300, 425}, autoPause ? "jitter_still" : "jitter_still_plain");
    WorkoutSession part(config, "", kMonoStart, kWallStart);
    Run run;
    Feed(part, still, 0, 120, kMonoStart, kWallStart, run);
    double const before = part.GetSnapshot(kMonoStart + 120).m_meters;
    Feed(part, still, 121, 420, kMonoStart, kWallStart, run);
    TEST_LESS(part.GetSnapshot(kMonoStart + 420).m_meters - before, 10.0, (autoPause));
    TEST_LESS_OR_EQUAL(Count(run.m_events, EventType::Paused, false), 1, (run.m_events));
    TEST_EQUAL(Count(run.m_events, EventType::Resumed, false), 0, (run.m_events));
    TEST_ALMOST_EQUAL_ABS(golden.m_live->GetSummary().m_meters, 1.4 * 420, 60.0, (autoPause));
  }
  for (bool const autoPause : {true, false})
  {
    auto config = WalkConfig();
    config.m_autoPause = autoPause;
    config.m_lapUnitMeters = 0;
    auto const golden =
        RunGolden(config, inputs, 720, {121, 140, 300, 421, 440}, autoPause ? "jitter_pause" : "jitter_plain");
    auto const & session = *golden.m_live;
    // The way at the end of a part: a session fed as far.
    auto const metersAt = [&](double seconds)
    {
      WorkoutSession part(config, "", kMonoStart, kWallStart);
      Run run;
      Feed(part, inputs, 0, seconds, kMonoStart, kWallStart, run);
      return part.GetSnapshot(kMonoStart + seconds).m_meters;
    };
    double const before = metersAt(120);
    double const standing = metersAt(420) - before;
    TEST_ALMOST_EQUAL_ABS(before, 168.0, 8.0, (autoPause));
    // Mostly the first seconds, before the last positions zigzag (30 s of them with the filter of 5 m).
    TEST_LESS(standing, 40.0, (autoPause));
    // 120 s and 300 s of walking.
    TEST_ALMOST_EQUAL_ABS(session.GetSummary().m_meters, 1.4 * 420, 60.0, (autoPause));
    if (autoPause)
    {
      // A stop while standing, and moving off once walking again.
      TEST_GREATER_OR_EQUAL(Count(golden.m_run.m_events, EventType::Paused, false), 1, (golden.m_run.m_events));
      TEST_LESS_OR_EQUAL(Count(golden.m_run.m_events, EventType::Paused, false), 2, (golden.m_run.m_events));
      TEST_ALMOST_EQUAL_ABS(session.GetSummary().m_movingSeconds, 420.0, 40.0, ());
    }
  }

  // Slow walks with the GPS's error wandering: counted in full, never paused from 0.7 m/s on (0.5 m/s is a stop).
  for (auto const [speed, autoPause] : {std::pair{0.5, false}, std::pair{0.7, true}, std::pair{1.0, true}})
  {
    auto config = WalkConfig();
    config.m_autoPause = autoPause;
    config.m_lapUnitMeters = 0;
    std::vector<Input> slow;
    for (int t = 0; t <= 600; ++t)
    {
      auto const error = noise.Wander(1.5);
      slow.push_back(FixAt(t, At(speed * t + error.x, error.y)));
    }
    auto const golden = RunGolden(config, slow, 600, {200}, "jitter_slow");
    double const meters = golden.m_live->GetSummary().m_meters;
    // The error adds a little to the way, as on every watch.
    TEST_GREATER(meters, 0.95 * speed * 600, (speed));
    TEST_LESS(meters, 1.2 * speed * 600, (speed));
    TEST_EQUAL(Count(golden.m_run.m_events, EventType::Paused, false), 0, (speed, golden.m_run.m_events));
  }
}

// Review 2, P1-2: the saving GPS (a filter of 20 m) while the user stands gives only the outliers of its jitter, each
// some 20 m from the last one, every 13 s. 300 s of them add next to nothing (the first is a step like any other) and
// do not resume the stop; a walk at 1 m/s after it resumes it within two positions beyond the stop's radius, with its
// whole way. Without motion data, and with the motion coprocessor moving through the walks and still while standing.
UNIT_TEST(WorkoutSession_GoldenSavingStand)
{
  for (auto const [doppler, tellsMotion] :
       {std::pair{false, false}, std::pair{true, false}, std::pair{false, true}, std::pair{true, true}})
  {
    auto config = WalkConfig();
    config.m_distanceFilterMeters = 20;
    config.m_lapUnitMeters = 0;
    auto const speedAt = [&](double v) { return doppler ? std::optional<double>(v) : std::nullopt; };
    Noise noise(7);
    std::vector<Input> inputs;
    for (int t = 0; t <= 120; t += 20)
      inputs.push_back(FixAt(t, At(t, 0, speedAt(1.0))));
    // Standing at 120 m: outliers on alternate sides, some 9.5 m out, so some 19 m from each other.
    for (int k = 1; 120 + 13 * k < 420; ++k)
    {
      double const angle = M_PI * k + noise(0.3);
      double const r = 9.5 + noise(0.3);
      inputs.push_back(FixAt(120 + 13 * k, At(120 + r * std::cos(angle), r * std::sin(angle), speedAt(0.0))));
    }
    for (int t = 440; t <= 600; t += 20)
      inputs.push_back(FixAt(t, At(120 + (t - 420), 0, speedAt(1.0))));
    if (tellsMotion)
    {
      inputs.push_back({0, Input::Kind::Motion, {}, 0});
      inputs.push_back({121, Input::Kind::Motion, {}, 1});
      inputs.push_back({421, Input::Kind::Motion, {}, 0});
      std::stable_sort(inputs.begin(), inputs.end(),
                       [](auto const & a, auto const & b) { return a.m_seconds < b.m_seconds; });
    }
    auto const golden = RunGolden(config, inputs, 600, {200, 420, 470},
                                  std::string("saving_stand") + (doppler ? "_d" : "") + (tellsMotion ? "_m" : ""));
    auto const & events = golden.m_run.m_events;
    WorkoutSession stand(config, "", kMonoStart, kWallStart);
    Run run;
    Feed(stand, inputs, 0, 120, kMonoStart, kWallStart, run);
    double const walked = stand.GetSnapshot(kMonoStart + 120).m_meters;
    Feed(stand, inputs, 121, 420, kMonoStart, kWallStart, run);
    TEST_LESS(stand.GetSnapshot(kMonoStart + 420).m_meters - walked, 10.0, (doppler, tellsMotion, events));
    TEST_EQUAL(Count(run.m_events, EventType::Paused, false), 1, (doppler, tellsMotion, run.m_events));
    TEST_EQUAL(Count(run.m_events, EventType::Resumed, false), 0, (doppler, tellsMotion, run.m_events));
    // Off again by the third position of the walk (40 m and 60 m beyond the 30 m of the stop), all 180 m counted.
    TEST_EQUAL(Count(events, EventType::Resumed, false), 1, (doppler, tellsMotion, events));
    auto const resumed =
        *std::find_if(events.begin(), events.end(), [](auto const & e) { return e.m_type == EventType::Resumed; });
    TEST_LESS_OR_EQUAL(resumed.m_seconds, 420.0 + 5, (doppler, tellsMotion, events));
    TEST_ALMOST_EQUAL_ABS(golden.m_live->GetSummary().m_meters, 120.0 + 180, 15.0, (doppler, tellsMotion));
  }
}

// Paths of the review's simulation (review 2 R3-3), in meters east and north of the start.
std::vector<m2::PointD> TrackLaps(int laps)
{
  // A 400 m running track: two straights of 84.4 m, two turns of 36.5 m radius.
  double constexpr kStraight = 84.4;
  double constexpr kRadius = 36.5;
  std::vector<m2::PointD> path;
  for (int lap = 0; lap < laps; ++lap)
  {
    path.emplace_back(0, 0);
    for (int i = 0; i <= 50; ++i)
    {
      double const a = M_PI * i / 50;
      path.emplace_back(kStraight + kRadius * std::sin(a), kRadius - kRadius * std::cos(a));
    }
    for (int i = 0; i <= 50; ++i)
    {
      double const a = M_PI * i / 50;
      path.emplace_back(-kRadius * std::sin(a), kRadius + kRadius * std::cos(a));
    }
  }
  path.emplace_back(0, 0);
  return path;
}

std::vector<m2::PointD> Block(int rounds, double side)
{
  std::vector<m2::PointD> path;
  for (int k = 0; k < rounds; ++k)
  {
    path.emplace_back(0, 0);
    path.emplace_back(side, 0);
    path.emplace_back(side, side);
    path.emplace_back(0, side);
  }
  path.emplace_back(0, 0);
  return path;
}

// Legs east and west, each hairpin a half circle across the gap between them.
std::vector<m2::PointD> Switchbacks(double leg, double gap, int legs)
{
  std::vector<m2::PointD> path;
  double x = 0;
  double y = 0;
  for (int k = 0; k < legs; ++k)
  {
    double const d = k % 2 == 0 ? 1 : -1;
    path.emplace_back(x, y);
    x += d * leg;
    for (int j = 0; j < 10; ++j)
    {
      double const a = M_PI * j / 10;
      path.emplace_back(x + d * gap / 2 * std::sin(a), y + gap / 2 - gap / 2 * std::cos(a));
    }
    y += gap;
  }
  path.emplace_back(x, y);
  return path;
}

double Length(std::vector<m2::PointD> const & path)
{
  double length = 0;
  for (size_t i = 1; i < path.size(); ++i)
    length += path[i - 1].Length(path[i]);
  return length;
}

// Along the path at the speed, a position each second with the GPS's error (each on its own, as the review's
// simulation) and its Doppler speed, passed on as CLLocationManager's distance filter does: only once the position is
// that far from the last one passed on. `reach`: the way along the true points where positions were passed on, the
// most any count of them can get.
std::vector<Input> AlongPath(std::vector<m2::PointD> const & path, double speed, double filterMeters, Noise & noise,
                             double & reach)
{
  reach = 0;
  std::optional<m2::PointD> reached;
  std::vector<Input> inputs;
  std::optional<m2::PointD> passed;
  size_t i = 1;
  double before = 0;
  double const length = Length(path);
  for (int t = 0; t * speed <= length; ++t)
  {
    double const at = t * speed;
    while (i + 1 < path.size() && before + path[i - 1].Length(path[i]) < at)
      before += path[i - 1].Length(path[i++]);
    double const part = path[i - 1].Length(path[i]);
    auto const point = part > 0 ? path[i - 1] + (path[i] - path[i - 1]) * ((at - before) / part) : path[i];
    m2::PointD const fix(point.x + noise(1.5), point.y + noise(1.5));
    double const doppler = std::max(speed + noise(0.1), 0.0);
    if (passed && passed->Length(fix) < filterMeters)
      continue;
    passed = fix;
    if (reached)
      reach += reached->Length(point);
    reached = point;
    inputs.push_back(FixAt(t, At(fix.x, fix.y, doppler)));
  }
  return inputs;
}

// Review 2 R3-3: a running track, a block, switchbacks and a straight way with the GPS's Doppler speed, at the
// filters of 5, 10 and 20 m, each counted at least to 90 % of its true length (the filter itself cuts the corners of
// the tightest switchbacks: there at least what the positions passed on reach). Seed 11 counts, D = 5 / 10 / 20 m:
// track 107 / 102 / 99 %, block 114 / 99 / 91 %, 25 m switchbacks 114 / 82 / 65 % (the positions passed on reach
// 93 / 73 / 60 %), 80 m switchbacks 117 / 99 / 92 %, straight 117 / 102 / 100 %. Before, with a jitter window of max(10
// s, 3 * filter / 0.5 m/s), the review's port of the rule (round-2 rule -> that window) counted:
//   path                                D = 10        D = 20
//   400 m track, 5 laps, 3.3 m/s       102% -> 101%   99% -> 11%
//   around a 60 m block x4, 1.4 m/s     99% -> 99%    93% -> 16%
//   switchbacks, 25 m legs              82% -> 6%     66% -> 5%
//   switchbacks, 80 m legs              98% -> 97%    90% -> 7%
//   straight 1 km                      101% -> 101%   99% -> 99%
// (at 5 m only the tightest switchbacks were hit: 15 m legs 112% -> 12%).
UNIT_TEST(WorkoutSession_GoldenWaysCounted)
{
  struct Way
  {
    std::string m_name;
    std::vector<m2::PointD> m_path;
    double m_speed;
  };
  std::vector<Way> const ways = {
      {"track", TrackLaps(5), 3.3},
      {"block", Block(4, 60), 1.4},
      {"switchbacks25", Switchbacks(25, 5, 12), 1.2},
      {"switchbacks80", Switchbacks(80, 8, 12), 1.2},
      {"straight", {{0, 0}, {1000, 0}}, 1.4},
  };
  for (auto const & way : ways)
  {
    for (double const filter : {5.0, 10.0, 20.0})
    {
      for (uint32_t const seed : {2, 11})
      {
        auto config = WalkConfig();
        config.m_distanceFilterMeters = filter;
        config.m_lapUnitMeters = 0;
        Noise noise(seed);
        double reach = 0;
        auto const inputs = AlongPath(way.m_path, way.m_speed, filter, noise, reach);
        double const end = inputs.back().m_seconds;
        auto const golden = RunGolden(config, inputs, end, {end / 2}, way.m_name);
        double const length = Length(way.m_path);
        double const share = golden.m_live->GetSummary().m_meters / length;
        TEST_EQUAL(Count(golden.m_run.m_events, EventType::Paused, false), 0, (way.m_name, filter, seed));
        // Where the positions passed on reach less than 90 % (25 m switchbacks from 10 m on, 80 m ones at 20 m with
        // some errors), at least that.
        TEST_GREATER_OR_EQUAL(share, std::min(0.9, reach / length), (way.m_name, filter, seed));
      }
    }
  }
}

// Review 2, P1-1: a GPS silent at an ordinary stop is no lost GPS. With the precise GPS (5 m) a walk stops at a
// junction: with the motion coprocessor still, no "Waiting for GPS" after 45 s or 120 s; with it moving (the GPS lost
// while walking) after 60 s, so that a late "still" comes first. A stop told by slow positions is never lost until one
// moves it again.
UNIT_TEST(WorkoutSession_GoldenStopIsNotLost)
{
  auto const lostAt =
      [](WorkoutSession::Config const & config, std::vector<Input> const & inputs, double from, double to)
  {
    WorkoutSession session(config, "", kMonoStart, kWallStart);
    Run run;
    Feed(session, inputs, 0, from, kMonoStart, kWallStart, run);
    for (double t = from; t <= to; t += 1)
    {
      Feed(session, inputs, t, t, kMonoStart, kWallStart, run);
      if (session.GetSnapshot(kMonoStart + t).m_positionLost)
        return t;
    }
    return -1.0;
  };
  auto walk = WalkConfig();
  walk.m_lapUnitMeters = 0;
  for (bool const autoPause : {true, false})
  {
    walk.m_autoPause = autoPause;
    for (bool const still : {true, false})
    {
      std::vector<Input> inputs;
      inputs.push_back({0, Input::Kind::Motion, {}, 0});
      for (int t = 0; t <= 60; ++t)
        inputs.push_back(FixAt(t, At(1.4 * t, 0, 1.4)));
      inputs.push_back({62, Input::Kind::Motion, {}, still ? 1.0 : 0.0});
      auto const golden = RunGolden(walk, inputs, 200, {75, 105, 180}, still ? "stop_still" : "stop_moving");
      double const lost = lostAt(walk, inputs, 61, 200);
      if (still)
        TEST_EQUAL(lost, -1.0, (autoPause));
      else
        TEST_EQUAL(lost, 120.0, (autoPause));
      UNUSED_VALUE(golden);
    }

    // Review 2 R3-6: the motion moving through the walk, its updates stopped at the stop (the screen's work ended):
    // its "moving" is not kept, the silence is a stop.
    std::vector<Input> stopped;
    stopped.push_back({0, Input::Kind::Motion, {}, 0});
    for (int t = 0; t <= 60; ++t)
      stopped.push_back(FixAt(t, At(1.4 * t, 0, 1.4)));
    stopped.push_back({62, Input::Kind::Motion, {}, -1});
    TEST_EQUAL(lostAt(walk, stopped, 61, 400), -1.0, (autoPause));
    auto const unknown = RunGolden(walk, stopped, 400, {61, 63, 200}, "stop_motion_gone");
    UNUSED_VALUE(unknown);

    // Review 2 R3-5: the motion moving through the walk says still only 45 s after the last position, as Wear OS's
    // significant motion does: it comes before the 60 s of a loss told by the motion, so never lost.
    std::vector<Input> late;
    late.push_back({0, Input::Kind::Motion, {}, 0});
    for (int t = 0; t <= 60; ++t)
      late.push_back(FixAt(t, At(1.4 * t, 0, 1.4)));
    late.push_back({105, Input::Kind::Motion, {}, 1});
    TEST_EQUAL(lostAt(walk, late, 61, 400), -1.0, (autoPause));
    auto const golden = RunGolden(walk, late, 400, {100, 110, 200}, "stop_late_still");
    UNUSED_VALUE(golden);
  }

  // A ride stopped at a red light within the filter (from 4 m/s it brakes in 2.7 m), silent for 120 s: with the
  // motion still not lost, the turn panel stays (review 2 R3-1); not told, the fast last position is a loss.
  {
    auto ride = WalkConfig();
    ride.m_vehicle = routing::VehicleType::Bicycle;
    ride.m_kind = WorkoutKind::Ride;
    ride.m_autoPause = false;
    ride.m_lapUnitMeters = 0;
    for (bool const tellsStill : {false, true})
    {
      std::vector<Input> inputs;
      for (int t = 0; t <= 60; ++t)
        inputs.push_back(FixAt(t, At(10.0 * t, 0, 10.0)));
      if (tellsStill)
        inputs.push_back({61, Input::Kind::Motion, {}, 1});
      // max(30 s, twice the silence of a stop: 10 s by bike).
      TEST_EQUAL(lostAt(ride, inputs, 61, 180), tellsStill ? -1.0 : 90.0, (tellsStill));
    }
  }

  // Stopped by slow positions, the motion moving: never lost while the stop lasts.
  std::vector<Input> slow;
  slow.push_back({0, Input::Kind::Motion, {}, 0});
  for (int t = 0; t <= 60; ++t)
    slow.push_back(FixAt(t, At(1.4 * t, 0, 1.4)));
  for (int t = 61; t <= 75; ++t)
    slow.push_back(FixAt(t, At(84 + 0.1 * (t - 60), 0, 0.1)));
  walk.m_autoPause = true;
  TEST_EQUAL(lostAt(walk, slow, 76, 400), -1.0, ());
  auto const golden = RunGolden(walk, slow, 400, {100, 300}, "stop_slow");
  TEST_EQUAL(Count(golden.m_run.m_events, EventType::Paused, false), 1, (golden.m_run.m_events));
}

// Review 2 R3-2: the maximum GPS (no distance filter) gives positions by the time, standing too, and starts no motion
// source. A walk whose GPS goes silent is lost after 30 s whatever the motion says, or none; a real stop keeps its slow
// positions coming and is not lost, until they end: they come standing too.
UNIT_TEST(WorkoutSession_GoldenMaximumLost)
{
  auto walk = WalkConfig();
  walk.m_distanceFilterMeters = 0;
  walk.m_lapUnitMeters = 0;
  auto const lostAt = [&](std::vector<Input> const & inputs, double from, double to)
  {
    WorkoutSession session(walk, "", kMonoStart, kWallStart);
    Run run;
    Feed(session, inputs, 0, from, kMonoStart, kWallStart, run);
    for (double t = from; t <= to; t += 1)
    {
      Feed(session, inputs, t, t, kMonoStart, kWallStart, run);
      if (session.GetSnapshot(kMonoStart + t).m_positionLost)
        return t;
    }
    return -1.0;
  };
  for (double const motion : {-1.0, 0.0, 1.0})
  {
    std::vector<Input> inputs;
    for (int t = 0; t <= 60; ++t)
      inputs.push_back(FixAt(t, At(1.4 * t, 0, 1.4)));
    if (motion >= 0)
      inputs.push_back({61, Input::Kind::Motion, {}, motion});
    TEST_EQUAL(lostAt(inputs, 61, 200), 90.0, (motion));
    auto const golden = RunGolden(walk, inputs, 200, {80, 95, 150}, "maximum_silent");
    UNUSED_VALUE(golden);
  }

  // Standing 5 min after the walk: a position each second within the GPS's few meters.
  Noise noise(7);
  std::vector<Input> inputs;
  for (int t = 0; t <= 60; ++t)
    inputs.push_back(FixAt(t, At(1.4 * t, 0, 1.4)));
  for (int t = 61; t <= 360; ++t)
    inputs.push_back(FixAt(t, At(84 + noise(1.5), noise(1.5), 0.1)));
  // They end at 360 s, the user standing on.
  TEST_EQUAL(lostAt(inputs, 61, 420), 390.0, ());
  auto const golden = RunGolden(walk, inputs, 360, {120, 300}, "maximum_stop");
  TEST_EQUAL(Count(golden.m_run.m_events, EventType::Paused, false), 1, (golden.m_run.m_events));
}

// V-12 (watchOS F5, Wear OS F7): a walk, then a stop. Without positions the pace goes once the next one was due
// (max(3 s, 2 * filter / v)), told by the deadline; with the GPS's speed going to 0 it decays under a pace.
UNIT_TEST(WorkoutSession_GoldenStopAfterWalk)
{
  for (bool const doppler : {true, false})
  {
    auto config = WalkConfig();
    config.m_autoPause = false;
    config.m_lapUnitMeters = 0;
    std::vector<Input> inputs;
    for (int t = 0; t <= 60; ++t)
      inputs.push_back(FixAt(t, At(1.0 * t, 0, doppler ? std::optional<double>(1.0) : std::nullopt)));
    auto const golden = RunGolden(config, inputs, 160, {60, 62, 75, 160}, doppler ? "stop_doppler" : "stop_plain");
    auto const & session = *golden.m_live;
    // Ended: the snapshot of the end. The live values at a time come from a session fed as far.
    WorkoutSession probe(config, "", kMonoStart, kWallStart);
    Run run;
    Feed(probe, inputs, 0, 60, kMonoStart, kWallStart, run);
    // Without the GPS's speed, by the steps of at least 3 m, and the stop's speed by the way of the last 10 s.
    TEST_ALMOST_EQUAL_ABS(*probe.GetSnapshot(kMonoStart + 60).m_currentSpeed, 1.0, doppler ? 1e-6 : 0.15, (doppler));
    double const goes = *probe.GetNextDeadline(kMonoStart + 60) - kMonoStart;
    TEST_ALMOST_EQUAL_ABS(goes, 60 + 2 * 5 / 1.0, doppler ? 1e-6 : 3.0, (doppler));
    TEST(probe.GetSnapshot(kMonoStart + goes - 0.5).m_currentSpeed, (doppler));
    TEST(!probe.GetSnapshot(kMonoStart + goes + 0.5).m_currentSpeed, (doppler));
    TEST_EQUAL(session.GetState(), State::Ended, ());
  }

  // Standing with the GPS on (no filter) and its speed at 0: under the slowest pace in seconds.
  auto config = WalkConfig();
  config.m_autoPause = false;
  config.m_distanceFilterMeters = 0;
  std::vector<Input> inputs;
  for (int t = 0; t <= 60; ++t)
    inputs.push_back(FixAt(t, At(std::min(t, 40) * 1.0, 0, t <= 40 ? 1.0 : 0.0)));
  auto const golden = RunGolden(config, inputs, 60, {40, 50}, "stop_standing");
  WorkoutSession probe(config, "", kMonoStart, kWallStart);
  Run run;
  Feed(probe, inputs, 0, 48, kMonoStart, kWallStart, run);
  TEST_LESS(*probe.GetSnapshot(kMonoStart + 48).m_currentSpeed, workout_metrics::kMinPaceSpeed, ());
  UNUSED_VALUE(golden);
}

// V-17 (watchOS F6, Wear OS F4): a ride, then no position for 125 s, then on again. The position is lost after
// max(30 s, twice the silence of a stop), told by the deadline, not before; a position ends it. The same for a walk
// with the saving GPS after 2 min.
UNIT_TEST(WorkoutSession_GoldenGpsLost)
{
  auto config = WalkConfig();
  config.m_vehicle = routing::VehicleType::Bicycle;
  config.m_kind = WorkoutKind::Ride;
  config.m_distanceFilterMeters = 10;
  config.m_isFree = false;
  config.m_lapUnitMeters = 0;
  std::vector<Input> inputs;
  for (int t = 0; t <= 240; ++t)
  {
    if (t > 60 && t <= 185)
      continue;
    inputs.push_back(FixAt(t, At(5.0 * t, 0, 5.0)));
  }
  auto const golden = RunGolden(config, inputs, 240, {60, 89, 91, 150, 186, 200}, "lost_ride");
  TEST_EQUAL(Count(golden.m_run.m_events, EventType::Paused, false), 1, (golden.m_run.m_events));
  TEST_EQUAL(Count(golden.m_run.m_events, EventType::Resumed, false), 1, (golden.m_run.m_events));

  WorkoutSession ride(config, "", kMonoStart, kWallStart);
  Run run;
  Feed(ride, inputs, 0, 80, kMonoStart, kWallStart, run);
  // Lost at 60 + max(30, 2 * 10 s): the stop by the silence first, at 70 s, dated at the last position.
  TEST_EQUAL(ride.GetState(), State::AutoPaused, ());
  TEST(!ride.GetSnapshot(kMonoStart + 80).m_positionLost, ());
  TEST_ALMOST_EQUAL_ABS(*ride.GetNextDeadline(kMonoStart + 80), kMonoStart + 90, 1e-9, ());
  TEST(ride.GetSnapshot(kMonoStart + 90).m_positionLost, ());
  TEST(!ride.GetSnapshot(kMonoStart + 90).m_currentSpeed, ());
  // Nothing changes on: no deadline busy.
  TEST(!ride.GetNextDeadline(kMonoStart + 91), ());
  Feed(ride, inputs, 81, 186, kMonoStart, kWallStart, run);
  TEST(!ride.GetSnapshot(kMonoStart + 186).m_positionLost, ());

  // The user's pause: never lost.
  ride.SetPaused(kMonoStart + 187, true);
  TEST(!ride.GetSnapshot(kMonoStart + 400).m_positionLost, ());

  // A walk with the saving GPS, the motion moving: 2 * 60 s.
  auto walk = WalkConfig();
  walk.m_distanceFilterMeters = 20;
  WorkoutSession saving(walk, "", kMonoStart, kWallStart);
  saving.OnMotion(kMonoStart, false);
  saving.OnFix(kMonoStart, At(0, 0, 1.0));
  TEST(!saving.GetSnapshot(kMonoStart + 119).m_positionLost, ());
  TEST(saving.GetSnapshot(kMonoStart + 120).m_positionLost, ());
  // None before the first position either; without the motion's word the silence is a stop.
  WorkoutSession none(walk, "", kMonoStart, kWallStart);
  TEST(!none.GetSnapshot(kMonoStart + 120).m_positionLost, ());
  none.OnMotion(kMonoStart + 120, false);
  TEST(none.GetSnapshot(kMonoStart + 120).m_positionLost, ());

  // A rest of the precise GPS (the user stands still, the app passes no position on) is no lost GPS, however long;
  // after it the wait counts anew. The rest is journaled with the plan.
  auto rest = WalkConfig();
  rest.m_autoPause = false;
  std::vector<Input> resting;
  resting.push_back({0, Input::Kind::Motion, {}, 0});
  for (int t = 0; t <= 60; ++t)
    resting.push_back(FixAt(t, At(1.4 * t, 0, 1.4)));
  resting.push_back({90, Input::Kind::RestPlan, {}, 20});
  resting.push_back({400, Input::Kind::Plan, {}, 5});
  auto const golden2 = RunGolden(rest, resting, 450, {89, 200, 399, 410, 461}, "lost_rest");
  WorkoutSession probe(rest, "", kMonoStart, kWallStart);
  Run run2;
  Feed(probe, resting, 0, 89, kMonoStart, kWallStart, run2);
  TEST(!probe.GetSnapshot(kMonoStart + 89).m_positionLost, ());
  Feed(probe, resting, 90, 399, kMonoStart, kWallStart, run2);
  TEST(!probe.GetSnapshot(kMonoStart + 399).m_positionLost, ());
  Feed(probe, resting, 400, 410, kMonoStart, kWallStart, run2);
  TEST(!probe.GetSnapshot(kMonoStart + 459).m_positionLost, ());
  TEST(probe.GetSnapshot(kMonoStart + 460).m_positionLost, ());
  UNUSED_VALUE(golden2);
}

// Review 2 R3-14: the progress along a followed line is journaled when it comes on or goes back by 25 m, a new line's
// 0 always, not each wobble of the meters left while standing; a replay goes on from the same.
UNIT_TEST(WorkoutSession_Progress)
{
  auto const path = TempPath("progress");
  auto config = WalkConfig();
  config.m_isFree = false;
  WorkoutSession live(config, path, kMonoStart, kWallStart);
  auto const passedAfter = [&](double seconds, double meters)
  {
    live.OnProgress(kMonoStart + seconds, meters);
    return live.GetPassedMeters();
  };
  TEST(!live.GetPassedMeters(), ());
  TEST_EQUAL(passedAfter(1, 0), std::optional<double>(0), ());
  TEST_EQUAL(passedAfter(2, 10), std::optional<double>(0), ());
  TEST_EQUAL(passedAfter(3, 30), std::optional<double>(30), ());
  // Back 10 m: the meters left wobbling.
  TEST_EQUAL(passedAfter(4, 20), std::optional<double>(30), ());
  TEST_EQUAL(passedAfter(5, 4), std::optional<double>(4), ());
  TEST_EQUAL(passedAfter(6, 60), std::optional<double>(60), ());
  // A new line, however close.
  TEST_EQUAL(passedAfter(7, 0), std::optional<double>(0), ());
  TEST_EQUAL(passedAfter(8, 0), std::optional<double>(0), ());
  live.Tick(kMonoStart + 40, kWallStart + 40'000);
  auto const contents = Read(path);
  TEST(contents, ());
  size_t progress = 0;
  for (auto const & record : contents->m_records)
    progress += std::holds_alternative<Progress>(record.m_data) ? 1 : 0;
  TEST_EQUAL(progress, 5, (contents->m_records));
  TEST_EQUAL(WorkoutSession::Replay(*contents)->GetPassedMeters(), std::optional<double>(0), ());
  std::filesystem::remove(path);
}

// Review 2 R3-7: without auto-pause the silence still stops the quality's own detector (moving, lost). A position
// that comes after that tick, measured before it, keeps its time: the tick is journaled before it, so the replay sees
// the stop first as well.
UNIT_TEST(WorkoutSession_LatePositionAfterSilentStop)
{
  auto const path = TempPath("floor");
  auto config = WalkConfig();
  config.m_autoPause = false;
  config.m_lapUnitMeters = 0;
  WorkoutSession live(config, path, kMonoStart, kWallStart);
  for (int t = 0; t <= 60; ++t)
    live.OnFix(kMonoStart + t, At(1.4 * t, 0, 1.4));
  // The stop by the silence is due at 75 s (15 s with the filter of 5 m).
  live.Tick(kMonoStart + 80, kWallStart + 80'000);
  TEST(!live.GetSnapshot(kMonoStart + 80).m_isMoving, ());
  // Late: measured at 70 s.
  live.OnFix(kMonoStart + 70, At(1.4 * 61, 0, 1.4));
  auto const snapshot = live.GetSnapshot(kMonoStart + 81);
  live.Tick(kMonoStart + 81, kWallStart + 81'000);
  auto const contents = Read(path);
  TEST(contents, ());
  auto const & records = contents->m_records;
  auto const late = std::find_if(records.rbegin(), records.rend(),
                                 [](Record const & r) { return std::holds_alternative<Fix>(r.m_data); });
  TEST(late != records.rend(), ());
  TEST_EQUAL(late->m_timeMs, 70'000, ());
  TEST_EQUAL(std::next(late)->m_timeMs, 80'000, ());
  TEST_EQUAL(WorkoutSession::Replay(*contents)->GetSnapshot(81), snapshot, ());
  std::filesystem::remove(path);
}

// PWR-19: positions that come together. A walk round the blocks of 60 m, a position each 4 s.
Fix AtBlock(double meters)
{
  double const along = std::fmod(meters, 120);
  double const before = 60 * std::floor(meters / 120);
  return along < 60 ? At(before + along, before, 1.4) : At(before + 60, before + along - 60, 1.4);
}

// The walk's positions by `size` at a time, each batch when its last one is measured, the ones before it dropped unless
// `keepsAll`; with `ticks` the silence is seen before each batch.
std::unique_ptr<WorkoutSession> WalkInBatches(std::string const & path, int size, bool keepsAll, bool ticks)
{
  auto session = std::make_unique<WorkoutSession>(WalkConfig(), path, kMonoStart, kWallStart);
  for (int i = 0; i <= 150; i += size)
  {
    double const now = 4 * i;
    if (ticks)
      session->Tick(kMonoStart + now, kWallStart + static_cast<int64_t>(now * 1000));
    for (int j = std::max(i - size + 1, 0); keepsAll && j < i; ++j)
      session->OnFix(kMonoStart + 4 * j, AtBlock(1.4 * 4 * j), true /* isEarlier */);
    session->OnFix(kMonoStart + now, AtBlock(1.4 * now));
  }
  return session;
}

UNIT_TEST(WorkoutSession_BatchIsTheSameWay)
{
  auto const path = TempPath("batch");
  auto const singly = WalkInBatches("", 1, true, false);
  auto const batch = WalkInBatches(path, 5, true, false);
  TEST(batch->GetTrack() == singly->GetTrack(), ());
  auto const at = kMonoStart + 600;
  TEST_EQUAL(batch->GetSnapshot(at), singly->GetSnapshot(at), ());
  TEST_LESS(WalkInBatches("", 5, false, false)->GetSnapshot(at).m_meters, 0.95 * batch->GetSnapshot(at).m_meters, ());

  auto const contents = Read(path);
  TEST(contents, ());
  int batches = 0;
  int positions = 0;
  for (auto const & record : contents->m_records)
  {
    if (auto const * b = std::get_if<Batch>(&record.m_data))
    {
      ++batches;
      positions += b->m_positions;
    }
  }
  TEST_EQUAL(batches, 30, ());
  TEST_EQUAL(positions, 150, ());
  std::filesystem::remove(path);
}

// The silence before a batch is told as a stop by a tick just before it: the positions keep their times all the same.
UNIT_TEST(WorkoutSession_BatchAfterSilentStop)
{
  auto const at = kMonoStart + 600;
  auto const singly = WalkInBatches("", 1, true, true);
  auto const & track = singly->GetTrack();
  double const meters = singly->GetSnapshot(at).m_meters;
  for (int const size : {5, 10, 15})
  {
    auto const path = TempPath("batch_silent");
    auto const batch = WalkInBatches(path, size, true, true);
    TEST_ALMOST_EQUAL_ABS(batch->GetSnapshot(at).m_meters, meters, 0.1, (size));
    TEST_EQUAL(batch->GetTrack().size(), track.size(), (size));
    TEST(batch->GetPauses().empty(), (size));
    auto const contents = Read(path);
    TEST(contents, ());
    TEST(WorkoutSession::Replay(*contents)->GetTrack() == batch->GetTrack(), (size));
    TEST_EQUAL(WorkoutSession::Replay(*contents)->GetSnapshot(600), batch->GetSnapshot(at), (size));
    std::filesystem::remove(path);
  }
}

// An app the system lets sleep between the positions has no ticks: a rest of 4 min is the same pause by the next
// position.
UNIT_TEST(WorkoutSession_RestWithoutTicks)
{
  auto const walk = [](bool hasTicks)
  {
    auto session = std::make_unique<WorkoutSession>(WalkConfig(), "", kMonoStart, kWallStart);
    double east = 0;
    for (int t = 0; t <= 840; ++t)
    {
      if (hasTicks)
        session->Tick(kMonoStart + t, kWallStart + t * 1000);
      bool const isStanding = t > 300 && t < 540;
      // The coarse plan of a rest: 20 m from it the user is seen to go on.
      if (isStanding || t % 4 != 0)
        continue;
      if (t > 0)
        east += t == 540 ? 20 : 1.4 * 4;
      session->OnFix(kMonoStart + t, At(east, 0, 1.4));
    }
    return session;
  };
  auto const ticking = walk(true);
  auto const sleeping = walk(false);
  TEST_EQUAL(ticking->GetPauses().size(), 1, ());
  TEST(sleeping->GetPauses() == ticking->GetPauses(), ());
  TEST(sleeping->GetTrack() == ticking->GetTrack(), ());
  TEST_EQUAL(sleeping->GetSnapshot(kMonoStart + 840), ticking->GetSnapshot(kMonoStart + 840), ());
}

// A position again or older adds nothing; of a batch, nor does one from before the start or from a pause by hand.
UNIT_TEST(WorkoutSession_BatchFromBefore)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  session.OnFix(-8, At(-50, 0, 1.4), true /* isEarlier */);
  session.OnFix(-4, At(-45, 0, 1.4), true /* isEarlier */);
  TEST(session.GetTrack().empty(), ());
  for (int t = 0; t <= 60; t += 4)
    session.OnFix(t, At(1.4 * t, 0, 1.4));
  auto const track = session.GetTrack();
  double const meters = session.GetSnapshot(60).m_meters;
  session.OnFix(52, At(1.4 * 52, 0, 1.4), true /* isEarlier */);
  session.OnFix(60, At(84, 0, 1.4), true /* isEarlier */);
  session.OnFix(60, At(84, 0, 1.4));
  TEST(session.GetTrack() == track, ());
  TEST_EQUAL(session.GetSnapshot(60).m_meters, meters, ());

  session.SetPaused(61, true);
  session.SetPaused(80, false);
  for (int t = 64; t < 80; t += 4)
    session.OnFix(t, At(1.4 * t, 0, 1.4), true /* isEarlier */);
  TEST(session.GetTrack() == track, ());
  session.OnFix(84, At(1.4 * 84, 0, 1.4), true /* isEarlier */);
  session.OnFix(88, At(1.4 * 88, 0, 1.4));
  TEST_EQUAL(session.GetTrack().size(), track.size() + 2, ());
  TEST_ALMOST_EQUAL_ABS(session.GetSnapshot(88).m_meters, meters + 1.4 * 4, 0.1, ());
}

// A slope at an even speed, a position each `step` seconds by `size` at a time, the pressure each second by itself.
std::unique_ptr<WorkoutSession> SlopeInBatches(std::string const & path, bool isBicycle, double speed, double slope,
                                               int step, int size)
{
  auto config = WalkConfig();
  if (isBicycle)
  {
    config.m_kind = WorkoutKind::Ride;
    config.m_vehicle = routing::VehicleType::Bicycle;
  }
  auto session = std::make_unique<WorkoutSession>(config, path, 0, kWallStart);
  auto const add = [&](int t, bool isEarlier)
  {
    auto fix = At(speed * t, 0, speed);
    fix.m_altitude = 1500 + slope * speed * t;
    session->OnFix(t, fix, isEarlier);
  };
  for (int t = 0; t <= 600; ++t)
  {
    session->OnPressure(t, 101'325 * std::exp(-(1500 + slope * speed * t) / 8434));
    if (t % (step * size) == 0)
    {
      for (int earlier = std::max(t - (size - 1) * step, 0); earlier < t; earlier += step)
        add(earlier, true /* isEarlier */);
      add(t, false /* isEarlier */);
    }
    session->Tick(t, kWallStart + t * 1000);
  }
  return session;
}

// The barometer stands at the newest position's height when a batch comes: each position has the height of its own
// time, a slope and no stairs.
UNIT_TEST(WorkoutSession_BatchOnASlope)
{
  struct Slope
  {
    bool m_isBicycle;
    double m_speed;
    double m_slope;
    int m_step;
    std::vector<int> m_sizes;
  };
  // The last one is faster than 28 m/s, told from a car by its descent (IsDescending): also within one long batch.
  for (auto const & slope :
       {Slope{false, 1.1, 0.15, 4, {5, 10}}, Slope{true, 9, -0.08, 2, {5, 10}}, Slope{true, 29.5, -0.12, 1, {10, 100}}})
  {
    auto const run = [&slope](std::string const & path, int size)
    { return SlopeInBatches(path, slope.m_isBicycle, slope.m_speed, slope.m_slope, slope.m_step, size); };
    auto const singly = run("", 1);
    auto const samples = singly->GetSummary().m_samples;
    TEST_ALMOST_EQUAL_ABS(singly->GetSnapshot(600).m_meters, 600 * slope.m_speed, 1.0, ());
    for (int const size : slope.m_sizes)
    {
      auto const path = TempPath("batch_slope");
      auto const batch = run(path, size);
      auto const now = batch->GetSnapshot(600);
      auto const nowSingly = singly->GetSnapshot(600);
      TEST_EQUAL(now.m_state, nowSingly.m_state, (size, slope.m_speed));
      TEST_ALMOST_EQUAL_ABS(now.m_meters, nowSingly.m_meters, 0.1, (size, slope.m_speed));
      TEST_ALMOST_EQUAL_ABS(*now.m_altitude, *nowSingly.m_altitude, 0.1, (size, slope.m_speed));
      TEST_ALMOST_EQUAL_ABS(*now.m_ascent, *nowSingly.m_ascent, 0.1, (size, slope.m_speed));
      TEST_ALMOST_EQUAL_ABS(*now.m_descent, *nowSingly.m_descent, 0.1, (size, slope.m_speed));
      TEST_EQUAL(batch->GetTrack().size(), singly->GetTrack().size(), (size, slope.m_speed));
      for (size_t i = 0; i < batch->GetTrack().size(); ++i)
      {
        TEST_ALMOST_EQUAL_ABS(*batch->GetTrack()[i].m_altitude, *singly->GetTrack()[i].m_altitude, 0.1,
                              (i, size, slope.m_speed));
      }
      auto const batchSamples = batch->GetSummary().m_samples;
      TEST_EQUAL(batchSamples.size(), samples.size(), (size, slope.m_speed));
      for (size_t i = 0; i < samples.size(); ++i)
        TEST_ALMOST_EQUAL_ABS(*batchSamples[i].m_altitude, *samples[i].m_altitude, 0.1, (i, size, slope.m_speed));

      auto const contents = Read(path);
      TEST(contents, ());
      auto const replay = WorkoutSession::Replay(*contents);
      TEST(replay->GetTrack() == batch->GetTrack(), (size, slope.m_speed));
      TEST_EQUAL(replay->GetSnapshot(600), batch->GetSnapshot(600), (size, slope.m_speed));
      std::filesystem::remove(path);
    }
  }
}

ms::LatLon LatLonAt(double east, double north)
{
  auto const fix = At(east, north);
  return {fix.m_lat, fix.m_lon};
}

// Marks belong to the outing: numbered in it, the same spot one mark, kept by a replay and by a recovery after a kill,
// which goes on with their numbers.
UNIT_TEST(WorkoutSession_Marks)
{
  auto const path = TempPath("marks");
  auto const inputs = Walk();
  Run run;
  std::vector<WorkoutSession::Mark> marks;
  {
    WorkoutSession session(WalkConfig(), path, kMonoStart, kWallStart);
    TEST(!session.GetLastPosition(), ());
    Feed(session, inputs, 0, 300, kMonoStart, kWallStart, run);
    TEST(session.GetLastPosition(), ());
    auto const first = session.DropMark(kMonoStart + 300, LatLonAt(420, 0));
    TEST(first && first->m_isNew, ());
    TEST_EQUAL(first->m_mark.m_number, 1, ());
    TEST_EQUAL(first->m_mark.m_seconds, 300, ());
    // Pressed twice, the GPS 14 m off the second time: the same mark; 16 m off it is another.
    auto const again = session.DropMark(kMonoStart + 301, LatLonAt(420, 14));
    TEST(again && !again->m_isNew, ());
    TEST_EQUAL(again->m_mark, first->m_mark, ());
    TEST_EQUAL(session.GetMarks().size(), 1, ());
    auto const second = session.DropMark(kMonoStart + 302, LatLonAt(420, 16));
    TEST(second && second->m_isNew, ());
    TEST_EQUAL(second->m_mark.m_number, 2, ());
    // Back at the first after the second: a mark of its own, the way passes there again.
    TEST(session.DropMark(kMonoStart + 303, LatLonAt(420, 0))->m_isNew, ());
    // Paused as well.
    Feed(session, inputs, 304, 400, kMonoStart, kWallStart, run);
    session.SetPaused(kMonoStart + 400, true);
    TEST(session.DropMark(kMonoStart + 410, LatLonAt(560, 0))->m_isNew, ());
    marks = session.GetMarks();
    TEST_EQUAL(marks.size(), 4, ());
    // Killed here.
  }
  auto const contents = Read(path);
  TEST(contents, ());
  TEST(WorkoutSession::Replay(*contents)->GetMarks() == marks, ());
  auto const recovered = WorkoutSession::Recover(path, 100, kWallStart + 500'000);
  TEST(recovered, ());
  TEST(recovered->GetMarks() == marks, ());
  TEST(!recovered->DropMark(101, LatLonAt(560, 5))->m_isNew, ());
  TEST_EQUAL(recovered->DropMark(102, LatLonAt(700, 0))->m_mark.m_number, 5, ());
  recovered->End(110, kWallStart + 510'000);
  TEST(!recovered->DropMark(111, LatLonAt(900, 0)), ());
  std::filesystem::remove(path);
}

// Dropped while the position is lost the mark is not at the last known place: it waits for the next position, is no
// second mark there, and the same after a replay and a kill; also when the user, who walked on, stopped to mark.
UNIT_TEST(WorkoutSession_MarkInAGap)
{
  auto const path = TempPath("mark_in_a_gap");
  auto const inputs = Walk();
  for (bool const stops : {false, true})
  {
    for (bool const isKilled : {false, true})
    {
      Run run;
      auto session = std::make_unique<WorkoutSession>(WalkConfig(), path, kMonoStart, kWallStart);
      session->OnMotion(kMonoStart, false /* isStill */);
      Feed(*session, inputs, 0, 300, kMonoStart, kWallStart, run);
      auto const last = *session->GetLastPosition();
      TEST(!session->DropMark(kMonoStart + 300, last)->m_isWaiting, ());
      for (int t = 301; t < 600; ++t)
        session->Tick(kMonoStart + t, kWallStart + t * 1000);
      if (stops)
        session->OnMotion(kMonoStart + 599, true /* isStill */);
      auto const waiting = session->DropMark(kMonoStart + 600, last);
      TEST(waiting && waiting->m_isNew && waiting->m_isWaiting, (stops));
      TEST_EQUAL(waiting->m_mark.m_number, 2, ());
      TEST_EQUAL(session->GetWaitingMark()->m_number, 2, ());
      TEST_EQUAL(session->GetMarkToTell(), 2, ());
      auto const again = session->DropMark(kMonoStart + 601, last);
      TEST(again && !again->m_isNew && again->m_isWaiting, ());
      TEST_EQUAL(again->m_mark.m_number, 2, ());
      TEST_EQUAL(session->GetMarks().size(), 1, ());
      double mono = kMonoStart + 700;
      if (isKilled)
      {
        session.reset();
        mono = 100;
        session = WorkoutSession::Recover(path, mono, kWallStart + 700'000);
        TEST(session && session->IsMarkWaiting(), ());
        // Answered before the kill; the lost position's notice still says that it waits.
        TEST(!session->GetMarkToTell(), ());
        TEST_EQUAL(session->GetWaitingMark()->m_number, 2, ());
        TEST_EQUAL(session->GetMarks().size(), 1, ());
      }
      auto fix = At(820, 0);
      session->OnFix(mono + 1, fix);
      TEST(!session->IsMarkWaiting(), ());
      auto const marks = session->GetMarks();
      TEST_EQUAL(marks.size(), 2, ());
      TEST_LESS(ms::DistanceOnEarth(marks[1].m_position, LatLonAt(820, 0)), 1, ());
      TEST_EQUAL(marks[1].m_seconds, 600, ());
      // Found again: the same spot is the same mark.
      TEST(!session->DropMark(mono + 2, LatLonAt(825, 0))->m_isNew, ());
      session.reset();
      TEST(WorkoutSession::Replay(*Read(path))->GetMarks() == marks, (stops, isKilled));
      std::filesystem::remove(path);
    }
  }

  // Ended before any position came: kept, at the last one known.
  Run run;
  WorkoutSession session(WalkConfig(), "", kMonoStart, kWallStart);
  session.OnMotion(kMonoStart, false /* isStill */);
  Feed(session, inputs, 0, 300, kMonoStart, kWallStart, run);
  TEST(session.DropMark(kMonoStart + 600, *session.GetLastPosition())->m_isWaiting, ());
  session.End(kMonoStart + 610, kWallStart + 610'000);
  TEST_EQUAL(session.GetMarks().size(), 1, ());
  TEST_LESS(ms::DistanceOnEarth(session.GetMarks()[0].m_position, *session.GetLastPosition()), 1, ());
}

// Pressed before the first position, at the start or after a relaunch, which does not know yet that the position is
// lost: the mark waits for it, over another kill too, and is where it comes, not where the user was before.
UNIT_TEST(WorkoutSession_MarkBeforeAPosition)
{
  auto const path = TempPath("mark_before_a_position");
  auto const inputs = Walk();
  for (bool const isRelaunched : {false, true})
  {
    Run run;
    double mono = kMonoStart;
    int64_t wall = kWallStart;
    auto session = std::make_unique<WorkoutSession>(WalkConfig(), path, mono, wall);
    auto const kill = [&]
    {
      session.reset();
      session = WorkoutSession::Recover(path, mono = 100, wall += 600'000);
      TEST(session, ());
    };
    int number = 1;
    if (isRelaunched)
    {
      Feed(*session, inputs, 0, 300, mono, wall, run);
      TEST_EQUAL(session->DropMark(mono + 300, session->GetLastPosition())->m_mark.m_number, number++, ());
      kill();
    }
    size_t const before = session->GetMarks().size();
    auto const waiting = session->DropMark(mono + 1, {});
    TEST(waiting && waiting->m_isNew && waiting->m_isWaiting, (isRelaunched));
    TEST_EQUAL(waiting->m_mark.m_number, number, ());
    TEST_EQUAL(session->GetMarkToTell(), number, ());
    TEST_EQUAL(session->GetMarks().size(), before, ());
    // Pressed again it is that mark: both would be at one place.
    auto const again = session->DropMark(mono + 5, {});
    TEST(again && !again->m_isNew && again->m_isWaiting, ());
    TEST_EQUAL(again->m_mark, waiting->m_mark, ());

    kill();
    TEST(session->IsMarkWaiting(), ());
    TEST_EQUAL(session->GetWaitingMark()->m_number, number, ());
    TEST_EQUAL(session->GetMarks().size(), before, ());
    TEST(!session->DropMark(mono + 1, {})->m_isNew, ());

    session->OnFix(mono + 2, At(820, 0));
    TEST(!session->IsMarkWaiting(), ());
    TEST_EQUAL(session->GetMarks().size(), before + 1, ());
    TEST_LESS(ms::DistanceOnEarth(session->GetMarks().back().m_position, LatLonAt(820, 0)), 1, ());

    // The next one that waits comes after it.
    kill();
    TEST_EQUAL(session->DropMark(mono + 1, {})->m_mark.m_number, number + 1, ());
    session->OnFix(mono + 2, At(1000, 0));
    auto const marks = session->GetMarks();
    TEST_EQUAL(marks.size(), before + 2, ());
    for (size_t i = 0; i < marks.size(); ++i)
      TEST_EQUAL(marks[i].m_number, i + 1, ());
    TEST_LESS(ms::DistanceOnEarth(marks.back().m_position, LatLonAt(1000, 0)), 1, ());
    TEST_LESS(marks[before].m_seconds, marks[before + 1].m_seconds, ());
    session.reset();
    TEST(WorkoutSession::Replay(*Read(path))->GetMarks() == marks, ());
    std::filesystem::remove(path);
  }

  // Ended without any position: no mark.
  {
    WorkoutSession session(WalkConfig(), path, kMonoStart, kWallStart);
    TEST(session.DropMark(kMonoStart + 5, {})->m_isWaiting, ());
    session.End(kMonoStart + 60, kWallStart + 60'000);
    TEST(session.GetMarks().empty() && !session.IsMarkWaiting(), ());
  }
  TEST(WorkoutSession::Replay(*Read(path))->GetMarks().empty(), ());
  std::filesystem::remove(path);

  // Ended after a relaunch without a new one: at the last one known, not at none.
  Run run;
  auto session = std::make_unique<WorkoutSession>(WalkConfig(), path, kMonoStart, kWallStart);
  Feed(*session, inputs, 0, 300, kMonoStart, kWallStart, run);
  session.reset();
  session = WorkoutSession::Recover(path, 100, kWallStart + 600'000);
  session->DropMark(101, {});
  session->End(110, kWallStart + 610'000);
  TEST_EQUAL(session->GetMarks().size(), 1, ());
  TEST_EQUAL(session->GetMarks()[0].m_position, *session->GetLastPosition(), ());
  session.reset();
  std::filesystem::remove(path);
}

// The answer to the press is told for its time in a row, however long what matters more puts it off.
UNIT_TEST(WorkoutSession_MarkIsTold)
{
  double constexpr kTold = WorkoutSession::kMarkToldSeconds;
  Run run;
  WorkoutSession session(WalkConfig(), "", kMonoStart, kWallStart);
  Feed(session, Walk(), 0, 300, kMonoStart, kWallStart, run);
  double const mono = kMonoStart + 300;
  TEST(!session.GetMarkToTell() && !session.OnMarkTold(mono, true), ());

  // At once.
  session.DropMark(mono, LatLonAt(420, 0));
  TEST_EQUAL(session.GetMarkToTell(), 1, ());
  TEST_EQUAL(session.OnMarkTold(mono, true), kTold, ());
  TEST_ALMOST_EQUAL_ABS(*session.OnMarkTold(mono + 1, true), kTold - 1, 1e-9, ());
  TEST(!session.OnMarkTold(mono + kTold, true) && !session.GetMarkToTell(), ());

  // Near a turn for half a minute; then cut short: its whole time again. The same spot is told as well.
  TEST(!session.DropMark(mono + 10, LatLonAt(421, 0))->m_isNew, ());
  TEST(!session.OnMarkTold(mono + 10, false), ());
  TEST(!session.OnMarkTold(mono + 40, false), ());
  TEST_EQUAL(session.GetMarkToTell(), 1, ());
  TEST_EQUAL(session.OnMarkTold(mono + 41, true), kTold, ());
  TEST(!session.OnMarkTold(mono + 42, false), ());
  TEST_EQUAL(session.OnMarkTold(mono + 50, true), kTold, ());

  // Pressed again while it is told: from then on; of two only the last.
  session.DropMark(mono + 52, LatLonAt(500, 0));
  TEST_EQUAL(session.GetMarkToTell(), 2, ());
  TEST_ALMOST_EQUAL_ABS(*session.OnMarkTold(mono + 50 + kTold, true), 2.0, 1e-9, ());
  TEST(!session.OnMarkTold(mono + 52 + kTold, true) && !session.GetMarkToTell(), ());
}

// A mark is no input of the workout's numbers.
UNIT_TEST(WorkoutSession_MarksChangeNoNumbers)
{
  Run run, marked;
  auto const plain = LiveWalk("", run);
  WorkoutSession session(WalkConfig(), "", kMonoStart, kWallStart);
  auto const inputs = Walk();
  for (int t = 0; t < 1200; t += 100)
  {
    Feed(session, inputs, t, t + 99, kMonoStart, kWallStart, marked);
    session.DropMark(kMonoStart + t + 99, LatLonAt(t, 100));
  }
  Feed(session, inputs, 1200, 1200, kMonoStart, kWallStart, marked);
  session.End(kMonoStart + 1200, kWallStart + 1'200'000);
  TEST_EQUAL(session.GetMarks().size(), 12, ());
  TEST_EQUAL(session.GetSummary(), plain->GetSummary(), ());
}

// The committed journal of the walk: the format stays readable and replays to the same summary on every platform.
UNIT_TEST(WorkoutSession_Fixture)
{
  std::string const name = "test_data/wearable/walk.journal";
  // Run from the repository's root to write it anew.
  if (std::getenv("WEARABLE_REGENERATE_FIXTURE"))
  {
    Run run;
    LiveWalk(GetPlatform().WritableDir() + name, run);
  }
  auto const fixture = GetPlatform().TestsDataPathForFile(name);
  auto const contents = Read(fixture);
  TEST(contents, (fixture));
  auto const summary = WorkoutSession::Replay(*contents)->GetSummary();
  // The figures the bridges' tests expect as well.
  TEST_EQUAL(contents->m_records.size(), 1023, ());
  TEST_ALMOST_EQUAL_ABS(summary.m_totalSeconds, 1200.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(summary.m_movingSeconds, 960.0, 3.0, ());
  TEST_ALMOST_EQUAL_ABS(summary.m_meters, 1323.0, 10.0, ());
  TEST_EQUAL(summary.m_pauses.size(), 2, ());
  TEST_EQUAL(summary.m_handLaps.size(), 1, ());

  // The same as a live run of today's code: a change of the session's rules shows here.
  auto const path = TempPath("fixture");
  Run run;
  TEST_EQUAL(LiveWalk(path, run)->GetSummary(), summary, ());
  std::filesystem::remove(path);
}
}  // namespace workout_session_tests
