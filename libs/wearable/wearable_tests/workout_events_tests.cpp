#include "testing/testing.hpp"

#include "wearable/workout_events.hpp"

#include "geometry/mercator.hpp"

#include <cmath>

namespace workout_events_tests
{
using namespace wearable::workout_events;
using Event = AutoPause::Event;

// A point some meters east and north of a start in Klagenfurt.
m2::PointD At(double east, double north)
{
  return mercator::FromLatLon(46.62 + north / 111320.0, 14.30 + east / (111320.0 * 0.687));
}

// A walker stops for a minute, the GPS drifting by a few meters, and goes on: one pause, one resume.
// A position with the GPS's own speed, trusted.
AutoPause::Result Up(AutoPause & pause, m2::PointD const & point, double t, double speed, double accuracy)
{
  return pause.Update(point, t, speed, speed, accuracy);
}

UNIT_TEST(WorkoutEvents_AutoPauseStop)
{
  AutoPause pause(false /* bicycle */);
  double east = 0;
  int paused = 0, resumed = 0;
  auto const count = [&](Event event)
  {
    paused += event == Event::Paused;
    resumed += event == Event::Resumed;
  };
  for (int t = 0; t < 60; ++t, east += 1.4)
    count(Up(pause, At(east, 0), t, 1.4, 5).m_event);
  TEST(!pause.IsPaused(), ());
  for (int t = 60; t < 120; ++t)
    count(Up(pause, At(east + 3 * std::sin(t), 2 * std::cos(t)), t, 0.4 * std::abs(std::sin(t)), 5).m_event);
  TEST(pause.IsPaused(), ());
  TEST_EQUAL(paused, 1, ());
  TEST_EQUAL(resumed, 0, ());
  for (int t = 120; t < 140; ++t, east += 1.4)
    count(Up(pause, At(east, 0), t, 1.4, 5).m_event);
  TEST(!pause.IsPaused(), ());
  TEST_EQUAL(paused, 1, ());
  TEST_EQUAL(resumed, 1, ());
}

// Slow walking and short waits are not a stop.
UNIT_TEST(WorkoutEvents_AutoPauseShortWait)
{
  AutoPause pause(false);
  double east = 0;
  for (int t = 0; t < 30; ++t, east += 0.8)
    TEST_EQUAL(Up(pause, At(east, 0), t, 0.8, 5).m_event, Event::None, ());
  // Standing 5 s, under 8 s.
  for (int t = 30; t < 35; ++t)
    TEST_EQUAL(Up(pause, At(east, 0), t, 0, 5).m_event, Event::None, ());
  TEST(!pause.IsPaused(), ());
}

// A rider at a traffic light: paused after 4 s, resumed as soon as riding off.
UNIT_TEST(WorkoutEvents_AutoPauseTrafficLight)
{
  AutoPause pause(true /* bicycle */);
  double east = 0;
  for (int t = 0; t < 20; ++t, east += 6)
    Up(pause, At(east, 0), t, 6, 5);
  Event event = Event::None;
  int t = 20;
  for (; t < 30 && event != Event::Paused; ++t)
    event = Up(pause, At(east, 0), t, 0.2, 5).m_event;
  TEST_EQUAL(event, Event::Paused, ());
  TEST_LESS_OR_EQUAL(t, 26, ());
  for (; t < 50; ++t)
    TEST_EQUAL(Up(pause, At(east, 0), t, 0.1, 5).m_event, Event::None, ());
  // Off: 2 positions faster than 3 m/s.
  TEST_EQUAL(Up(pause, At(east + 4, 0), 50, 4, 5).m_event, Event::None, ());
  TEST_EQUAL(Up(pause, At(east + 9, 0), 51, 5, 5).m_event, Event::Resumed, ());
}

// The speed of the way of the last seconds, none standing; once paused, without a speed only the way from the stop
// resumes, measured from the mean of the positions standing.
UNIT_TEST(WorkoutEvents_AutoPauseWithoutSpeed)
{
  AutoPause pause(false);
  for (int t = 0; t < 20; ++t)
    Up(pause, At(t % 2 == 0 ? 6 : -6, 0), t, t == 0 ? -1 : 0, 5);
  TEST(pause.IsPaused(), ());
  // 14 m from the last position but 8 m from where the user stands.
  TEST_EQUAL(Up(pause, At(8, 0), 20, -1, 5).m_event, Event::None, ());
  // 20 m away, then farther: moving again; one position away is not enough.
  TEST_EQUAL(Up(pause, At(20, 0), 21, -1, 5).m_event, Event::None, ());
  TEST_EQUAL(Up(pause, At(24, 0), 22, -1, 5).m_event, Event::Resumed, ());
}

// The GPS silent while standing (its distance filter): a stop after 15 s, resumed by moving on.
UNIT_TEST(WorkoutEvents_AutoPauseSilentGps)
{
  AutoPause pause(false);
  double east = 0;
  int t = 0;
  for (; t < 30; t += 4, east += 5.6)
    Up(pause, At(east, 0), t, 1.4, 5);
  TEST_EQUAL(pause.Tick(t + 10).m_event, Event::None, ());
  TEST_EQUAL(pause.Tick(t + 16).m_event, Event::Paused, ());
  TEST_EQUAL(pause.Tick(t + 30).m_event, Event::None, ());
  // A coarse position 20 m on after a minute, then walking: resumed by the way or the speed.
  TEST_EQUAL(Up(pause, At(east + 20, 0), t + 76, -1, 100).m_event, Event::None, ());
  TEST_EQUAL(Up(pause, At(east + 40, 0), t + 90, -1, 100).m_event, Event::None, ());
  TEST_EQUAL(Up(pause, At(east + 60, 0), t + 104, -1, 100).m_event, Event::None, ());
  TEST_EQUAL(Up(pause, At(east + 80, 0), t + 118, -1, 100).m_event, Event::Resumed, ());
}

// The effective times: a slow stop at its start, a silent one at the last position, a resume moved back by the way.
UNIT_TEST(WorkoutEvents_AutoPauseTimes)
{
  AutoPause pause(false);
  for (int t = 0; t < 10; ++t)
    Up(pause, At(1.4 * t, 0), t, 1.4, 5);
  AutoPause::Result result;
  int t = 10;
  for (; result.m_event != Event::Paused; ++t)
    result = Up(pause, At(14, 0), t, 0.1, 5);
  TEST_EQUAL(result.m_time, 10.0, ());
  TEST(!pause.GetSilentDeadline(), ());
  // 16 m and 20 m away 25 s and 30 s later, walking at 2 m/s: left the stop 10 s before.
  TEST_EQUAL(Up(pause, At(30, 0), t + 25, 2, 5).m_event, Event::None, ());
  result = Up(pause, At(34, 0), t + 30, 2, 5);
  TEST_EQUAL(result.m_event, Event::Resumed, ());
  TEST_ALMOST_EQUAL_ABS(result.m_awayMeters, 20.0, 0.1, ());
  TEST_ALMOST_EQUAL_ABS(result.m_time, t + 20.0, 0.1, ());

  // Not before the last position at the stop.
  AutoPause silent(false);
  Up(silent, At(0, 0), 0, 1.4, 5);
  TEST_EQUAL(*silent.GetSilentDeadline(), 15.0, ());
  result = silent.Tick(40);
  TEST_EQUAL(result.m_event, Event::Paused, ());
  TEST_EQUAL(result.m_time, 0.0, ());
  TEST_EQUAL(Up(silent, At(100, 0), 42, -1, 5).m_event, Event::None, ());
  result = Up(silent, At(101.4, 0), 43, -1, 5);
  TEST_EQUAL(result.m_event, Event::Resumed, ());
  TEST_EQUAL(result.m_time, 0.0, ());
}

// The saving GPS (20 m) for a walker at 1 m/s and the low power one (10 m) at 0.6 m/s: positions each 20 s and
// 17 s, no pause (V-05).
UNIT_TEST(WorkoutEvents_AutoPauseDistanceFilter)
{
  for (auto const [filter, speed] : {std::pair{20.0, 1.0}, std::pair{10.0, 0.6}})
  {
    AutoPause pause(false, filter);
    double const step = filter / speed;
    for (double t = 0; t < 600; t += step)
    {
      TEST_EQUAL(Up(pause, At(speed * t, 0), t, speed, 5).m_event, Event::None, (filter, t));
      for (double tick = t; tick < t + step; tick += 1)
        TEST_EQUAL(pause.Tick(tick).m_event, Event::None, (filter, tick));
    }
  }
  // Bicycle: 20 m at 1.5 m/s is 20 s, the base of 10 s otherwise.
  AutoPause ride(true, 20);
  Up(ride, At(0, 0), 0, 6, 5);
  TEST_EQUAL(*ride.GetSilentDeadline(), 20.0, ());
  AutoPause precise(true, 5);
  TEST(!precise.GetSilentDeadline(), ());
  Up(precise, At(0, 0), 0, 6, 5);
  TEST_EQUAL(*precise.GetSilentDeadline(), 10.0, ());
}

// A plan change re-arms the wait: from the change, still dated at the last position.
UNIT_TEST(WorkoutEvents_AutoPausePlanChange)
{
  AutoPause pause(false);
  Up(pause, At(0, 0), 0, 1.4, 5);
  pause.SetDistanceFilter(20, 10);
  TEST_EQUAL(*pause.GetSilentDeadline(), 70.0, ());
  TEST_EQUAL(pause.Tick(69).m_event, Event::None, ());
  auto const result = pause.Tick(70);
  TEST_EQUAL(result.m_event, Event::Paused, ());
  TEST_EQUAL(result.m_time, 0.0, ());
}

UNIT_TEST(WorkoutEvents_Laps)
{
  Laps laps(1000);
  TEST(!laps.Update(900, 360), ());
  // Passing 1 km at 1100 m and 440 s: the lap of 1 km at 400 s.
  auto const first = laps.Update(1100, 440);
  TEST(first, ());
  TEST_EQUAL(first->m_number, 1, ());
  TEST_ALMOST_EQUAL_ABS(first->m_meters, 1000.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(first->m_seconds, 400.0, 1e-9, ());
  // By hand at 1500 m: 500 m since.
  auto const hand = laps.Mark(1500, 600);
  TEST_EQUAL(hand.m_number, 2, ());
  TEST_ALMOST_EQUAL_ABS(hand.m_meters, 500.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(hand.m_seconds, 200.0, 1e-9, ());
  // The next by distance a unit after the hand's.
  TEST(!laps.Update(2400, 950), ());
  auto const third = laps.Update(2500, 1000);
  TEST(third, ());
  TEST_EQUAL(third->m_number, 3, ());
  TEST_EQUAL(laps.GetCount(), 3, ());
}

// A loop: away 500 m and back after 10 min, told once; near the start at its beginning, not told.
UNIT_TEST(WorkoutEvents_BackAtStart)
{
  BackAtStart back(At(0, 0));
  TEST(!back.Update(At(10, 0), 30), ());
  TEST(!back.Update(At(500, 0), 300), ());
  TEST(!back.Update(At(100, 0), 500), ());
  TEST(back.Update(At(20, 0), 600), ());
  TEST(!back.Update(At(10, 0), 610), ());
  // Away again and back: told again.
  TEST(!back.Update(At(400, 0), 900), ());
  TEST(back.Update(At(5, 0), 1200), ());
}

// Too soon back: a short out and back under 5 min is not a loop's end.
UNIT_TEST(WorkoutEvents_BackAtStartTooSoon)
{
  BackAtStart back(At(0, 0));
  TEST(!back.Update(At(350, 0), 120), ());
  TEST(!back.Update(At(10, 0), 250), ());
}
}  // namespace workout_events_tests
