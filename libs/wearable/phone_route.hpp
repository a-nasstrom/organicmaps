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
// phone is lost, started at once (review 5, P1-4). Both watches follow it from its first point with the approach there
// (RouteBuilder::BuildTrackWithApproach), which is none for a user on the line. `metersLeft`: what the phone had left
// of it, negative when not known (the phone did not navigate it). On the line (within RouteBuilder::kApproachMeters of
// where it goes on): the rest of it forward from the user's point. The point is searched forward from what was left,
// else from the route's start, the first point near the user (GetResumeIndex): a loop or an out-and-back is taken on
// its way out, never reversed. Farther, what was left not known: the whole line, not begun yet. Known: from its point
// nearest to the user ahead of the progress, on the first of the ways about as near (kSameLegMeters), so that no turn
// of an out-and-back is cut.
std::vector<ms::LatLon> GetHandOverLine(std::vector<ms::LatLon> const & line, double metersLeft,
                                        ms::LatLon const & user);
}  // namespace phone_route
}  // namespace wearable
