#pragma once

#include "wearable/pick_point.hpp"

#include "geometry/point2d.hpp"

#include <cstddef>
#include <vector>

class DataSource;

namespace routing
{
class Route;
}  // namespace routing

namespace wearable
{
// The turn hints along a track or a trail. routing::TrackRouter knows no map and gives one at each bend of the line;
// a hint is worth a tap only where the user may go wrong.

// Whether the line goes round the bend by the only way there: along one way before it and after it, nothing else
// leaving near. Not where the line leaves the ways or joins them, turns back along one, or no way is known.
bool IsPlainBend(std::vector<PickWay> const & ways, std::vector<m2::PointD> const & line, size_t bend);

// Takes the hints at the plain bends off a route along a track.
void RemovePlainBends(DataSource & dataSource, routing::Route & route);
}  // namespace wearable
