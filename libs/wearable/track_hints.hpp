#pragma once

#include "wearable/pick_point.hpp"

#include "geometry/point2d.hpp"

#include <cstddef>
#include <optional>
#include <vector>

class DataSource;

namespace routing
{
class Route;
}  // namespace routing

namespace wearable
{
// The turn hints along a track or a trail. routing::TrackRouter knows no map and gives one at each bend of the line;
// a hint is worth a tap only where the user may go wrong, by a lesser angle too.

// Whether the line goes round the bend by the only way there: along one way before it and after it, nothing else
// leaving near. Not where the line leaves the ways or joins them, turns back along one, or no way is known.
bool IsPlainBend(std::vector<PickWay> const & ways, std::vector<m2::PointD> const & line, size_t bend);

// The line's angle at its point, in degrees, to the right above 0, when that is a fork where another way as important
// leads straighter on: who goes on by themself goes wrong. Only of a line that lies on the ways: the noise of a
// recorded one would make forks of its own.
std::optional<double> GetForkAngle(std::vector<PickWay> const & ways, std::vector<m2::PointD> const & line,
                                   size_t point);

// Takes the hints at the plain bends off a route along a track and adds those at the forks.
void UpdateTrackHints(DataSource & dataSource, routing::Route & route);
}  // namespace wearable
