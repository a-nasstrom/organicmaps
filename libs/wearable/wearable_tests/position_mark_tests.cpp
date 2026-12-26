#include "testing/testing.hpp"

#include "wearable/position_heading.hpp"
#include "wearable/position_mark.hpp"

#include <array>
#include <limits>
#include <optional>
#include <string>
#include <utility>

namespace position_mark_tests
{
using namespace wearable;

// A position each second of a walk at the GPS's speed, east of the start by the meters.
void Walk(PositionTracker & tracker, double fromSeconds, double toSeconds, double startMeters, double speed,
          std::optional<double> doppler)
{
  for (double t = fromSeconds; t <= toSeconds; t += 1)
  {
    double const east = startMeters + speed * (t - fromSeconds);
    tracker.OnFix(46.62, 14.30 + east / 76'480.0, t, 5, doppler, doppler ? std::optional<double>(0.3) : std::nullopt);
  }
}

// Moving and stopped by the workout's own stop (review 2 P1-10): on foot below 0.5 m/s for 8 s or a silence of
// GetSilentSeconds, by bicycle below 1.5 m/s; moving again faster than that, without blinking at the stop's speed.
UNIT_TEST(PositionMark_MovingByTheWorkoutsStop)
{
  PositionTracker foot;
  foot.SetPlan(5, false, 0);
  TEST(!foot.IsMoving(0), ("Before any position"));
  Walk(foot, 0, 30, 0, 1.4, 1.4);
  TEST(foot.IsMoving(30), ());
  // Slower than a stop for 8 s: stopped, dated at its start.
  Walk(foot, 31, 45, 42, 0.2, 0.2);
  TEST(!foot.IsMoving(45), ());
  // Off again: two positions faster than twice the stop's speed.
  Walk(foot, 46, 50, 45, 1.4, 1.4);
  TEST(foot.IsMoving(50), ());
  // The GPS silent with the filter of 5 m: stopped after 15 s, not lost while the motion says still.
  foot.SetMotion(true);
  TEST(foot.IsMoving(64), ());
  TEST_LESS_OR_EQUAL(*foot.GetNextChange(50), 65.0, ("The speed going, then the stop"));
  TEST_ALMOST_EQUAL_ABS(*foot.GetNextChange(61), 65.0, 1e-9, ());
  foot.Tick(65);
  TEST(!foot.IsMoving(65), ());
  TEST(!foot.IsLost(200), ());

  // 1.2 m/s by bicycle is a stop after 4 s (until 15 m from it), on foot a walk.
  PositionTracker bike(true);
  Walk(bike, 0, 8, 0, 1.2, 1.2);
  TEST(!bike.IsMoving(8), ());
  bike.SetBicycle(false);
  Walk(bike, 31, 60, 10, 1.2, 1.2);
  TEST(bike.IsMoving(60), ());

  // Without the GPS's speed, by the way of the last seconds; an unknown speed does not stop it at once.
  PositionTracker plain;
  Walk(plain, 0, 40, 0, 1.4, std::nullopt);
  TEST(plain.IsMoving(40), ());

  // Lost while moving: no arrow. With the precise GPS's filter and the motion telling it, after 60 s.
  PositionTracker lost;
  lost.SetPlan(5, false, 0);
  lost.SetMotion(false);
  Walk(lost, 0, 30, 0, 1.4, 1.4);
  TEST(lost.IsMoving(30), ());
  lost.Tick(90);
  TEST(lost.IsLost(90), ());
  TEST(!lost.IsMoving(90), ());
  // The motion's updates stopped (review 2 R3-6): its last "moving" is not kept, the silence is a stop.
  lost.SetMotion(std::nullopt);
  TEST(!lost.IsLost(90), ());
}

double constexpr kAtOnce = std::numeric_limits<double>::infinity();
std::array constexpr kViews = {View::Light, View::Dark, View::NeonBlue, View::Roadster};

enum class Shown
{
  Dot,
  DotAndTip,
  Arrow
};

void TestMark(PositionMarker const & marker, Shown shown, double angle, std::string const & what)
{
  for (auto const view : kViews)
  {
    auto const mark = marker.Get(view);
    TEST_ALMOST_EQUAL_ABS(mark.m_angle, angle, 1e-9, (view, what));
    // Never both the dot and the large arrow, never nothing; a good accuracy, or none known, under the dot only.
    TEST_EQUAL(mark.m_dotRadius > 0, shown != Shown::Arrow, (view, what));
    TEST_EQUAL(mark.m_hasAccuracy, shown != Shown::Arrow, (view, what));
    TEST_EQUAL(mark.m_arrowSize > 0, shown != Shown::Dot, (view, what));
    TEST_EQUAL(mark.m_arrowOffset > 0, shown == Shown::DotAndTip, (view, what));
    TEST_GREATER(mark.m_edge, 0, (view, what));
  }
}

// Each view, with an outing (a route, the approach, a way back, a recording: all the same) or without, each direction
// known or not.
UNIT_TEST(PositionMark_EveryCombination)
{
  struct Case
  {
    bool m_isOuting;
    double m_course;
    double m_look;
    double m_lastWay;
    Shown m_shown;
    double m_angle;
  };
  Case constexpr kCases[] = {
      {false, -1, -1, -1, Shown::Dot, -1},
      {false, -1, 30, -1, Shown::DotAndTip, 30},
      // Without an outing the course is never told in the look's place.
      {false, 120, -1, 70, Shown::Dot, -1},
      {false, 120, 30, 70, Shown::DotAndTip, 30},
      {true, -1, -1, -1, Shown::Dot, -1},
      // The last way only when nothing better is known.
      {true, -1, -1, 70, Shown::Arrow, 70},
      {true, -1, 30, -1, Shown::Arrow, 30},
      {true, -1, 30, 70, Shown::Arrow, 30},
      {true, 120, -1, 70, Shown::Arrow, 120},
      {true, 120, 30, 70, Shown::Arrow, 120},
  };
  for (auto const & test : kCases)
  {
    PositionMarker marker;
    marker.Aim(test.m_isOuting, test.m_course, test.m_look, test.m_lastWay, false /* isMapTurned */);
    marker.Step(kAtOnce);
    TEST(marker.IsSettled(), ());
    TestMark(marker, test.m_shown, test.m_angle,
             std::to_string(test.m_isOuting) + " " + std::to_string(test.m_course) + " " + std::to_string(test.m_look) +
                 " " + std::to_string(test.m_lastWay));
  }
}

// Moving and standing by the watch's own course, on a route and on a recording without one.
UNIT_TEST(PositionMark_StandingKeepsTheLastDirection)
{
  for (bool const hasRoute : {false, true})
  {
    for (double const look : {-1.0, 200.0})
    {
      double const routeCourse = hasRoute ? 80 : -1;
      double const expected = hasRoute ? 80 : 90;
      PositionHeading heading;
      PositionMarker marker;
      auto const aim = [&](bool isOuting)
      {
        marker.Aim(isOuting, heading.GetWayCourse(routeCourse), look, heading.GetLastWay().value_or(-1),
                   false /* isMapTurned */);
        marker.Step(kAtOnce);
      };
      heading.SetMoving(true, 0);
      double t = 0;
      for (; t <= 20; t += 1)
        heading.OnFix(46.62, 14.30 + 1.4 * t / 76'480.0, 5, 90, 1.4, t);
      heading.Advance(t);
      aim(true);
      TestMark(marker, Shown::Arrow, expected, "Moving");

      // The course itself is gone soon after the stop, the arrow is not.
      heading.SetMoving(false, t);
      heading.Advance(t + 600);
      TEST(!heading.GetCourse(), ());
      aim(true);
      TestMark(marker, Shown::Arrow, expected, "Standing");

      // The outing over: the dot; the next one begins with the old way only without a compass.
      aim(false);
      TestMark(marker, look < 0 ? Shown::Dot : Shown::DotAndTip, look, "Over");
      aim(true);
      TestMark(marker, Shown::Arrow, look < 0 ? 90 : look, "The next one");
    }
  }
}

// Two outings, the second begun at once and by another way: none of the first one's direction in it where a compass
// tells the look, without one its last way until a newer one; with the GPS's course and with the one of the positions
// only.
UNIT_TEST(PositionMark_ANewOutingInheritsNoDirection)
{
  for (bool const hasGpsCourse : {false, true})
  {
    for (double const look : {-1.0, 200.0})
    {
      PositionHeading heading;
      PositionMarker marker;
      double lat = 46.62, lon = 14.30, t = 0;
      auto const aim = [&](bool isOuting)
      {
        heading.SetOuting(isOuting);
        heading.Advance(t);
        marker.Aim(isOuting, heading.GetCourse().value_or(-1), look, heading.GetLastWay().value_or(-1),
                   false /* isMapTurned */);
        marker.Step(kAtOnce);
      };
      // Returns the meters gone until the arrow points along the way.
      auto const walk = [&](double north, double east, double course, double inherited)
      {
        std::optional<double> known;
        for (int i = 1; i <= 60; ++i)
        {
          t += 1;
          lat += 1.4 * north / 111'320.0;
          lon += 1.4 * east / 76'480.0;
          heading.OnFix(lat, lon, 5, hasGpsCourse ? course : -1, hasGpsCourse ? 1.4 : -1, t);
          aim(true);
          double const angle = marker.Get(View::Light).m_angle;
          if (inherited >= 0 && look >= 0)
            TEST_GREATER(std::abs(std::remainder(angle - inherited, 360.0)), 45, (i, angle));
          bool const isAlong = angle >= 0 && std::abs(std::remainder(angle - course, 360.0)) < 5;
          if (isAlong && !known)
            known = 1.4 * i;
          // Before the first course of its own: where the watch looks, else the last way, else the dot alone.
          double const shown = look < 0 ? inherited : look;
          if (!known)
            TestMark(marker, shown < 0 ? Shown::Dot : Shown::Arrow, shown, "No own course yet");
        }
        TEST(known, ());
        return *known;
      };
      heading.SetMoving(true, 0);
      heading.OnFix(lat, lon, 5, -1, -1, t);
      aim(true);
      walk(1, 0, 0, -1);
      aim(false);
      t += 2;
      aim(true);
      TestMark(marker, Shown::Arrow, look < 0 ? 0 : look, "The second begins");
      TEST_LESS(walk(0, 1, 90, 0), 40, (hasGpsCourse));
    }
  }
}

// The tip at the dot grows into the arrow, turning to the way by the shorter side, and back.
// On a map turned with the user the arrow looks up, whichever way the map goes by: the course, or the compass before it
// and once it is dropped.
UNIT_TEST(PositionMark_LooksUpOnATurnedMap)
{
  for (double const look : {10.0, 130.0, 300.0})
  {
    PositionMarker marker;
    double map = 0;
    auto const testUp = [&](double wayCourse, double heading, double expected)
    {
      map = TurnMap(GetMapTurn(true /* isOuting */, true /* isHeadingUp */), map, wayCourse, heading, true /* force */);
      marker.Aim(true, wayCourse, heading, -1 /* lastWay */, true /* isMapTurned */);
      marker.Step(kAtOnce);
      TEST_ALMOST_EQUAL_ABS(map, expected, 1e-9, (look, wayCourse, heading));
      TEST_ALMOST_EQUAL_ABS(marker.Get(View::Dark).m_angle, map, 1e-9, (look, wayCourse, heading));
    };
    testUp(-1, look, look);
    testUp(200, look, 200);
    testUp(-1, look, look);
    testUp(80, look, 80);
    // Without a compass both stay.
    testUp(-1, -1, 80);
    // North up, standing: where the outing went last.
    marker.Aim(true, -1, look, -1 /* lastWay */, false /* isMapTurned */);
    marker.Step(kAtOnce);
    TEST_ALMOST_EQUAL_ABS(marker.Get(View::Dark).m_angle, 80.0, 1e-9, (look));
  }
}

UNIT_TEST(PositionMark_TheTipGrowsIntoTheArrow)
{
  PositionMarker marker;
  marker.Aim(false, -1, 350, -1 /* lastWay */, false /* isMapTurned */);
  marker.Step(kAtOnce);
  marker.Aim(true, 20, 350, -1 /* lastWay */, false /* isMapTurned */);
  TEST(!marker.IsSettled(), ());
  auto last = marker.Get(View::Dark);
  TEST_ALMOST_EQUAL_ABS(last.m_angle, 350.0, 1e-9, ("Not by a jump"));
  int steps = 0;
  while (!marker.IsSettled())
  {
    marker.Step(1 / 30.0);
    auto const mark = marker.Get(View::Dark);
    TEST_GREATER_OR_EQUAL(mark.m_arrowSize, last.m_arrowSize, ());
    TEST_LESS_OR_EQUAL(mark.m_arrowOffset, last.m_arrowOffset, ());
    TEST_LESS_OR_EQUAL(mark.m_dotRadius, last.m_dotRadius, ());
    TEST(mark.m_angle >= 350 || mark.m_angle <= 20, (mark.m_angle));
    last = mark;
    TEST_LESS(++steps, 60, ("Within two seconds"));
  }
  TEST_GREATER(steps, 5, ());
  TestMark(marker, Shown::Arrow, 20, "Grown");

  // The outing over without a compass: the arrow shrinks into the dot.
  marker.Aim(false, -1, -1, -1 /* lastWay */, false /* isMapTurned */);
  marker.Step(1 / 30.0);
  TEST_ALMOST_EQUAL_ABS(marker.Get(View::Dark).m_angle, 20.0, 1e-9, ());
  for (steps = 0; !marker.IsSettled(); ++steps)
  {
    marker.Step(1 / 30.0);
    TEST_LESS(steps, 60, ());
  }
  TestMark(marker, Shown::Dot, -1, "Shrunk");
}

// The two marks of a view are one family: one edge, the tip clear of the dot and smaller than it.
UNIT_TEST(PositionMark_OneFamily)
{
  for (auto const view : kViews)
  {
    PositionMarker marker;
    marker.Aim(false, -1, 0, -1 /* lastWay */, false /* isMapTurned */);
    marker.Step(kAtOnce);
    auto const dot = marker.Get(view);
    marker.Aim(true, 0, 0, -1 /* lastWay */, false /* isMapTurned */);
    marker.Step(kAtOnce);
    auto const arrow = marker.Get(view);
    TEST_EQUAL(dot.m_edge, arrow.m_edge, (view));
    TEST_LESS(dot.m_arrowSize, dot.m_dotRadius, (view));
    TEST_GREATER(dot.m_arrowOffset - 0.8 * dot.m_arrowSize - dot.m_edge, dot.m_dotRadius + dot.m_edge, (view));
    TEST_GREATER(arrow.m_arrowSize, dot.m_dotRadius, (view));
  }
}

UNIT_TEST(PositionMark_Angles)
{
  // North is a direction; a full turn is north again.
  for (auto const & [from, to] : {std::pair(0.0, 0.0), {360.0, 0.0}, {359.5, 359.5}, {365.0, 5.0}})
  {
    PositionMarker marker;
    marker.Aim(false, -1, from, -1 /* lastWay */, false /* isMapTurned */);
    marker.Step(kAtOnce);
    TestMark(marker, Shown::DotAndTip, to, "Look");
    marker.Aim(true, from, 100, -1 /* lastWay */, false /* isMapTurned */);
    marker.Step(kAtOnce);
    TestMark(marker, Shown::Arrow, to, "Course");
  }
}
// Under the arrow the circle of a poor accuracy only, without blinking around the bound; under the dot of each.
UNIT_TEST(PositionMark_PoorAccuracy)
{
  PositionMarker arrow, dot;
  arrow.Aim(true /* isOuting */, 90, -1, -1 /* lastWay */, false /* isMapTurned */);
  arrow.Step(kAtOnce);
  dot.Aim(false /* isOuting */, -1, -1, -1 /* lastWay */, false /* isMapTurned */);
  dot.Step(kAtOnce);
  TEST(!arrow.Get(View::Light).m_hasAccuracy, ("Not known yet"));

  std::pair<double, bool> constexpr kFixes[] = {{5, false},  {20, false}, {21, true}, {19, true},
                                                {21, true},  {80, true},  {17, true}, {15, false},
                                                {19, false}, {30, true},  {5, false}};
  double seconds = 0;
  for (auto const & [meters, isShown] : kFixes)
  {
    arrow.SetAccuracy(meters, ++seconds);
    dot.SetAccuracy(meters, seconds);
    TEST_EQUAL(arrow.Get(View::Light).m_hasAccuracy, isShown, (meters, seconds));
    TEST(dot.Get(View::Light).m_hasAccuracy, (meters));
  }

  // While the tip grows into the arrow a poor one's circle stays, a good one's goes at once.
  for (double const meters : {5.0, 40.0})
  {
    PositionMarker marker;
    marker.Aim(false, -1, 90, -1 /* lastWay */, false /* isMapTurned */);
    marker.Step(kAtOnce);
    marker.SetAccuracy(meters, 0);
    marker.Aim(true, 90, 90, -1 /* lastWay */, false /* isMapTurned */);
    marker.Step(0.1);
    TEST_EQUAL(marker.Get(View::Light).m_hasAccuracy, meters > 20, (meters));
  }
}

// The latest fix's accuracy, the user standing: from 80 m to 5 m.
UNIT_TEST(PositionMark_AccuracyFollowsTheLatestFix)
{
  PositionMarker marker;
  TEST(marker.SetAccuracy(80, 10), ());
  TEST(marker.SetAccuracy(30, 11), ());
  TEST(marker.SetAccuracy(5, 12), ());
  TEST_EQUAL(marker.GetAccuracyMeters(), 5, ());
  // Nothing to draw anew.
  TEST(!marker.SetAccuracy(5.3, 13), ());
  TEST_EQUAL(marker.GetAccuracyMeters(), 5, ());
  // Small steps add up.
  TEST(marker.SetAccuracy(5.6, 14), ());
  // A cached fix from before, as a request begins with.
  TEST(!marker.SetAccuracy(80, 9), ());
  TEST_EQUAL(marker.GetAccuracyMeters(), 5.6, ());
  // Not known.
  TEST(marker.SetAccuracy(-1, 15), ());
  TEST_EQUAL(marker.GetAccuracyMeters(), 0, ());
  TEST(!marker.SetAccuracy(-1, 16), ());
}

UNIT_TEST(PositionMark_AccuracyRadius)
{
  // As it is while its edge is seen, then the largest one, on a wide screen as on a high one.
  TEST_EQUAL(GetAccuracyRadius(40, 162, 197), 40, ());
  TEST_EQUAL(GetAccuracyRadius(100, 162, 197), GetAccuracyRadius(1000, 197, 162), ());
  TEST_LESS(GetAccuracyRadius(1000, 162, 197), 162 / 2.0, ());
}
}  // namespace position_mark_tests
