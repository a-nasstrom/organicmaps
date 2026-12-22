#include "wearable/phone_route.hpp"

#include "wearable/workout_route.hpp"

#include "geometry/distance_on_sphere.hpp"

#include <algorithm>

namespace wearable
{
namespace phone_route
{
std::optional<routing::VehicleType> GetWatchVehicle(routing::RouterType router)
{
  switch (router)
  {
  case routing::RouterType::Pedestrian: return routing::VehicleType::Pedestrian;
  case routing::RouterType::Bicycle: return routing::VehicleType::Bicycle;
  // The ruler is a measuring tool of the phone, not a route to follow: not sent (the owner's decision).
  case routing::RouterType::Ruler:
  case routing::RouterType::Vehicle:
  case routing::RouterType::Transit:
  case routing::RouterType::Count: return {};
  }
  return {};
}

std::vector<ms::LatLon> GetHandOverLine(std::vector<ms::LatLon> const & line, double metersLeft,
                                        ms::LatLon const & user)
{
  double passed = 0;
  if (metersLeft >= 0)
  {
    double length = 0;
    for (size_t i = 1; i < line.size(); ++i)
      length += ms::DistanceOnEarth(line[i - 1], line[i]);
    passed = std::max(length - metersLeft, 0.0);
  }
  return GetResumeLine(line, passed, user);
}
}  // namespace phone_route
}  // namespace wearable
