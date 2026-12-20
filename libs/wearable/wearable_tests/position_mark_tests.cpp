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

UNIT_TEST(PositionMark_WayArrowOnlyNavigating)
{
  // Off a route the dot with its glow and beam, moving too; navigating the small arrow while moving.
  TEST(!ShowsWayArrow(false, false), ());
  TEST(!ShowsWayArrow(true, false), ());
  TEST(!ShowsWayArrow(false, true), ());
  TEST(ShowsWayArrow(true, true), ());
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
