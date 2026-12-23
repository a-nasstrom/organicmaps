#include "testing/testing.hpp"

#include "wearable/position_mark.hpp"

#include <optional>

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

void TestMark(PositionMark const & mark, PositionMark::Kind kind, double angle)
{
  TEST_EQUAL(mark.m_kind, kind, ());
  TEST_EQUAL(mark.m_angle, angle, ());
}

UNIT_TEST(PositionMark_WayArrowOnlyNavigatingAndMoving)
{
  using Kind = PositionMark::Kind;
  // Off a route, standing or moving: the dot with its triangle where the watch looks, never the course.
  TestMark(GetPositionMark(View::Light, false, false, -1, 30), Kind::Dot, 30);
  TestMark(GetPositionMark(View::Light, true, false, 120, 30), Kind::Dot, 30);
  // Navigating and stopped (a route planned only is no navigation): the dot and the triangle again.
  TestMark(GetPositionMark(View::Light, false, true, 120, 30), Kind::Dot, 30);
  // Navigating and moving: the arrow along the way, the compass not shown.
  TestMark(GetPositionMark(View::Light, true, true, 120, 30), Kind::WayArrow, 120);
  TestMark(GetPositionMark(View::Light, true, true, 120, -1), Kind::WayArrow, 120);
  // Moving without a course yet: the dot.
  TestMark(GetPositionMark(View::Light, true, true, -1, 30), Kind::Dot, 30);
}

// The neon views: the arrow alone while guided and moving, the rest as in the other views.
UNIT_TEST(PositionMark_PlainArrow)
{
  using Kind = PositionMark::Kind;
  for (auto const view : {View::Light, View::Dark, View::NeonBlue, View::Roadster})
  {
    bool const isNeon = view == View::NeonBlue || view == View::Roadster;
    TestMark(GetPositionMark(view, true, true, 120, 30), isNeon ? Kind::PlainArrow : Kind::WayArrow, 120);
    TestMark(GetPositionMark(view, false, true, 120, 30), Kind::Dot, 30);
    TestMark(GetPositionMark(view, true, false, 120, 30), Kind::Dot, 30);
    TestMark(GetPositionMark(view, true, true, -1, 30), Kind::Dot, 30);
  }
}

UNIT_TEST(PositionMark_NoCompass)
{
  using Kind = PositionMark::Kind;
  // Without a compass heading (none on the watch, the setting off, the power saved): the dot alone, never the course
  // in its place.
  TestMark(GetPositionMark(View::Light, false, false, -1, -1), Kind::Dot, -1);
  TestMark(GetPositionMark(View::Light, true, false, 90, -1), Kind::Dot, -1);
  TestMark(GetPositionMark(View::Light, false, true, 90, -1), Kind::Dot, -1);
}

UNIT_TEST(PositionMark_Angles)
{
  using Kind = PositionMark::Kind;
  // North is a heading; a full turn is north again.
  TestMark(GetPositionMark(View::Light, false, false, -1, 0), Kind::Dot, 0);
  TestMark(GetPositionMark(View::Light, false, false, -1, 360), Kind::Dot, 0);
  TestMark(GetPositionMark(View::Light, false, false, -1, 359.5), Kind::Dot, 359.5);
  TestMark(GetPositionMark(View::Light, true, true, 365, 10), Kind::WayArrow, 5);
}

UNIT_TEST(PositionMark_WayCourse)
{
  // Off the route, or without a course.
  TEST_EQUAL(GetWayCourse(45, -1), 45, ());
  TEST_LESS(GetWayCourse(-1, 90), 0, ());
  TEST_LESS(GetWayCourse(-1, -1), 0, ());

  // On the route the course's noise does not turn the arrow, across north too.
  TEST_EQUAL(GetWayCourse(80, 90), 90, ());
  TEST_EQUAL(GetWayCourse(350, 10), 10, ());
  TEST_EQUAL(GetWayCourse(20, 340), 340, ());

  // Across or against the route: the course.
  TEST_EQUAL(GetWayCourse(180, 90), 180, ());
  TEST_EQUAL(GetWayCourse(270, 90), 270, ());
  TEST_EQUAL(GetWayCourse(185, 5), 185, ());
}
}  // namespace position_mark_tests
