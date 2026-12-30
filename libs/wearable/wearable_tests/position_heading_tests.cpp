#include "testing/testing.hpp"

#include "wearable/position_heading.hpp"
#include "wearable/position_mark.hpp"
#include "wearable/wearable_tests/compass_cases.hpp"

#include "geometry/distance_on_sphere.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <vector>

namespace position_heading_tests
{
using namespace wearable;

double constexpr kCompassRate = 16;  // Wear OS's rotation vector at SENSOR_DELAY_UI.
double constexpr kPowerPlanFilter = 5;

double Difference(double a, double b)
{
  return std::remainder(a - b, 360.0);
}

// Gaussian noise of the same numbers on every platform (std::normal_distribution is not).
class Noise
{
public:
  explicit Noise(double sigma) : m_sigma(sigma) {}
  double operator()()
  {
    double const u1 = static_cast<double>(m_random() - m_random.min()) / (m_random.max() - m_random.min() + 1.0);
    double const u2 = static_cast<double>(m_random() - m_random.min()) / (m_random.max() - m_random.min() + 1.0);
    return m_sigma * std::sqrt(-2 * std::log(std::max(u1, 1e-12))) * std::cos(2 * std::numbers::pi * u2);
  }

private:
  double m_sigma;
  std::mt19937 m_random{20261221};
};

// In a trace: no value.
double constexpr kNone = -1000;

struct Trace
{
  std::vector<double> m_seconds;
  std::vector<double> m_degrees;

  // The largest distance from the angle after the time.
  double MaxOff(double angle, double fromSeconds) const
  {
    double result = 0;
    for (size_t i = 0; i < m_seconds.size(); ++i)
      if (m_seconds[i] >= fromSeconds)
        result = std::max(result, std::abs(Difference(m_degrees[i], angle)));
    return result;
  }

  // The standard deviation around the angle after the time.
  double Spread(double angle, double fromSeconds) const
  {
    double sum = 0;
    int count = 0;
    for (size_t i = 0; i < m_seconds.size(); ++i)
    {
      if (m_seconds[i] < fromSeconds)
        continue;
      double const off = Difference(m_degrees[i], angle);
      sum += off * off;
      ++count;
    }
    return std::sqrt(sum / count);
  }

  // Seconds after the start until the trace stays without a value (kNone).
  double TimeToLose(double fromSeconds) const
  {
    for (size_t i = 0; i < m_seconds.size(); ++i)
      if (m_seconds[i] >= fromSeconds && m_degrees[i] == kNone)
        return m_seconds[i] - fromSeconds;
    return 1e9;
  }

  // Seconds after the start until the trace stays within the degrees of the angle.
  double TimeToReach(double angle, double degrees, double fromSeconds) const
  {
    double reached = -1;
    for (size_t i = 0; i < m_seconds.size(); ++i)
    {
      if (m_seconds[i] < fromSeconds)
        continue;
      bool const within = std::abs(Difference(m_degrees[i], angle)) <= degrees;
      if (within && reached < 0)
        reached = m_seconds[i];
      else if (!within)
        reached = -1;
    }
    return reached < 0 ? 1e9 : reached - fromSeconds;
  }
};

// The look of a compass read kCompassRate times a second, through the power plan's filter as on the watches, drawn at
// 60 frames a second.
Trace Look(std::function<double(double)> const & compass, double seconds)
{
  PositionHeading heading;
  heading.SetCompassFilter(kPowerPlanFilter);
  Trace trace;
  double nextReading = 0;
  for (double t = 0; t <= seconds; t += 1.0 / 60)
  {
    if (t >= nextReading)
    {
      heading.OnCompass(std::fmod(compass(nextReading) + 720, 360), nextReading);
      nextReading += 1 / kCompassRate;
    }
    heading.Advance(t);
    trace.m_seconds.push_back(t);
    trace.m_degrees.push_back(*heading.GetLook());
  }
  return trace;
}

// The trusted course of GPS courses at the times, drawn at 60 frames a second.
Trace Course(std::function<std::optional<double>(double)> const & course, double interval, double seconds,
             double speed = 1.4)
{
  PositionHeading heading;
  Trace trace;
  double nextFix = 0;
  for (double t = 0; t <= seconds; t += 1.0 / 60)
  {
    if (t >= nextFix)
    {
      if (auto const degrees = course(nextFix))
        heading.OnFix(46.62, 14.30, 5, std::fmod(*degrees + 720, 360), speed, nextFix);
      nextFix += interval;
    }
    heading.Advance(t);
    if (auto const shown = heading.GetCourse())
    {
      trace.m_seconds.push_back(t);
      trace.m_degrees.push_back(*shown);
    }
  }
  return trace;
}

UNIT_TEST(PositionHeading_CompassNoise)
{
  // Magnetometer noise of 5 degrees around a steady heading.
  Noise noise(5);
  auto const trace = Look([&](double) { return 70 + noise(); }, 60);
  LOG(LINFO, ("Compass noise 5°: spread", trace.Spread(70, 5), "most off", trace.MaxOff(70, 5)));
  TEST_LESS(trace.Spread(70, 5), 1.5, ());
  TEST_LESS(trace.MaxOff(70, 5), 4.0, ());
}

UNIT_TEST(PositionHeading_CourseNoise)
{
  // The GPS course of a walk at 1.4 m/s, 10 degrees of noise, once a second.
  Noise noise(10);
  auto const trace = Course([&](double) { return 200 + noise(); }, 1, 120);
  LOG(LINFO, ("Course noise 10°: spread", trace.Spread(200, 10), "most off", trace.MaxOff(200, 10)));
  TEST_LESS(trace.Spread(200, 10), 5.0, ());
  TEST_LESS(trace.MaxOff(200, 10), 15.0, ());
}

UNIT_TEST(PositionHeading_WrapAtNorth)
{
  HeadingMean mean(HeadingMean::Compass());
  mean.Add(359, 0);
  mean.Add(1, 0.5);
  mean.Advance(10);
  TEST_LESS(std::abs(Difference(*mean.Get(), 0)), 1.0, (*mean.Get()));

  // Noise across north: the mean stays at north, never thrown to the south as an average of numbers would.
  Noise noise(5);
  auto const trace = Look([&](double) { return noise(); }, 60);
  TEST_LESS(trace.MaxOff(0, 5), 4.0, ());
  auto const course = Course([&](double t) { return (static_cast<int>(t) % 2 ? 355.0 : 5.0); }, 1, 30);
  TEST_LESS(course.MaxOff(0, 5), 5.0, ());
}

UNIT_TEST(PositionHeading_WristSwing)
{
  // Walking, the wrist swings ±30° with each pair of steps (0.9 Hz), with 2° of noise: the triangle stays put.
  for (double hz : {0.6, 0.9, 1.1})
  {
    Noise noise(2);
    auto const trace = Look([&](double t) { return 70 + 30 * std::sin(2 * std::numbers::pi * hz * t) + noise(); }, 60);
    LOG(LINFO, ("Wrist swing ±30° at", hz, "Hz: most off", trace.MaxOff(70, 5)));
    TEST_LESS(trace.MaxOff(70, 5), 7.0, (hz));
  }
}

UNIT_TEST(PositionHeading_CompassTurns)
{
  // The user turns a quarter: at once, and in half a second.
  auto const step = Look([](double t) { return t < 10 ? 0.0 : 90.0; }, 20);
  auto const turn = Look([](double t) { return t < 10 ? 0.0 : std::min(t - 10, 0.5) / 0.5 * 90; }, 20);
  LOG(LINFO, ("Compass 90° step: 90 % after", step.TimeToReach(90, 9, 10),
              "s; turned in 0.5 s:", turn.TimeToReach(90, 9, 10), "s"));
  TEST_LESS(step.TimeToReach(90, 9, 10), 0.8, ());
  TEST_LESS(turn.TimeToReach(90, 9, 10), 1.2, ());

  // Turning around in a second, and a half turn at once: it glides, it does not stall.
  auto const around = Look([](double t) { return t < 10 ? 0.0 : std::min(t - 10, 1.0) * 180; }, 20);
  auto const flip = Look([](double t) { return t < 10 ? 10.0 : 190.0; }, 20);
  LOG(LINFO, ("Compass 180° in 1 s: 90 % after", around.TimeToReach(180, 18, 10),
              "s; at once:", flip.TimeToReach(190, 18, 10), "s"));
  TEST_LESS(around.TimeToReach(180, 18, 10), 1.6, ());
  TEST_LESS(flip.TimeToReach(190, 18, 10), 1.0, ());

  // A small turn held: the look follows within some seconds, not the slow mean's.
  auto const small = Look([](double t) { return t < 10 ? 0.0 : 20.0; }, 20);
  LOG(LINFO, ("Compass 20° held: 90 % after", small.TimeToReach(20, 2, 10), "s"));
  TEST_LESS(small.TimeToReach(20, 2, 10), 2.5, ());
}

UNIT_TEST(PositionHeading_CourseTurns)
{
  auto const quarter = Course([](double t) { return t < 30 ? 0.0 : 90.0; }, 1, 60);
  auto const half = Course([](double t) { return t < 30 ? 0.0 : 180.0; }, 1, 60);
  LOG(LINFO,
      ("Course 90°: 90 % after", quarter.TimeToReach(90, 9, 30), "s; 180°:", half.TimeToReach(180, 18, 30), "s"));
  TEST_LESS(quarter.TimeToReach(90, 9, 30), 2.5, ());
  TEST_LESS(half.TimeToReach(180, 18, 30), 2.5, ());

  // A single wild course does not turn the map: two in a row do.
  auto const outlier = Course([](double t) { return t == 30 ? 90.0 : 0.0; }, 1, 60);
  LOG(LINFO, ("Course outlier of 90°: most off", outlier.MaxOff(0, 0)));
  TEST_LESS(outlier.MaxOff(0, 0), 25.0, ());
}

// Two courses the other way, a little to its sides: a turn, though to different sides.
UNIT_TEST(PositionHeading_HalfTurnToEitherSide)
{
  HeadingMean course(HeadingMean::Course());
  for (double t = 0; t < 10; t += 1)
    course.Add(90, t);
  course.Add(275, 10);
  course.Add(265, 11);
  course.Advance(12);
  TEST_LESS(std::abs(Difference(*course.Get(), 270)), 15, (*course.Get()));

  // Wild ones to both sides are none.
  HeadingMean noisy(HeadingMean::Course());
  for (double t = 0; t < 10; t += 1)
    noisy.Add(90, t);
  noisy.Add(150, 10);
  noisy.Add(30, 11);
  noisy.Advance(12);
  TEST_LESS(std::abs(Difference(*noisy.Get(), 90)), 30, (*noisy.Get()));
}

UNIT_TEST(PositionHeading_SparseCourses)
{
  // Saving the power, a position every 20 m: at 1.4 m/s one each 14 s.
  Noise noise(5);
  auto const steady = Course([&](double) { return 0 + noise(); }, 14, 300);
  TEST_LESS(steady.MaxOff(0, 30), 8.0, ());
  // A turn shows from the second position after it.
  auto const turn = Course([](double t) { return t < 140 ? 0.0 : 90.0; }, 14, 300);
  double const reached = turn.TimeToReach(90, 9, 140);
  LOG(LINFO, ("Sparse courses, 90°: 90 % after", reached, "s"));
  TEST_LESS(reached, 14 + 2.0, ());
  // One wild course among them turns the way a little, for a while.
  auto const outlier = Course([](double t) { return t == 140 ? 90.0 : 0.0; }, 14, 300);
  LOG(LINFO, ("Sparse courses, one wild: most off", outlier.MaxOff(0, 0)));
  TEST_LESS(outlier.MaxOff(0, 0), 25.0, ());
  TEST_LESS(outlier.MaxOff(0, 200), 10.0, ());
}

UNIT_TEST(PositionHeading_SpeedHysteresis)
{
  PositionHeading heading;
  double t = 0;
  auto const fix = [&](double course, double speed)
  {
    heading.OnFix(46.62, 14.30, 5, course, speed, t);
    t += 1;
    heading.Advance(t);
  };
  // Slower than 1 m/s from the start: no course to trust.
  fix(10, 0.8);
  TEST(!heading.GetCourse(), ());
  TEST(!heading.IsCourseTrusted(), ());
  // Up to 1.0 m/s: trusted.
  for (int i = 0; i < 5; ++i)
    fix(90, 1.0);
  TEST(heading.IsCourseTrusted(), ());
  TEST_LESS(std::abs(Difference(*heading.GetCourse(), 90)), 5.0, ());
  // Slowing to 0.6 m/s: still trusted, the courses still taken.
  for (int i = 0; i < 10; ++i)
    fix(100, 0.6);
  TEST(heading.IsCourseTrusted(), ());
  TEST_LESS(std::abs(Difference(*heading.GetCourse(), 100)), 2.0, ());
  // Below 0.5 m/s: the last trusted course is held for kHeldCourseSeconds, the standing GPS's courses go nowhere.
  for (int i = 0; i < 5; ++i)
    fix(i * 37, 0.4);
  TEST(!heading.IsCourseTrusted(), ());
  TEST_LESS(std::abs(Difference(*heading.GetCourse(), 100)), 2.0, ());
  // Then it is gone (review 8 P0-1, P1-3).
  for (int i = 0; i < 5; ++i)
    fix(i * 37, 0.4);
  TEST(!heading.GetCourse(), ());
  // Back to 0.8 m/s: not yet, without a session telling the user moves.
  for (int i = 0; i < 5; ++i)
    fix(300, 0.8);
  TEST(!heading.IsCourseTrusted(), ());
  TEST(!heading.GetCourse(), ());
  // From 1.0 m/s again: the new way, as a turn.
  for (int i = 0; i < 5; ++i)
    fix(300, 1.0);
  TEST(heading.IsCourseTrusted(), ());
  TEST_LESS(std::abs(Difference(*heading.GetCourse(), 300)), 9.0, ());
  // An unknown speed keeps the trust as it is.
  fix(300, -1);
  TEST(heading.IsCourseTrusted(), ());
}

// While the session says the user moves, the course is trusted from 0.5 m/s (review 8 P0-1).
struct SessionWalk
{
  PositionHeading m_heading;
  double m_seconds = 0;
  double m_lat = 46.62;
  double m_lon = 14.30;
  Trace m_trace;

