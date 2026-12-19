#include "wearable/position_mark.hpp"

#include <algorithm>
#include <cmath>

namespace wearable
{
bool IsMoving(double speed, bool wasMoving)
{
  return speed >= (wasMoving ? kStoppedSpeed : kMovingSpeed);
}

bool ShowsWayArrow(bool isMoving, bool isNavigating)
{
  return isMoving && isNavigating;
}

double GetStoppedAfterSeconds(double distanceFilterMeters)
{
  return std::max(kMinStoppedAfterSeconds, distanceFilterMeters / kStoppedSpeed);
}

double GetWayCourse(double course, double routeCourse)
{
  if (course < 0 || routeCourse < 0)
    return course;
  double const difference = std::abs(std::remainder(course - routeCourse, 360.0));
  return difference < 90 ? routeCourse : course;
}
}  // namespace wearable
