#include "testing/testing.hpp"

#include "wearable/position_mark.hpp"

namespace position_mark_tests
{
using namespace wearable;

UNIT_TEST(PositionMark_MovingWithHysteresis)
{
  // Standing, or the speed not known: no arrow of the way.
  TEST(!IsMoving(-1, false), ());
  TEST(!IsMoving(-1, true), ());
  TEST(!IsMoving(0, false), ());
  TEST(!IsMoving(0.6, false), ());

  // Starting: from the phone's speed for a course.
  TEST(IsMoving(kMovingSpeed, false), ());
  TEST(IsMoving(1.4, false), ());

  // Slowing down at a stop: the arrow stays until clearly stopped, not to blink.
  TEST(IsMoving(0.6, true), ());
  TEST(IsMoving(kStoppedSpeed, true), ());
  TEST(!IsMoving(0.3, true), ());

  // Driving.
  TEST(IsMoving(30, false), ());
  TEST(IsMoving(30, true), ());
}

UNIT_TEST(PositionMark_WayArrowOnlyNavigating)
{
  // Off a route the dot with its glow and beam, moving too; navigating the small arrow while moving.
  TEST(!ShowsWayArrow(false, false), ());
  TEST(!ShowsWayArrow(true, false), ());
  TEST(!ShowsWayArrow(false, true), ());
  TEST(ShowsWayArrow(true, true), ());
}

UNIT_TEST(PositionMark_StoppedWithoutPositions)
{
  // Each position: only a GPS falling silent tells a stop.
  TEST_EQUAL(GetStoppedAfterSeconds(0), kMinStoppedAfterSeconds, ());
  // A position each 5, 10 or 20 m: longer than a walk, even a slow one, takes to pass the filter.
  for (double const filter : {5.0, 10.0, 20.0})
  {
    TEST_GREATER(GetStoppedAfterSeconds(filter), filter / kMovingSpeed, (filter));
    TEST_GREATER_OR_EQUAL(GetStoppedAfterSeconds(filter), filter / kStoppedSpeed, (filter));
  }
  TEST_LESS(GetStoppedAfterSeconds(5), 15, ("Not long after a stop while guiding"));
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
