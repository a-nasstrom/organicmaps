#include "wearable/phone_route.hpp"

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
  // The ruler is left out until the owner decides whether the phone's ruler may be sent to a watch.
  case routing::RouterType::Ruler:
  case routing::RouterType::Vehicle:
  case routing::RouterType::Transit:
  case routing::RouterType::Count: return {};
  }
  return {};
}
}  // namespace phone_route
}  // namespace wearable
