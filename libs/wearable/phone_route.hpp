#pragma once

#include "routing/router.hpp"
#include "routing/vehicle_mask.hpp"

#include <optional>

namespace wearable
{
namespace phone_route
{
// The way of travel a watch takes a phone's route of this router as, or none: the phones send, and the watches
// accept, only routes on foot and by bicycle (C10). The phones do not link this library and keep a one-line mirror
// of it, pinned by their tests to the same routing::RouterType numbers (WearRouter.isForWatch on Android,
// WatchRouterType.isForWatch on the iPhone).
std::optional<routing::VehicleType> GetWatchVehicle(routing::RouterType router);
}  // namespace phone_route
}  // namespace wearable
