#include "testing/testing.hpp"

#include "wearable/wearable_tests/gps_simulator.hpp"
#include "wearable/workout_session.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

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
  auto const path = std::filesystem::temp_directory_path() / ("wearable_session_" + name + ".journal");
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
      {
        PowerPlan plan;
        plan.m_distanceFilterMeters = input.m_value;
        session.OnPowerPlan(mono, plan);
        break;
      }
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
    TEST_EQUAL(replay->GetSnapshot(stop), liveSnapshot, (stop));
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
    TEST_ALMOST_EQUAL_ABS(summary.m_totalSeconds, 1200.0, 1.0, (size));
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
  TEST(session->TakeEvents().empty(), ());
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

  // The saving plan at 80 s, the last position at 72 s: the wait is 60 s from the change.
  PowerPlan plan;
  plan.m_distanceFilterMeters = 20;
  session.OnPowerPlan(80, plan);
  TEST_ALMOST_EQUAL_ABS(*session.GetNextDeadline(), 140.0, 1e-9, ());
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
  TEST(!user.GetNextDeadline(), ());
  TEST_EQUAL(user.GetSnapshot(300).m_meters, 0.0, ());

  // Bicycle: the silent stop at 10 s with the precise GPS.
  auto ride = WalkConfig();
  ride.m_vehicle = routing::VehicleType::Bicycle;
  WorkoutSession bike(ride, "", 0, kWallStart);
  bike.OnFix(0, At(0, 0, 6));
  TEST_ALMOST_EQUAL_ABS(*bike.GetNextDeadline(), 10.0, 1e-9, ());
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

  // Auto-paused, then off again 30 m away: the 30 m are added and the resume moved back.
  WorkoutSession resumed(WalkConfig(), "", 0, kWallStart);
  resumed.OnFix(0, At(0, 0, 1.4));
  resumed.OnFix(5, At(7, 0, 1.4));
  resumed.Tick(30, kWallStart);
  TEST_EQUAL(resumed.GetState(), State::AutoPaused, ());
  resumed.OnFix(60, At(37, 0, -1));
  auto const events = resumed.TakeEvents();
  TEST_EQUAL(events.size(), 2, (events));
  TEST_EQUAL(events[1].m_type, EventType::Resumed, ());
  // 30 m at a brisk 1 m/s: left 30 s before, capped at the last position (5 s).
  TEST_ALMOST_EQUAL_ABS(events[1].m_seconds, 30.0, 0.5, ());
  TEST_ALMOST_EQUAL_ABS(resumed.GetSnapshot(60).m_meters, 37.0, 0.2, ());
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
  // Without positions the way's speed decays to zero.
  TEST_ALMOST_EQUAL_ABS(*noisy.GetSnapshot(55).m_currentSpeed, 0.7, 0.1, ());
  TEST_ALMOST_EQUAL_ABS(*noisy.GetSnapshot(80).m_currentSpeed, 0.0, 1e-9, ());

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
