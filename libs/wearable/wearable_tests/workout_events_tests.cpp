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
    count(pause.Update(At(east, 0), t, 1.4, 5));
  TEST(!pause.IsPaused(), ());
  for (int t = 60; t < 120; ++t)
    count(pause.Update(At(east + 3 * std::sin(t), 2 * std::cos(t)), t, 0.4 * std::abs(std::sin(t)), 5));
  TEST(pause.IsPaused(), ());
  TEST_EQUAL(paused, 1, ());
  TEST_EQUAL(resumed, 0, ());
  for (int t = 120; t < 140; ++t, east += 1.4)
    count(pause.Update(At(east, 0), t, 1.4, 5));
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
    TEST_EQUAL(pause.Update(At(east, 0), t, 0.8, 5), Event::None, ());
  // Standing 5 s, under 8 s.
  for (int t = 30; t < 35; ++t)
    TEST_EQUAL(pause.Update(At(east, 0), t, 0, 5), Event::None, ());
  TEST(!pause.IsPaused(), ());
}

// A rider at a traffic light: paused after 4 s, resumed as soon as riding off.
UNIT_TEST(WorkoutEvents_AutoPauseTrafficLight)
{
  AutoPause pause(true /* bicycle */);
  double east = 0;
  for (int t = 0; t < 20; ++t, east += 6)
    pause.Update(At(east, 0), t, 6, 5);
  Event event = Event::None;
  int t = 20;
  for (; t < 30 && event != Event::Paused; ++t)
    event = pause.Update(At(east, 0), t, 0.2, 5);
  TEST_EQUAL(event, Event::Paused, ());
  TEST_LESS_OR_EQUAL(t, 26, ());
  for (; t < 50; ++t)
    TEST_EQUAL(pause.Update(At(east, 0), t, 0.1, 5), Event::None, ());
  // Off: 2 positions faster than 3 m/s.
  TEST_EQUAL(pause.Update(At(east + 4, 0), 50, 4, 5), Event::None, ());
  TEST_EQUAL(pause.Update(At(east + 9, 0), 51, 5, 5), Event::Resumed, ());
}

// Without the GPS's speed, the way between the positions.
UNIT_TEST(WorkoutEvents_AutoPauseWithoutSpeed)
{
  AutoPause pause(false);
  for (int t = 0; t < 20; ++t)
    pause.Update(At(0, 0), t, -1, 5);
  TEST(pause.IsPaused(), ());
  // 20 m away: moving again.
  TEST_EQUAL(pause.Update(At(20, 0), 21, -1, 5), Event::Resumed, ());
}

// The GPS silent while standing (its distance filter): a stop after 15 s, resumed by moving on.
UNIT_TEST(WorkoutEvents_AutoPauseSilentGps)
{
  AutoPause pause(false);
  double east = 0;
  int t = 0;
  for (; t < 30; t += 4, east += 5.6)
    pause.Update(At(east, 0), t, 1.4, 5);
  TEST_EQUAL(pause.Tick(t + 10), Event::None, ());
  TEST_EQUAL(pause.Tick(t + 16), Event::Paused, ());
  TEST_EQUAL(pause.Tick(t + 30), Event::None, ());
  // A coarse position 20 m on after a minute, then walking: resumed by the way or the speed.
  TEST_EQUAL(pause.Update(At(east + 20, 0), t + 76, -1, 100), Event::None, ());
  TEST_EQUAL(pause.Update(At(east + 40, 0), t + 90, -1, 100), Event::None, ());
  TEST_EQUAL(pause.Update(At(east + 60, 0), t + 104, -1, 100), Event::Resumed, ());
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
