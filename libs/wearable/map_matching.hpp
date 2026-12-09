#pragma once

#include "wearable/route_composition.hpp"

#include "indexer/feature_decl.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <functional>
#include <optional>
#include <vector>

class DataSource;

namespace wearable
{
// Which roads a recorded track went along, by a hidden Markov model as Valhalla's Meili (after Newson and
// Krumm, 2009): each point may be on any road near it, likelier the nearer, and the road changes as little
// as the way between the points allows. Lighter than Meili for a watch: no routing between the candidates,
// a change of road costs a fixed penalty instead.
namespace map_matching
{
// Meili's defaults for walking: the GPS noise (sigma_z), how much the way along a road may differ from the
// straight way between the points (beta), how far a road may be, and the points kept no closer than this.
double constexpr kSigmaMeters = 4.07;
double constexpr kBeta = 3;
double constexpr kSearchRadiusMeters = 50;
double constexpr kMinStepMeters = 10;
// The cost of changing the road between two points, against the emission costs (half the squared
// distance in sigmas) and the way's difference over beta; our choice, in place of Meili's routing and its
// walking turn penalty.
double constexpr kChangeCost = 5;
// The most candidate roads kept for a point, the nearest.
size_t constexpr kMaxCandidates = 8;

// A road near the track: its feature and its line in mercator.
struct Road
{
  FeatureID m_id;
  std::vector<m2::PointD> m_points;
};

// Calls the function for each road within the rect.
using RoadsInRect = std::function<void(m2::RectD const & rect, std::function<void(Road const &)> const & fn)>;

// A piece of the track between two kept points and the road it went along; none off the roads. Its length
// is the road's own between the points' places on it, or the straight way off and between the roads.
struct Piece
{
  std::optional<FeatureID> m_road;
  double m_meters = 0;
};

// The track's pieces in order; empty for fewer than two points. `track` in mercator.
std::vector<Piece> MatchTrack(std::vector<m2::PointD> const & track, RoadsInRect const & roads);
}  // namespace map_matching

// The surfaces and kinds of ways a recorded track went along, read from the maps' roads, as
// GetRouteComposition tells them for a route: off the roads it is Other and paved.
RouteComposition GetTrackComposition(std::vector<m2::PointD> const & track, DataSource const & dataSource);
}  // namespace wearable
