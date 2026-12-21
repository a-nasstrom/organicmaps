#include "wearable/map_matching.hpp"

#include "indexer/classificator.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/scales.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <span>
#include <string>

namespace wearable
{
namespace map_matching
{
namespace
{
// A point on a road: the road among the point's roads, how far the point is and how far along the road.
struct Candidate
{
  size_t m_road = 0;
  double m_distanceMeters = 0;
  double m_alongMeters = 0;
  // The point's place on the road.
  m2::PointD m_projection;
};

double EmissionCost(double distanceMeters)
{
  double const sigmas = distanceMeters / kSigmaMeters;
  return 0.5 * sigmas * sigmas;
}

// Off the roads: as a road at the edge of the search.
double const kOffRoadCost = EmissionCost(kSearchRadiusMeters);

// The nearest point of the road to the point, with the way along the road to it.
Candidate Project(Road const & road, m2::PointD const & point)
{
  Candidate best;
  best.m_distanceMeters = std::numeric_limits<double>::max();
  double along = 0;
  for (size_t i = 1; i < road.m_points.size(); ++i)
  {
    m2::PointD const & from = road.m_points[i - 1];
    m2::PointD const & to = road.m_points[i];
    m2::PointD const projection = m2::ParametrizedSegment<m2::PointD>(from, to).ClosestPointTo(point);
    double const distance = mercator::DistanceOnEarth(point, projection);
    if (distance < best.m_distanceMeters)
    {
      best.m_distanceMeters = distance;
      best.m_alongMeters = along + mercator::DistanceOnEarth(from, projection);
      best.m_projection = projection;
    }
    along += mercator::DistanceOnEarth(from, to);
  }
  return best;
}

// A stretch of the track with no jump in it.
std::vector<Piece> MatchStretch(std::span<m2::PointD const> track, RoadsInRect const & roadsInRect)
{
  // Closer points tell nothing more and cost as much.
  std::vector<m2::PointD> points;
  for (auto const & point : track)
    if (points.empty() || mercator::DistanceOnEarth(points.back(), point) >= kMinStepMeters)
      points.push_back(point);
  if (points.size() < 2 && track.size() >= 2)
    points.push_back(track.back());
  if (points.size() < 2)
    return {};

  // The roads by their features, each read once; a point's candidates refer to them by index.
  std::vector<FeatureID> roadIds;
  std::map<FeatureID, size_t> roadIndex;
  std::vector<std::vector<Candidate>> candidates(points.size());
  for (size_t i = 0; i < points.size(); ++i)
  {
    m2::RectD const rect = mercator::RectByCenterXYAndSizeInMeters(points[i], kSearchRadiusMeters);
    roadsInRect(rect, [&](Road const & road)
    {
      if (road.m_points.size() < 2)
        return;
      Candidate candidate = Project(road, points[i]);
      if (candidate.m_distanceMeters > kSearchRadiusMeters)
        return;
      auto const [it, isNew] = roadIndex.emplace(road.m_id, roadIds.size());
      if (isNew)
        roadIds.push_back(road.m_id);
      candidate.m_road = it->second;
      // A road crossed by several of its lines, as a loop, is kept at its nearest one.
      auto same = std::find_if(candidates[i].begin(), candidates[i].end(),
                               [&](Candidate const & c) { return c.m_road == candidate.m_road; });
      if (same == candidates[i].end())
        candidates[i].push_back(candidate);
      else if (candidate.m_distanceMeters < same->m_distanceMeters)
        *same = candidate;
    });
    std::sort(candidates[i].begin(), candidates[i].end(),
              [](Candidate const & a, Candidate const & b) { return a.m_distanceMeters < b.m_distanceMeters; });
    if (candidates[i].size() > kMaxCandidates)
      candidates[i].resize(kMaxCandidates);
  }

  // Viterbi: the cheapest sequence of states, the candidates of each point and, last, off the roads.
  auto const stateCount = [&](size_t i) { return candidates[i].size() + 1; };
  std::vector<std::vector<double>> cost(points.size());
  std::vector<std::vector<size_t>> previous(points.size());
  auto const emission = [&](size_t i, size_t s)
  { return s < candidates[i].size() ? EmissionCost(candidates[i][s].m_distanceMeters) : kOffRoadCost; };
  cost[0].resize(stateCount(0));
  for (size_t s = 0; s < stateCount(0); ++s)
    cost[0][s] = emission(0, s);
  for (size_t i = 1; i < points.size(); ++i)
  {
    double const straight = mercator::DistanceOnEarth(points[i - 1], points[i]);
    cost[i].assign(stateCount(i), std::numeric_limits<double>::max());
    previous[i].assign(stateCount(i), 0);
    for (size_t to = 0; to < stateCount(i); ++to)
    {
      for (size_t from = 0; from < stateCount(i - 1); ++from)
      {
        bool const fromRoad = from < candidates[i - 1].size();
        bool const toRoad = to < candidates[i].size();
        double transition = kChangeCost;
        if (fromRoad && toRoad && candidates[i - 1][from].m_road == candidates[i][to].m_road)
        {
          double const along = std::abs(candidates[i][to].m_alongMeters - candidates[i - 1][from].m_alongMeters);
          transition = std::abs(along - straight) / kBeta;
        }
        else if (!fromRoad && !toRoad)
        {
          transition = 0;
        }
        double const total = cost[i - 1][from] + transition;
        if (total < cost[i][to])
        {
          cost[i][to] = total;
          previous[i][to] = from;
        }
      }
      cost[i][to] += emission(i, to);
    }
  }

  std::vector<size_t> states(points.size());
  states.back() = static_cast<size_t>(std::min_element(cost.back().begin(), cost.back().end()) - cost.back().begin());
  for (size_t i = points.size() - 1; i > 0; --i)
    states[i - 1] = previous[i][states[i]];

  std::vector<Piece> pieces;
  pieces.reserve(points.size() - 1);
  for (size_t i = 0; i + 1 < points.size(); ++i)
  {
    Piece piece;
    piece.m_meters = mercator::DistanceOnEarth(points[i], points[i + 1]);
    // Between two roads the piece goes with the one it leaves.
    if (states[i] < candidates[i].size())
    {
      auto const & from = candidates[i][states[i]];
      piece.m_road = roadIds[from.m_road];
      if (states[i + 1] < candidates[i + 1].size())
      {
        // Between the points' places on the roads rather than the GPS's zigzag of noise; along the same road
        // its own way, unless the places jump to another bend of it, farther than the noise explains.
        auto const & to = candidates[i + 1][states[i + 1]];
        double const straight = mercator::DistanceOnEarth(from.m_projection, to.m_projection);
        double const along = std::abs(to.m_alongMeters - from.m_alongMeters);
        piece.m_meters = to.m_road == from.m_road && along <= piece.m_meters + 4 * kSigmaMeters ? along : straight;
      }
    }
    pieces.push_back(piece);
  }
  return pieces;
}
}  // namespace

std::vector<Piece> MatchTrack(std::vector<m2::PointD> const & track, RoadsInRect const & roadsInRect)
{
  // A step longer than this was not walked or ridden as a straight piece: a jump of the position the workout did not
  // count, or the GPS silent for minutes. The way before and after it are matched apart and the step is no piece, so
  // that the summary's road types and their lengths are of what was done (C0-5: 27 km for a 510 m walk).
  double constexpr kMaxStepMeters = 500;
  std::vector<Piece> pieces;
  size_t begin = 0;
  for (size_t i = 1; i <= track.size(); ++i)
  {
    if (i < track.size() && mercator::DistanceOnEarth(track[i - 1], track[i]) <= kMaxStepMeters)
      continue;
    auto stretch = MatchStretch(std::span(track).subspan(begin, i - begin), roadsInRect);
    pieces.insert(pieces.end(), stretch.begin(), stretch.end());
    begin = i;
  }
  return pieces;
}
}  // namespace map_matching

RouteComposition GetTrackComposition(std::vector<m2::PointD> const & track, DataSource const & dataSource)
{
  // The roads' lines and type names, each feature read once.
  struct RoadInfo
  {
    std::vector<m2::PointD> m_points;
    std::vector<std::string> m_types;
  };
  std::map<FeatureID, RoadInfo> roads;
  auto const & classificator = classif();
  map_matching::RoadsInRect const roadsInRect =
      [&](m2::RectD const & rect, std::function<void(map_matching::Road const &)> const & fn)
  {
    dataSource.ForEachInRect([&](FeatureType & feature)
    {
      if (feature.GetGeomType() != feature::GeomType::Line)
        return;
      auto it = roads.find(feature.GetID());
      if (it == roads.end())
      {
        RoadInfo info;
        bool isRoad = false;
        for (uint32_t const type : feature::TypesHolder(feature))
        {
          info.m_types.push_back(classificator.GetReadableObjectName(type));
          isRoad |= info.m_types.back().starts_with("highway-");
        }
        if (isRoad)
        {
          feature.ParseGeometry(FeatureType::BEST_GEOMETRY);
          feature.ForEachPoint([&](m2::PointD const & point) { info.m_points.push_back(point); },
                               FeatureType::BEST_GEOMETRY);
        }
        it = roads.emplace(feature.GetID(), std::move(info)).first;
      }
      if (!it->second.m_points.empty())
        fn({it->first, it->second.m_points});
    }, rect, scales::GetUpperScale());
  };

  RouteComposition composition;
  for (auto const & piece : map_matching::MatchTrack(track, roadsInRect))
  {
    auto surface = RouteComposition::Surface::PavedGood;
    auto way = RouteComposition::Way::Other;
    if (piece.m_road)
    {
      auto const & types = roads.at(*piece.m_road).m_types;
      surface = RouteComposition::GetSurface(types);
      way = RouteComposition::GetWay(types);
    }
    composition.m_surfaceMeters[static_cast<size_t>(surface)] += piece.m_meters;
    composition.m_wayMeters[static_cast<size_t>(way)] += piece.m_meters;
  }
  return composition;
}
}  // namespace wearable
