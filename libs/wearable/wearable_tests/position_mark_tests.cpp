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