  // A second of the walk at the speed and course, its GPS course with it, the session saying moving or not.
  void Second(double course, double speed, bool isMoving = true)
  {
    double const radians = course * std::numbers::pi / 180;
    m_lat += speed * std::cos(radians) / 111'200.0;
    m_lon += speed * std::sin(radians) / 76'480.0;
    m_heading.SetMoving(isMoving, m_seconds);
    m_heading.OnFix(m_lat, m_lon, 5, course, speed, m_seconds);
    for (int frame = 0; frame < 60; ++frame)
    {
      m_seconds += 1.0 / 60;
      m_heading.Advance(m_seconds);
      m_trace.m_seconds.push_back(m_seconds);
      m_trace.m_degrees.push_back(m_heading.GetCourse().value_or(kNone));
    }
  }
};

UNIT_TEST(PositionHeading_SlowSwitchbacks)
{
  // A steep climb at 0.7 m/s in legs of 25 m, each a hairpin back: every leg is followed, not the one before.
  SessionWalk walk;
  for (int leg = 0; leg < 6; ++leg)
  {
    double const course = leg % 2 ? 210 : 30;
    double const start = walk.m_seconds;
    for (int i = 0; i < 36; ++i)
      walk.Second(course, 0.7);
    Trace legTrace;
    for (size_t i = 0; i < walk.m_trace.m_seconds.size(); ++i)
    {
      if (walk.m_trace.m_seconds[i] > start)
      {
        legTrace.m_seconds.push_back(walk.m_trace.m_seconds[i]);
        legTrace.m_degrees.push_back(walk.m_trace.m_degrees[i]);
      }
    }
    double const reached = legTrace.TimeToReach(course, 9, start);
    LOG(LINFO, ("Switchback leg", leg, "at 0.7 m/s: 90 % after", reached, "s"));
    TEST_LESS(reached, 3.0, (leg));
  }
}

UNIT_TEST(PositionHeading_MapTurnedOnceADirectionIsKnown)
{
  for (auto const turn : {MapTurn::AlongWay, MapTurn::AlongCompass})
  {
    TEST(!IsMapTurned(turn, false, -1, -1), ("Still north up"));
    TEST(IsMapTurned(turn, false, 90, -1) && IsMapTurned(turn, false, -1, 0), ());
    TEST(IsMapTurned(turn, true, -1, -1), ("The direction is lost, the map stays as it is"));
  }
  TEST(!IsMapTurned(MapTurn::NorthUp, true, 90, 90), ());
}

// The Compass setting off: the button turns the map on an outing alone, along the way; before the first direction it
// stays north up, the position in the middle, and standing it stays as it is.
UNIT_TEST(PositionHeading_MapTurnsWithTheCompassOff)
{
  TEST(MayTurnMap(true /* isOuting */, false /* usesCompass */), ());
  TEST(!MayTurnMap(false, false), ());
  TEST(MayTurnMap(true, true) && MayTurnMap(false, true), ());

  SessionWalk walk;
  walk.m_heading.SetOuting(true);
  auto const turn = GetMapTurn(true /* isOuting */, true /* isHeadingUp */);
  double map = 0;
  bool isTurned = false;
  auto const second = [&](double course, double speed, bool isMoving)
  {
    walk.Second(course, speed, isMoving);
    TEST(!walk.m_heading.GetLook(), ());
    double const way = walk.m_heading.GetWayCourse(-1);
    map = TurnMap(turn, map, way, -1 /* look */, false /* force */);
    isTurned = IsMapTurned(turn, isTurned, way, -1 /* look */);
  };
  for (int i = 0; i < 10; ++i)
  {
    second(-1, 0, false);
    TEST(!isTurned && map == 0, (i, map));
  }
  for (int i = 0; i < 20; ++i)
    second(120, 1.4, true);
  TEST(isTurned, ());
  TEST_ALMOST_EQUAL_ABS(map, 120.0, kMapTurnDegrees, ());
  double const walked = map;
  for (int i = 0; i < 120; ++i)
  {
    second(-1, 0, false);
    TEST(isTurned && std::abs(Difference(map, walked)) < kMapTurnDegrees, (i, map));
  }
  // Asked back, north up.
  TEST_EQUAL(TurnMap(GetMapTurn(true, false), map, -1, -1, true), 0, ());
  TEST(!IsMapTurned(GetMapTurn(true, false), isTurned, -1, -1), ());
}

// A recording with the map turned with the user, the watch looking across the way: along the way, by the compass before
// the first course and standing; without an outing by the compass (the owner's rule, 2026-12-24).
UNIT_TEST(PositionHeading_RecordingTurnsTheMapAlongTheWay)
{
  TEST(GetMapTurn(true /* isOuting */, true /* isHeadingUp */) == MapTurn::AlongWay, ());
  TEST(GetMapTurn(false, true) == MapTurn::AlongCompass, ());
  TEST(GetMapTurn(true, false) == MapTurn::NorthUp && GetMapTurn(false, false) == MapTurn::NorthUp, ());

  double constexpr kLook = 200;
  double constexpr kWay = 90;
  for (bool const isOuting : {true, false})
  {
    for (bool const hasCompass : {true, false})
    {
      SessionWalk walk;
      walk.m_heading.SetOuting(isOuting);
      double map = 0;
      bool isTurned = false;
      // The map after a second of it; the compass told each time.
      auto const second = [&](double speed, bool isMoving)
      {
        if (hasCompass)
          walk.m_heading.OnCompass(kLook, walk.m_seconds);
        walk.Second(speed > 0 ? kWay : -1, speed, isMoving);
        auto const turn = GetMapTurn(isOuting, true /* isHeadingUp */);
        double const course = walk.m_heading.GetCourse().value_or(-1);
        double const look = walk.m_heading.GetLook().value_or(-1);
        map = TurnMap(turn, map, course, look, false /* force */);
        isTurned = IsMapTurned(turn, isTurned, course, look);
      };
      for (int i = 0; i < 5; ++i)
        second(0, false);
      // Nothing known: north up, the position in the middle.
      TEST_EQUAL(isTurned, hasCompass, (isOuting));
      TEST_ALMOST_EQUAL_ABS(map, hasCompass ? kLook : 0.0, 1e-6, (isOuting));
      for (int i = 0; i < 20; ++i)
        second(1.4, true);
      TEST(isTurned, ());
      TEST_ALMOST_EQUAL_ABS(map, isOuting || !hasCompass ? kWay : kLook, 1.0, (isOuting, hasCompass));
      // At a short stop the map stays, then the compass; without one it stays as it was.
      for (int i = 0; i < 5; ++i)
        second(0, false);
      TEST_ALMOST_EQUAL_ABS(map, isOuting || !hasCompass ? kWay : kLook, 1.0, (isOuting, hasCompass));
      for (int i = 0; i < 10; ++i)
        second(0, false);
      TEST_ALMOST_EQUAL_ABS(map, hasCompass ? kLook : kWay, 1.0, (isOuting, hasCompass));
    }
  }
}

UNIT_TEST(PositionHeading_SlowTurnBack)
{
  // Back after a missed turn at 0.8 m/s: the arrow turns round with the user.
  SessionWalk walk;
  for (int i = 0; i < 30; ++i)
    walk.Second(0, 0.8);
  double const back = walk.m_seconds;
  for (int i = 0; i < 20; ++i)
    walk.Second(180, 0.8);
  double const reached = walk.m_trace.TimeToReach(180, 18, back);
  LOG(LINFO, ("Turn back at 0.8 m/s: 90 % after", reached, "s"));
  TEST_LESS(reached, 3.0, ());
}

UNIT_TEST(PositionHeading_SlowFixesAndStops)
{
  // A slow stretch below 0.5 m/s holds the course for kHeldCourseSeconds, then it is gone.
  SessionWalk slow;
  for (int i = 0; i < 20; ++i)
    slow.Second(90, 0.7);
  double const slowing = slow.m_seconds;
  for (int i = 0; i < 12; ++i)
    slow.Second(i * 47, 0.3);
  TEST_LESS(slow.m_trace.TimeToLose(slowing), kHeldCourseSeconds + 1.0, ());
  TEST_GREATER(slow.m_trace.TimeToLose(slowing), kHeldCourseSeconds - 1.0, ());

  // A real stop: the session ends moving (the arrow keeps its last direction, PositionMarker), and the course after the
  // hold.
  SessionWalk stop;
  for (int i = 0; i < 20; ++i)
    stop.Second(90, 1.4);
  double const stopped = stop.m_seconds;
  for (int i = 0; i < 12; ++i)
    stop.Second(i * 47, 0.6, false /* isMoving */);
  TEST_LESS(stop.m_trace.TimeToLose(stopped), kHeldCourseSeconds + 1.0, ());

  // Going again in a new direction at 0.6 m/s: taken as it is, with nothing of the old course to turn from.
  double const again = stop.m_seconds;
  for (int i = 0; i < 5; ++i)
    stop.Second(300, 0.6);
  TEST_LESS(stop.m_trace.TimeToReach(300, 1, again), 1.1, ());
}

UNIT_TEST(PositionHeading_HeldCourseAges)
{
  // No position for longer than the GPS's rarest ones take (20 m at 0.5 m/s): the course is gone (review 8 P1-3).
  SessionWalk silent;
  for (int i = 0; i < 20; ++i)
    silent.Second(90, 1.4);
  double const last = silent.m_seconds - 1;
  silent.m_heading.Advance(last + kCourseLifetimeSeconds - 1);
  TEST(silent.m_heading.GetCourse(), ());
  silent.m_heading.Advance(last + kCourseLifetimeSeconds + 1);
  TEST(!silent.m_heading.GetCourse(), ());

  // A route started after ten minutes standing turns the map along the compass, not along the old way; then the new
  // way is taken as it is.
  SessionWalk start;
  start.m_heading.OnCompass(250, 0);
  for (int i = 0; i < 20; ++i)
    start.Second(90, 1.4);
  for (int i = 0; i < 600; ++i)
    start.Second(-1, 0, false /* isMoving */);
  TEST(!start.m_heading.GetCourse(), ());
  TEST_ALMOST_EQUAL_ABS(TurnMap(MapTurn::AlongWay, 90, start.m_heading.GetCourse().value_or(-1),
                                start.m_heading.GetLook().value_or(-1), true /* force */),
                        250.0, 1e-6, ());
  double const off = start.m_seconds;
  for (int i = 0; i < 3; ++i)
    start.Second(0, 1.4);
  TEST_LESS(start.m_trace.TimeToReach(0, 1, off), 1.1, ());
}

UNIT_TEST(PositionHeading_StandingWithTheWristTurning)
{
  PositionHeading heading;
  heading.SetCompassFilter(kPowerPlanFilter);
  double map = 0;
  double t = 0;
  // Walking east, navigating: the map along the way.
  for (; t < 30; t += 1)
  {
    heading.OnFix(46.62, 14.30 + t * 1.4 / 76'480.0, 5, 90, 1.4, t);
    heading.OnCompass(80, t);
    heading.Advance(t);
    map = TurnMap(MapTurn::AlongWay, map, *heading.GetCourse(), *heading.GetLook(), false);
  }
  TEST_LESS(std::abs(Difference(map, 90)), 1.0, ());
  // Standing, looking around with the wrist, the standing GPS's course wandering: the map stays for the course's hold,
  // the triangle turns; then the map follows the compass, as before a course (review 8 P1-3).
  for (; t < 60; t += 1.0 / kCompassRate)
  {
    if (std::floor(t) == t)
      heading.OnFix(46.62, 14.30, 5, std::fmod(t * 47, 360), 0.2, t);
    double const look = std::fmod(80 + (t - 30) * 12, 360);
    heading.OnCompass(look, t);
    heading.Advance(t);
    map = TurnMap(MapTurn::AlongWay, map, heading.GetCourse().value_or(-1), *heading.GetLook(), false);
    if (t < 30 + kHeldCourseSeconds)
      TEST_LESS(std::abs(Difference(map, 90)), 1.0, (t));
  }
  TEST(!heading.GetCourse(), ());
  TEST_LESS(std::abs(Difference(map, *heading.GetLook())), kMapTurnDegrees, ());
  TEST_LESS(std::abs(Difference(*heading.GetLook(), 80 + 30 * 12)), 15.0, ());

  // Before the first course, the compass: which way to go from the start.
  PositionHeading start;
  start.OnCompass(250, 0);
  start.Advance(1);
  TEST(!start.GetCourse(), ());
  TEST_ALMOST_EQUAL_ABS(TurnMap(MapTurn::AlongWay, 0, -1, *start.GetLook(), false), 250.0, 1e-9, ());
}

UNIT_TEST(PositionHeading_NoCompass)
{
  // The setting off or no sensor (the simulators): no look, the map north up or along the way as before.
  PositionHeading heading;
  for (double t = 0; t < 10; t += 1)
  {
    heading.OnFix(46.62, 14.30, 5, 45, 1.4, t);
    heading.Advance(t);
  }
  TEST(!heading.GetLook(), ());
  TEST_EQUAL(TurnMap(MapTurn::NorthUp, 30, 45, -1, false), 0, ());
  TEST_EQUAL(TurnMap(MapTurn::AlongWay, 0, *heading.GetCourse(), -1, false), *heading.GetCourse(), ());
  TEST_EQUAL(TurnMap(MapTurn::AlongCompass, 0, 45, -1, false), 45, ());
  // Nothing known: the map stays as it is.
  TEST_EQUAL(TurnMap(MapTurn::AlongWay, 30, -1, -1, false), 30, ());

  // The compass stopped: its old look goes.
  PositionHeading stopped;
  stopped.OnCompass(10, 0);
  stopped.StopCompass();
  TEST(!stopped.GetLook(), ());
}

UNIT_TEST(PositionHeading_MapTurnsBySteps)
{
  TEST_EQUAL(TurnMap(MapTurn::AlongWay, 90, 93, -1, false), 90, ());
  TEST_EQUAL(TurnMap(MapTurn::AlongWay, 90, 95, -1, false), 95, ());
  TEST_EQUAL(TurnMap(MapTurn::AlongWay, 358, 2, -1, false), 358, ());
  TEST_EQUAL(TurnMap(MapTurn::AlongWay, 90, 93, -1, true), 93, ());
  TEST_EQUAL(TurnMap(MapTurn::AlongCompass, 90, 200, 120, false), 120, ());
}

UNIT_TEST(PositionHeading_CompassSides)
{
  compass_cases::Test("the core", &GetCompassSide, &GetCompassTurn);
  // The watch looks east: the north is on the left.
  TEST_EQUAL(GetCompassSide(-90, -1), 2, ());
  for (int side = 0; side < kCompassSides; ++side)
  {
    int const next = (side + 1) % kCompassSides;
    double const middle = side * 45;
    // The same whichever way the north is counted.
    for (double const turn : {0.0, 360.0, -360.0, 720.0})
      for (double const off : {-22.0, 0.0, 22.0})
        TEST_EQUAL(GetCompassSide(turn - middle - off, -1), side, (turn, off));
    // The edge with the next one, 5° beyond it both ways.
    TEST_EQUAL(GetCompassSide(-(middle + 27), side), side, ());
    TEST_EQUAL(GetCompassSide(-(middle + 28), side), next, ());
    TEST_EQUAL(GetCompassSide(-(middle + 18), next), next, ());
    TEST_EQUAL(GetCompassSide(-(middle + 17), next), side, ());
    // A jump to the other side at once.
    TEST_EQUAL(GetCompassSide(-(middle + 180), side), (side + 4) % kCompassSides, ());
  }
}

UNIT_TEST(PositionHeading_CompassEndsTurnBySteps)
{
  TEST_EQUAL(GetCompassTurn(-90, -1), 270, ());
  TEST_EQUAL(GetCompassTurn(12, -1), 10, ());
  TEST_EQUAL(GetCompassTurn(13, -1), 15, ());
  TEST_EQUAL(GetCompassTurn(359, -1), 0, ());
  TEST_EQUAL(GetCompassTurn(-179, -1), 180, ());
  // Kept until a whole step off, across the north too.
  TEST_EQUAL(GetCompassTurn(14.9, 10), 10, ());
  TEST_EQUAL(GetCompassTurn(15, 10), 15, ());
  TEST_EQUAL(GetCompassTurn(355.1, 0), 0, ());
  TEST_EQUAL(GetCompassTurn(-5, 0), 355, ());
  TEST_EQUAL(GetCompassTurn(1, 355), 0, ());
  TEST_EQUAL(GetCompassTurn(200, 10), 200, ());

  // Round and back: the red end is never more than 30° from the middle of the letter's side. The letters' sizes on the
  // watches are measured by it.
  int side = -1, turn = -1;
  for (int step = 0; step <= 2 * 3700; ++step)
  {
    double const north = (step <= 3700 ? step : 2 * 3700 - step) / 10.0;
    side = GetCompassSide(north, side);
    turn = GetCompassTurn(north, turn);
    TEST_EQUAL(turn % kCompassStepDegrees, 0, ());
    TEST_LESS(std::abs(Difference(turn, north)), kCompassStepDegrees, (north));
    TEST_LESS_OR_EQUAL(std::abs(Difference(-turn, side * 45)), 30, (north));
  }
}

// Standing with the watch in front of the eyes, a wrist never quite still: how often the button is drawn anew.
UNIT_TEST(PositionHeading_CompassOfATremblingWrist)
{
  double constexpr kSeconds = 60;
  // In the middle of a side and on the edge of two.
  for (double const look : {90.0, 112.5})
  {
    Noise noise(2);
    auto const trace = Look([&](double t) {
      return look + 4 * std::sin(2 * std::numbers::pi * t / 3) + 2 * std::sin(2 * std::numbers::pi * t / 0.8) + noise();
    }, kSeconds);
    int needle = 0, face = 0, letters = 0;
    double north = -trace.m_degrees.front();
    int side = GetCompassSide(north, -1), turn = GetCompassTurn(north, -1);
    for (double const degrees : trace.m_degrees)
    {
      // The needle was drawn at each degree.
      if (std::abs(Difference(-degrees, north)) >= 1)
      {
        north = -degrees;
        ++needle;
      }
      int const newSide = GetCompassSide(-degrees, side);
      int const newTurn = GetCompassTurn(-degrees, turn);
      face += newSide != side || newTurn != turn;
      letters += newSide != side;
      side = newSide;
      turn = newTurn;
    }
    LOG(LINFO, ("Looking at", look, "for a minute: the needle drawn", needle, "times, the letter and the ends", face));
    TEST_EQUAL(letters, 0, (look));
    TEST_LESS(face, 5, (look));
    TEST_GREATER(needle, 10 * face, (look));
  }
}

UNIT_TEST(PositionHeading_CompassFilter)
{
  // The power plan's filter: the compass's changes under 5° are not taken, as watchOS's headingFilter.
  PositionHeading heading;
  heading.SetCompassFilter(kPowerPlanFilter);
  heading.OnCompass(100, 0);
  heading.OnCompass(103, 0.1);
  heading.Advance(30);
  TEST_LESS(std::abs(Difference(*heading.GetLook(), 100)), 0.1, ());
  heading.OnCompass(106, 30);
  heading.Advance(60);
  TEST_LESS(std::abs(Difference(*heading.GetLook(), 106)), 0.1, ());
}

UNIT_TEST(PositionHeading_CompassTaken)
{
  // Whether a reading is taken: the watches draw nothing for the others.
  PositionHeading heading;
  heading.SetCompassFilter(kPowerPlanFilter);
  TEST(heading.OnCompass(358, 0), ("The first at once"));
  TEST(!heading.OnCompass(358, 0.1), ());
  TEST(!heading.OnCompass(2, 0.2), ("Over the north, 4°"));
  TEST(!heading.OnCompass(354, 0.3), ());
  TEST(!heading.OnCompass(std::numeric_limits<double>::quiet_NaN(), 0.4), ());
  TEST(heading.OnCompass(4, 0.5), ("6° from the last one taken"));
  // The turn begun glides to its end without other readings.
  TEST(!heading.OnCompass(4, 0.6), ());
  heading.Advance(0.7);
  TEST(!heading.IsSettled(), ());
  heading.Advance(30);
  TEST(heading.IsSettled(), ());
  TEST_LESS(std::abs(Difference(*heading.GetLook(), 4)), 0.1, ());
  // The compass began anew: its first reading is taken, however near the last one.
  heading.StopCompass();
  TEST(heading.OnCompass(4, 31), ());
  // Without a filter each is.
  heading.SetCompassFilter(0);
  TEST(heading.OnCompass(4.1, 32), ());
}

UNIT_TEST(PositionHeading_DerivedCourse)
{
  // No GPS course (positions from the phone): the course and the speed of the last positions, ten meters apart.
  PositionHeading heading;
  double t = 0;
  for (; t <= 20; t += 1)
  {
    heading.OnFix(46.62, 14.30 + t * 1.4 / 76'480.0, 5, -1, -1, t);
    heading.Advance(t);
  }
  TEST(heading.IsCourseTrusted(), ());
  TEST_LESS(std::abs(Difference(*heading.GetCourse(), 90)), 2.0, (*heading.GetCourse()));
  TEST_LESS(std::abs(heading.GetSpeed() - 1.4), 0.1, ());
  // Standing for longer than the course is fresh: no speed.
  for (; t <= 50; t += 1)
    heading.OnFix(46.62, 14.30 + 20 * 1.4 / 76'480.0, 5, -1, -1, t);
  TEST_LESS(heading.GetSpeed(), 0, ());
  // The GPS's own speed when it has one.
  heading.OnFix(46.62, 14.30, 5, -1, 0.3, t);
  TEST_EQUAL(heading.GetSpeed(), 0.3, ());
}

UNIT_TEST(PositionHeading_DriftIsNoCourse)
{
  // Standing, a fix jumps 12 m in 3 s and back (review 8 P1-4: read as 4 m/s, it turned the map 25-30°).
  double constexpr kJump = 12 / 76'480.0;
  auto const stand = [&](double speed, double accuracy)
  {
    PositionHeading heading;
    for (double t = 0; t <= 30; t += 1)
    {
      double const east = (t >= 10 && t < 13) ? kJump : 0;
      heading.OnFix(46.62, 14.30 + east, accuracy, -1, speed, t);
      heading.Advance(t);
      TEST(!heading.GetCourse(), (t, speed, accuracy));
    }
    return heading;
  };
  // watchOS: no course with the GPS's speed 0; the jump's own speed does not count.
  stand(0, 5);
  // Wear OS: neither a bearing nor a speed; a single jump is no course.
  stand(-1, 8);
  // A jump within the fixes' accuracy is none either, also with a speed.
  stand(-1, 15);

  // The jump while the session says moving does not turn a walk's course either.
  PositionHeading walk;
  walk.SetMoving(true, 0);
  for (double t = 0; t <= 20; t += 1)
  {
    walk.OnFix(46.62 + t * 1.4 / 111'200.0, 14.30, 5, 0, 1.4, t);
    walk.Advance(t);
  }
  walk.OnFix(46.62 + 21 * 1.4 / 111'200.0, 14.30 + kJump, 5, -1, 1.4, 21);
  walk.Advance(21.5);
  TEST_LESS(std::abs(Difference(*walk.GetCourse(), 0)), 2.0, ());
}

UNIT_TEST(PositionHeading_NotANumber)
{
  // A reading or a fix with NaN in it (review 8): ignored, or the part read as not known; nothing turns to NaN.
  double const nan = std::numeric_limits<double>::quiet_NaN();
  PositionHeading heading;
  heading.SetMoving(true, 0);
  heading.OnCompass(100, 0);
  heading.OnCompass(nan, 0.5);
  heading.OnFix(46.62, 14.30, 5, 90, 1.4, 1);
  heading.OnFix(46.62 + 1.4 / 111'200.0, 14.30, nan, nan, 1.4, 2);
  heading.OnFix(nan, 14.30, 5, 0, 1.4, 3);
  heading.OnFix(46.62, nan, 5, 0, nan, 4);
  heading.Advance(5);
  TEST_LESS(std::abs(Difference(*heading.GetLook(), 100)), 0.1, ());
  TEST_LESS(std::abs(Difference(*heading.GetCourse(), 90)), 0.1, ());
  TEST_GREATER_OR_EQUAL(heading.GetSpeed(), 0, ());
}

UNIT_TEST(PositionHeading_Settles)
{
  HeadingMean look(HeadingMean::Compass());
  look.Add(0, 0);
  TEST(look.IsSettled(), ());
  look.Add(90, 1);
  look.Advance(1.1);
  TEST(!look.IsSettled(), ());
  look.Advance(10);
  TEST(look.IsSettled(), ());

  // A course counts for a second: then nothing moves until the next one.
  HeadingMean course(HeadingMean::Course());
  course.Add(0, 0);
  course.Add(20, 10);
  course.Advance(10.5);
  TEST(!course.IsSettled(), ());
  course.Advance(11.5);
  TEST(course.IsSettled(), ());
  double const held = *course.Get();
  course.Advance(100);
  TEST_EQUAL(*course.Get(), held, ());
}
double constexpr kLat = 46.62;
double constexpr kLon = 14.30;

UNIT_TEST(PositionHeading_WayCourse)
{
  auto const get = [](double course, double routeCourse)
  {
    PositionHeading heading;
    if (course >= 0)
      heading.OnFix(kLat, kLon, 5, course, 1.4, 0);
    return heading.GetWayCourse(routeCourse);
  };
  // Off the route, or without a course.
  TEST_ALMOST_EQUAL_ABS(get(45, -1), 45.0, 1e-9, ());
  TEST_LESS(get(-1, 90), 0, ());
  TEST_LESS(get(-1, -1), 0, ());

  // On the route the course's noise does not turn the arrow, across north too.
  TEST_EQUAL(get(80, 90), 90, ());
  TEST_EQUAL(get(350, 10), 10, ());
  TEST_EQUAL(get(20, 340), 340, ());

  // Across or against the route: the course.
  TEST_ALMOST_EQUAL_ABS(get(181, 90), 181.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(get(270, 90), 270.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(get(185, 5), 185.0, 1e-9, ());
}

// Another route is built for some seconds, the guidance waits with the way the route went before its turn: the map and
// the arrow turn with the user, and the correction onto the line before the turn is dropped.
UNIT_TEST(PositionHeading_TurnedWhileTheGuidanceWaits)
{
  double constexpr kBefore = 67;
  double constexpr kAfter = 350;
  double const metersPerDegree = ms::kEarthRadiusMeters * std::numbers::pi / 180;
  for (bool const hasCourse : {true, false})
  {
    PositionHeading heading;
    heading.SetOuting(true);
    double lat = kLat;
    double lon = kLon;
    double seconds = 0;
    auto const walk = [&](double course, double speed)
    {
      double const radians = course * std::numbers::pi / 180;
      lat += speed * std::cos(radians) / metersPerDegree;
      lon += speed * std::sin(radians) / (metersPerDegree * std::cos(kLat * std::numbers::pi / 180));
      heading.SetMoving(true, ++seconds);
      heading.OnFix(lat, lon, 5, hasCourse ? course : -1, speed, seconds);
      heading.Advance(seconds + 0.9);
    };
    // Nothing known to leave: the correction stays; without the route's way there is nothing to keep it by.
    TEST(heading.IsStillAlong(kBefore), ());
    TEST(!heading.IsStillAlong(-1), ());
    for (int i = 0; i < 40; ++i)
    {
      walk(kBefore, 2);
      heading.GetWayCourse(kBefore);
    }
    // The guidance waits, the way goes on: as before.
    for (int i = 0; i < 3; ++i)
    {
      walk(kBefore, 2);
      TEST(heading.IsStillAlong(kBefore), (hasCourse));
      TEST_ALMOST_EQUAL_ABS(heading.GetWayCourse(-1), kBefore, 1.0, (hasCourse));
    }
    // The turn, by the positions alone two steps of ten meters later.
    int turned = 0;
    int dropped = 0;
    for (int i = 1; i <= 20; ++i)
    {
      walk(kAfter, 2);
      if (turned == 0 && std::abs(Difference(heading.GetWayCourse(-1), kAfter)) < 10)
        turned = i;
      if (dropped == 0 && !heading.IsStillAlong(kBefore))
        dropped = i;
    }
    TEST_GREATER(dropped, 0, (hasCourse));
    TEST_LESS_OR_EQUAL(dropped, turned, (hasCourse));
    TEST_LESS_OR_EQUAL(turned, hasCourse ? 4 : 13, (hasCourse));
    // Within a quarter turn, the way before the turn would hold them.
    TEST_ALMOST_EQUAL_ABS(heading.GetWayCourse(kBefore), kBefore, 1e-9, (hasCourse));
    // Standing, the correction stays.
    TEST(heading.IsStillAlong(kAfter), ());
    for (int i = 0; i < 40; ++i)
      walk(kAfter, 0);
    TEST(!heading.GetCourse() && heading.IsStillAlong(kBefore), (hasCourse));
  }
}

// The recheck's P3-1 on Wear OS: two turns of a route 8 m apart, 270, 192, then 159 degrees. The arrow and the map
// turn once at each, not back to the west while the course lags, with the GPS's course and with the positions' one.
UNIT_TEST(PositionHeading_WayCourseAtTurnsCloseBy)
{
  for (bool const hasGpsCourse : {false, true})
  {
    PositionHeading heading;
    double lat = kLat, lon = kLon, t = 0;
    // Goes `meters` by `course` where the route's direction is `routeCourse`.
    auto const walk = [&](double course, double routeCourse, double meters, auto const & check)
    {
      for (double gone = 0; gone < meters; gone += 1.4)
      {
        t += 1;
        lat += 1.4 * std::cos(course * M_PI / 180) / 111'320.0;
        lon += 1.4 * std::sin(course * M_PI / 180) / (111'320.0 * std::cos(kLat * M_PI / 180));
        heading.OnFix(lat, lon, 5, hasGpsCourse ? course : -1, hasGpsCourse ? 1.4 : -1, t);
        check(heading.GetWayCourse(routeCourse), gone);
      }
    };
    auto const isRoute = [&](double expected)
    { return [&, expected](double way, double gone) { TEST_EQUAL(way, expected, (hasGpsCourse, gone)); }; };
    auto const any = [](double, double) {};
    walk(270, 270, 60, any);
    walk(270, 270, 20, isRoute(270));
    walk(192, 192, 8, isRoute(192));
    walk(159, 159, 60, isRoute(159));

    // Turned back later on, the arrow turns with the user, and goes back along the turns without the route's direction.
    double turnedAfter = -1;
    walk(339, 159, 55, [&](double way, double gone)
    {
      if (turnedAfter < 0 && std::abs(std::remainder(way - 339, 360.0)) < 10)
        turnedAfter = gone;
      if (turnedAfter >= 0)
        TEST_NOT_EQUAL(way, 159, (hasGpsCourse, gone));
    });
    TEST(turnedAfter >= 0 && turnedAfter < 50, (hasGpsCourse, turnedAfter));
    walk(12, 192, 8, [&](double way, double gone) { TEST_NOT_EQUAL(way, 192, (hasGpsCourse, gone)); });
  }
}

// Positions alone, a second apart, with noise: white (each fix on its own) or wandering as the GPS's (10 s).
struct PositionWalk
{
  PositionWalk(double sigma, bool isWandering, int seed) : m_noise(sigma), m_isWandering(isWandering)
  {
    for (int i = 0; i < 1000 * seed; ++i)
      m_noise();
    m_east = m_noise();
    m_north = m_noise();
  }

  void Second(double course, double speed, std::optional<bool> isMoving)
  {
    m_x += speed * std::sin(course * std::numbers::pi / 180);
    m_y += speed * std::cos(course * std::numbers::pi / 180);
    double const keep = m_isWandering ? std::exp(-0.1) : 0;
    m_east = keep * m_east + std::sqrt(1 - keep * keep) * m_noise();
    m_north = keep * m_north + std::sqrt(1 - keep * keep) * m_noise();
    m_seconds += 1;
    m_heading.SetMoving(isMoving, m_seconds);
    m_heading.OnFix(kLat + (m_y + m_north) / 111'200.0, kLon + (m_x + m_east) / 76'480.0, m_accuracy, -1, -1,
                    m_seconds);
    m_heading.Advance(m_seconds + 0.9);
  }

  PositionHeading m_heading;
  double m_seconds = 0;
  double m_accuracy = 5;

private:
  Noise m_noise;
  bool m_isWandering;
  double m_x = 0, m_y = 0, m_east = 0, m_north = 0;
};

// The seconds from turning back until the course is within 30 degrees of the way back.
int TurnBack(PositionWalk & walk, double course, double speed)
{
  int turned = -1;
  for (int i = 1; i <= 60; ++i)
  {
    walk.Second(course, speed, true);
    auto const shown = walk.m_heading.GetCourse();
    TEST(shown, (course, speed, i));
    bool const isBack = std::abs(Difference(*shown, course)) < 30;
    if (turned < 0 && isBack)
      turned = i;
    // Once, not there and back again.
    if (turned >= 0)
      TEST(isBack, (course, speed, i, *shown));
  }
  return turned;
}

// The last recheck's P2-1 on Wear OS: without the GPS's course a turn back took 28-38 s, as its steps of 10 m began
// before the turn. Now some 10 m from the turn itself, wherever in a step it is, there and back.
UNIT_TEST(PositionHeading_TurnBackByPositions)
{
  struct Case
  {
    double m_speed;
    double m_noise;
    int m_maxSeconds;
  };
  for (auto const & c : {Case{0.8, 0, 14}, {1.4, 0, 9}, {1.4, 1, 11}, {5, 0, 5}, {5, 1, 5}})
  {
    for (int phase = 0; phase < 12; ++phase)
    {
      PositionWalk walk(c.m_noise, true /* isWandering */, phase);
      for (int i = 0; i < 40 + phase; ++i)
        walk.Second(0, c.m_speed, true);
      for (double const course : {180, 0, 180})
      {
        int const turned = TurnBack(walk, course, c.m_speed);
        TEST(turned > 0 && turned <= c.m_maxSeconds, (c.m_speed, c.m_noise, phase, course, turned));
      }
    }
  }
}

// The positions' noise is no turn back: standing after a walk and walking slowly.
UNIT_TEST(PositionHeading_TurnBackNoise)
{
  int constexpr kWalks = 30;
  for (bool const isWandering : {false, true})
  {
    for (double const noise : {3, 6})
    {
      int turns = 0;
      for (int seed = 0; seed < kWalks; ++seed)
      {
        PositionWalk walk(noise, isWandering, seed);
        walk.m_accuracy = std::max(5.0, 1.5 * noise);
        for (int i = 0; i < 60; ++i)
        {
          walk.Second(0, 0.8, true);
          auto const course = walk.m_heading.GetCourse();
          if (noise < 6)
            TEST(!course || std::abs(Difference(*course, 0)) < 90, (isWandering, seed, i, *course));
        }
        double last = walk.m_heading.GetCourse().value_or(0);
        // The session tells the stop some seconds later.
        for (int i = 0; i < 120; ++i)
        {
          walk.Second(0, 0, i < 10);
          auto const course = walk.m_heading.GetCourse();
          if (!course || std::abs(Difference(*course, last)) < 60)
            continue;
          ++turns;
          last = *course;
        }
      }
      LOG(LINFO, ("Noise", noise, isWandering ? "wandering" : "white", "turns in", kWalks, "stops:", turns));
      // At 6 m two steps of 10 m may still go the same way, as before the rule for the turn back: as often as then.
      TEST_LESS_OR_EQUAL(turns, noise < 6 ? 0 : 2, (isWandering, noise));
    }
  }

  // A jump of 12 m back and there again while walking: no turn.
  PositionWalk walk(0, false, 0);
  for (int i = 0; i < 40; ++i)
    walk.Second(0, 1.4, true);
  for (double const speed : {-12.0, 1.4, 1.4, 1.4, 12.0, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4})
  {
    walk.Second(0, speed, true);
    TEST_LESS(std::abs(Difference(*walk.m_heading.GetCourse(), 0)), 45, (speed));
  }
}

// As on the watches, without the GPS's course unless given: a position each so many meters, moving told by the
// tracker's own stop, the noise wandering in some 8 s as in the watchOS recheck 6 of 2026-12-24.
struct WatchWalk
{
  WatchWalk(bool isBicycle, double filterMeters, double sigma, int seed)
    : m_tracker(isBicycle)
    , m_filterMeters(filterMeters)
    , m_noise(sigma)
  {
    for (int i = 0; i < 1000 * seed; ++i)
      m_noise();
    m_tracker.SetPlan(filterMeters, false /* isResting */, 0);
    m_heading.SetDistanceFilter(filterMeters);
    m_heading.SetOuting(true);
  }

  void Fix(double east, double north)
  {
    double const lat = kLat + north / 111'200.0;
    double const lon = kLon + east / 76'480.0;
    m_tracker.OnFix(lat, lon, m_seconds, 5, {}, {});
    m_heading.SetMoving(m_tracker.IsMoving(m_seconds), m_seconds);
    m_heading.OnFix(lat, lon, 5, m_gpsCourse, m_gpsSpeed, m_seconds);
  }

  void AdvanceTo(double seconds)
  {
    m_seconds = seconds;
    m_tracker.Tick(m_seconds);
    m_heading.SetMoving(m_tracker.IsMoving(m_seconds), m_seconds);
    m_heading.Advance(m_seconds);
  }

  // A second of the way; returns the course shown, negative for none.
  double Second(double course, double speed)
  {
    AdvanceTo(m_seconds + 1);
    m_x += speed * std::sin(course * std::numbers::pi / 180);
    m_y += speed * std::cos(course * std::numbers::pi / 180);
    double const keep = std::exp(-1 / 8.0);
    m_east = keep * m_east + std::sqrt(1 - keep * keep) * m_noise();
    m_north = keep * m_north + std::sqrt(1 - keep * keep) * m_noise();
    return Seen(m_x + m_east, m_y + m_north);
  }

  // The GPS sees the user there now, a position when beyond the filter; returns the course shown, negative for none.
  double Seen(double east, double north)
  {
    if (!m_hasFix || std::hypot(east - m_fixEast, north - m_fixNorth) >= m_filterMeters)
    {
      m_hasFix = true;
      m_fixEast = east;
      m_fixNorth = north;
      Fix(east, north);
    }
    m_heading.Advance(m_seconds + 0.9);
    return m_heading.GetCourse().value_or(-1);
  }

  PositionHeading m_heading;
  PositionTracker m_tracker;
  double m_seconds = 0;
  // The GPS's own, which the tracker does not take without the speed's accuracy.
  double m_gpsCourse = -1, m_gpsSpeed = -1;

private:
  double m_filterMeters;
  Noise m_noise;
  bool m_hasFix = false;
  double m_x = 0, m_y = 0, m_east = 0, m_north = 0, m_fixEast = 0, m_fixNorth = 0;
};

// The recheck's stop on the SE at 17:12:57, 3 m of noise: 24 s after it the arrow and the map turned back.
UNIT_TEST(PositionHeading_StandingAsInTheRecheck)
{
  struct Fix
  {
    double m_seconds, m_lat, m_lon;
  };
  double constexpr kStop = 1395.6;
  WatchWalk walk(false /* isBicycle */, 5, 0, 0);
  walk.AdvanceTo(1300);
  for (auto const & fix : {Fix{1356.7, 46.6152566, 14.2955808},
                           {1359.7, 46.6153361, 14.2955702},
                           {1363.7, 46.6154003, 14.2956095},
                           {1374.7, 46.6154510, 14.2955748},
                           {1378.7, 46.6154944, 14.2955469},
                           {1381.7, 46.6155400, 14.2955020},
                           {1383.7, 46.6155844, 14.2955164},
                           {1385.7, 46.6156432, 14.2955036},
                           {1388.7, 46.6157011, 14.2954930},
                           {1393.7, 46.6157491, 14.2954842},
                           {1399.7, 46.6156951, 14.2955278},
                           {1405.7, 46.6157432, 14.2954987},
                           {1413.7, 46.6156966, 14.2955281},
                           {1419.7, 46.6156457, 14.2955816},
                           {1421.7, 46.6156797, 14.2955315},
                           {1425.7, 46.6157294, 14.2955846},
                           {1432.7, 46.6156876, 14.2955518},
                           {1435.7, 46.6156889, 14.2954527}})
  {
    // Between the positions too: the turn is a glide.
    while (walk.m_seconds + 0.5 < fix.m_seconds)
    {
      walk.AdvanceTo(walk.m_seconds + 0.5);
      auto const course = walk.m_heading.GetCourse();
      TEST(walk.m_seconds < kStop || !course || std::abs(Difference(*course, 0)) < 60, (walk.m_seconds, *course));
    }
    walk.AdvanceTo(fix.m_seconds);
    walk.Fix((fix.m_lon - kLon) * 76'480.0, (fix.m_lat - kLat) * 111'200.0);
  }
}

// The Wear recheck 4 of 2026-12-24: 30 s along the route to the south, a stop, 12 s later a minute of noise of 3 m, a
// position a second, with one 11 m off; at the automatic pause the arrow turned back.
UNIT_TEST(PositionHeading_StandingWithAnOutlier)
{
  struct Off
  {
    double m_north, m_east;
  };
  std::vector<Off> const noise = {
      {7.0, -2.0},   {1.2, 0.4},   {2.5, -4.2},  {-1.2, -2.3}, {-3.2, -2.5}, {-1.5, -0.9}, {-2.7, 1.3},  {-1.6, -9.6},
      {3.6, -1.2},   {-2.2, 0.8},  {0.7, 0.2},   {-2.6, 0.6},  {-4.6, 4.3},  {-3.8, -0.6}, {0.1, 0.7},   {-0.7, 1.4},
      {-10.9, -0.7}, {-0.9, -1.7}, {4.2, -3.3},  {-0.6, -6.5}, {0.4, -5.3},  {-5.1, 6.7},  {1.7, -0.4},  {0.1, -4.8},
      {-3.6, 0.9},   {-6.8, 0.4},  {-5.7, -0.0}, {-3.8, 4.9},  {2.7, -2.0},  {-6.1, -2.8}, {-0.6, -3.4}, {0.5, 2.6},
      {-0.6, -1.7},  {2.0, -1.3},  {2.2, -1.4},  {4.5, -1.2},  {-3.6, -0.1}, {-2.3, -3.3}, {-0.8, 1.9},  {-7.0, -0.5},
      {-0.8, -0.8},  {2.1, -4.4},  {1.6, -1.1},  {-0.0, -1.0}, {-1.4, -2.0}, {0.9, 6.1},   {2.9, 2.3},   {1.4, -1.8},
      {1.5, 6.0},    {-4.2, 2.2},  {2.8, 0.6},   {2.1, 4.0},   {6.5, 3.7},   {4.8, 0.8},   {2.3, 0.3},   {0.7, -1.6},
      {1.9, 4.2},    {-0.7, 0.6},  {1.7, -0.1},  {2.7, 0.6}};
  for (bool const isBicycle : {false, true})
  {
    for (double const filter : {0, 5})
    {
      for (bool const isOnRoute : {false, true})
      {
        WatchWalk walk(isBicycle, filter, 0, 0);
        double const speed = isBicycle ? 5 : 1.4;
        for (int i = 0; i < 33; ++i)
          walk.Second(180, speed);
        double const north = -33 * speed;
        int second = 0;
        auto const stand = [&](double offEast, double offNorth)
        {
          walk.AdvanceTo(walk.m_seconds + 1);
          double const course = walk.Seen(offEast, north + offNorth);
          double const way = walk.m_heading.GetWayCourse(isOnRoute ? 180 : -1);
          ++second;
          for (double const c : {course, way})
            TEST(c < 0 || std::abs(Difference(c, 180)) < 90, (isBicycle, filter, isOnRoute, second, course, way));
        };
        for (int i = 0; i < 12; ++i)
          stand(0, 0);
        for (auto const & off : noise)
          stand(off.m_east, off.m_north);
        for (int i = 0; i < 60; ++i)
          stand(0, 0);
      }
    }
  }
}

// Standing after a walk or a ride, navigating or recording, the noise of the positions does not turn the arrow and the
// map back.
UNIT_TEST(PositionHeading_StandingNoise)
{
  int constexpr kStops = 100;
  for (bool const isBicycle : {false, true})
  {
    for (double const filter : {0, 5})
    {
      for (auto const & [noise, maxTurned] : {std::pair{3.0, 0}, {4.0, 2}, {5.0, 3}, {6.0, 5}})
      {
        int turned = 0;
        for (int seed = 0; seed < kStops; ++seed)
        {
          WatchWalk walk(isBicycle, filter, noise, seed);
          for (int i = 0; i < 60; ++i)
            walk.Second(0, isBicycle ? 5 : 1.4);
          bool isTurned = false;
          for (int i = 0; i < 60; ++i)
          {
            double const course = walk.Second(0, 0);
            // Navigating, along the route while within a quarter turn of it.
            double const way = walk.m_heading.GetWayCourse(0);
            if (course < 0)
              break;
            isTurned = isTurned || std::abs(Difference(course, 0)) > 90 || std::abs(Difference(way, 0)) > 90;
          }
          turned += isTurned;
        }
        LOG(LINFO, (isBicycle ? "Bicycle" : "On foot", "filter", filter, "noise", noise, "turned back at", turned, "of",
                    kStops, "stops"));
        TEST_LESS_OR_EQUAL(turned, maxTurned, (isBicycle, filter, noise));
      }
    }
  }
}

// Turned back for sure: seen within 10 s of the turn with a position each 5 m, also on noise.
UNIT_TEST(PositionHeading_TurnBackOnTheWatch)
{
  struct Case
  {
    bool m_isBicycle;
    double m_noise;
    double m_maxMean;
    int m_max;
  };
  int constexpr kWalks = 48;
  for (auto const & c : {Case{false, 0, 8, 10},
                         {false, 1, 10, 16},
                         {false, 3, 18, 60},
                         {true, 0, 4, 5},
                         {true, 1, 5, 8},
                         {true, 3, 9, 15}})
  {
    double const speed = c.m_isBicycle ? 5 : 1.4;
    int sum = 0;
    int longest = 0;
    for (int seed = 0; seed < kWalks; ++seed)
    {
      WatchWalk walk(c.m_isBicycle, 5, c.m_noise, seed);
      for (int i = 0; i < 60 + seed % 12; ++i)
        walk.Second(0, speed);
      int seconds = 1;
      while (seconds < 60 && std::abs(Difference(walk.Second(180, speed), 180)) > 30)
        ++seconds;
      sum += seconds;
      longest = std::max(longest, seconds);
    }
    double const mean = static_cast<double>(sum) / kWalks;
    LOG(LINFO,
        (c.m_isBicycle ? "Bicycle" : "On foot", "noise", c.m_noise, "turned back after", mean, "s, at most", longest));
    TEST_LESS_OR_EQUAL(mean, c.m_maxMean, (c.m_isBicycle, c.m_noise));
    TEST_LESS_OR_EQUAL(longest, c.m_max, (c.m_isBicycle, c.m_noise));
  }
}

// After a stop the session tells the moving some 23 s late on foot; the way is known from the positions before, and
// stays known as the session tells it. Standing does not set off.
UNIT_TEST(PositionHeading_SetOffBeforeTheSession)
{
  for (double const noise : {0, 1})
  {
    for (double const way : {0, 90, 180})
    {
      for (int seed = 0; seed < 24; ++seed)
      {
        WatchWalk walk(false /* isBicycle */, 5, noise, seed);
        for (int i = 0; i < 60 + seed % 12; ++i)
          walk.Second(0, 1.4);
        for (int i = 0; i < 60; ++i)
          walk.Second(0, 0);
        for (int i = 0; i < 120; ++i)
          TEST_LESS(walk.Second(0, 0), 0, (noise, seed, i));
        int known = 0;
        for (int i = 1; i <= 60; ++i)
        {
          double const course = walk.Second(way, 1.4);
          if (known == 0 && course >= 0)
          {
            known = i;
            TEST(!walk.m_tracker.IsMoving(walk.m_seconds), ("Before the session", noise, way, seed));
          }
          if (known > 0)
            TEST(course >= 0 && std::abs(Difference(course, way)) < 45, (noise, way, seed, i, course));
        }
        // Back the way it came the first meters pass by the last position again.
        TEST(known > 0 && known <= (noise > 0 ? 18 : way == 180 ? 15 : 12), (noise, way, seed, known));
      }
    }
  }
}

// The same with the GPS's course, its speed not exact enough for the session to tell the moving by it: the way is known
// not later than without the course, the last way at once. Standing its noise sets off nothing.
UNIT_TEST(PositionHeading_SetOffWithTheGpsCourse)
{
  for (double const filter : {0, 5})
  {
    for (int seed = 0; seed < 24; ++seed)
    {
      WatchWalk walk(false /* isBicycle */, filter, 1, seed);
      Noise course(60), speed(0.5);
      for (int i = 0; i < seed; ++i)
        course(), speed();
      for (int i = 0; i < 120; ++i)
      {
        walk.m_gpsCourse = std::fmod(course() + 720, 360);
        walk.m_gpsSpeed = std::abs(speed());
        TEST_LESS(walk.Second(0, 0), 0, (filter, seed, i));
      }
      int known = 0;
      for (int i = 1; i <= 60; ++i)
      {
        walk.m_gpsCourse = 90;
        walk.m_gpsSpeed = 1.4;
        double const shown = walk.Second(90, 1.4);
        if (i > filter)
          TEST_EQUAL(walk.m_heading.GetLastWay(), std::optional<double>(90), (filter, seed, i));
        if (known == 0 && shown >= 0)
        {
          known = i;
          TEST(!walk.m_tracker.IsMoving(walk.m_seconds), ("Before the session", filter, seed));
        }
        if (known > 0)
          TEST(shown >= 0 && std::abs(Difference(shown, 90)) < 5, (filter, seed, i, shown));
      }
      TEST(known > 0 && known <= 18, (filter, seed, known));
    }
  }
}

// The course is held some 8 s from the stop itself, not from the session's some 13 to 23 s later, and hardly ever lost
// on the way (a corner in it).
UNIT_TEST(PositionHeading_CourseGoneSoonAfterTheStop)
{
  struct Case
  {
    bool m_isBicycle;
    double m_filter;
    double m_noise;
    double m_maxMean;
    int m_maxLost;
  };
  int constexpr kWalks = 100;
  int constexpr kWaySeconds = 120;
  for (auto const & c : {Case{false, 0, 0, 8, 0},
                         {false, 0, 1, 10, 0},
                         {false, 0, 3, 22, 3},
                         {false, 5, 0, 9, 0},
                         {false, 5, 1, 12, 0},
                         {false, 5, 3, 28, 15},
                         {false, 10, 0, 18, 0},
                         {false, 10, 1, 22, 0},
                         {true, 0, 0, 8, 0},
                         {true, 0, 3, 11, 0},
                         {true, 5, 0, 9, 0},
                         {true, 5, 1, 9, 0},
                         {true, 5, 3, 14, 0}})
  {
    double const speed = c.m_isBicycle ? 5 : 1.4;
    int sum = 0;
    int longest = 0;
    int shortest = 100;
    int lost = 0;
    int lostSeconds = 0;
    for (int seed = 0; seed < kWalks; ++seed)
    {
      WatchWalk walk(c.m_isBicycle, c.m_filter, c.m_noise, seed);
      int secondsWithout = 0;
      for (int i = 0; i < kWaySeconds + seed % 12; ++i)
        secondsWithout += walk.Second(i < 90 ? 0 : 90, speed) < 0 && i > 60;
      lost += secondsWithout > 0;
      lostSeconds += secondsWithout;
      int seconds = 1;
      while (seconds < 60 && walk.Second(0, 0) >= 0)
        ++seconds;
      sum += seconds;
      longest = std::max(longest, seconds);
      shortest = std::min(shortest, seconds);
    }
    double const mean = static_cast<double>(sum) / kWalks;
    LOG(LINFO, (c.m_isBicycle ? "Bicycle" : "On foot", "filter", c.m_filter, "noise", c.m_noise, "gone after", mean,
                "s,", shortest, "to", longest, "; lost on the way", lost, "times,", lostSeconds, "s"));
    TEST_LESS_OR_EQUAL(mean, c.m_maxMean, (c.m_isBicycle, c.m_filter, c.m_noise));
    TEST_LESS_OR_EQUAL(lost, c.m_maxLost, (c.m_isBicycle, c.m_filter, c.m_noise));
  }
}

// Going on after a short stop, also right after the automatic pause: the way is known within some seconds, and is not
// lost again while going.
UNIT_TEST(PositionHeading_GoingOnAfterAStop)
{
  for (bool const isBicycle : {false, true})
  {
    for (double const filter : {0, 5})
    {
      for (int const stop : {3, 6, 10, 15, 20, 25, 30, 40})
      {
        int longest = 0;
        for (int phase = 0; phase < 12; ++phase)
        {
          for (double const way : {0, 90, 180})
          {
            WatchWalk walk(isBicycle, filter, 0, 0);
            double const speed = isBicycle ? 5 : 1.4;
            for (int i = 0; i < 60 + phase; ++i)
              walk.Second(0, speed);
            for (int i = 0; i < stop; ++i)
              walk.Second(0, 0);
            int known = 0;
            for (int i = 1; i <= 60; ++i)
            {
              double const course = walk.Second(way, speed);
              bool const isAlong = course >= 0 && std::abs(Difference(course, way)) < 45;
              if (!isAlong)
                known = i;
            }
            longest = std::max(longest, known);
          }
        }
        LOG(LINFO, (isBicycle ? "Bicycle" : "On foot", "filter", filter, "after a stop of", stop, "s along the way in",
                    longest, "s at most"));
        // Before the stop is told a turn waits for the steps of the positions.
        int const most = isBicycle ? 7 : (stop < 10 ? 19 : 14);
        TEST_LESS_OR_EQUAL(longest, most, (isBicycle, filter, stop));
      }
    }
  }
}
// Standing the GPS may give its speed without a course: the course is held 8 s from there too.
UNIT_TEST(PositionHeading_StopByTheSpeedWithoutACourse)
{
  PositionHeading heading;
  heading.SetMoving(true, 0);
  double t = 0;
  auto const go = [&](int seconds, double course, double speed)
  {
    for (int i = 0; i < seconds; ++i, ++t)
      heading.OnFix(kLat, kLon, 5, course, speed, t);
    heading.Advance(t);
  };
  go(20, 90, 1.4);
  go(6, -1, 0);
  TEST(heading.GetCourse(), ());
  // Going again in time.
  go(3, -1, 0.8);
  go(6, -1, 0);
  TEST(heading.GetCourse(), ());
  go(4, -1, 0);
  TEST(!heading.GetCourse(), ());
}
}  // namespace position_heading_tests
