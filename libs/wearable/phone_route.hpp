#pragma once

#include "routing/router.hpp"
#include "routing/vehicle_mask.hpp"

#include "geometry/latlon.hpp"

#include <optional>
#include <vector>

namespace wearable
{
namespace phone_route
{
// The way of travel a watch takes a phone's route of this router as, or none: the phones send, and the watches
// accept, only routes on foot and by bicycle (C10). The phones do not link this library and keep a one-line mirror
// of it, pinned by their tests to the same routing::RouterType numbers (WearRouter.isForWatch on Android,
// WatchRouterType.isForWatch on the iPhone).
std::optional<routing::VehicleType> GetWatchVehicle(routing::RouterType router);

// The phone's route the watch takes over, followed from the watch or gone on with on the watch's own GPS when the
// phone is lost: the rest of it forward from the user's point on it, entered there with no approach to a start behind,
// started at once (review 5, P1-4). The point is searched forward from what the phone had left of the route when that
// is known (`metersLeft`, negative when not), else from the route's start, the first point near the user
// (GetResumeIndex): a loop or an out-and-back is taken on its way out, never reversed.
std::vector<ms::LatLon> GetHandOverLine(std::vector<ms::LatLon> const & line, double metersLeft,
                                        ms::LatLon const & user);
}  // namespace phone_route
}  // namespace wearable
