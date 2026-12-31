#include "wearable/pick_point.hpp"

#include "wearable/map_labels.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/ftypes_matcher.hpp"
#include "indexer/scales.hpp"

#include "platform/distance.hpp"
#include "platform/measurement_utils.hpp"

#include "coding/point_coding.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"
#include "geometry/rect2d.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace wearable
{
namespace
{
// Of the names of a junction's ways, as many are told.
size_t constexpr kMaxJunctionNames = 2;

// The mark's sizes, in points: large enough to be seen around a finger's trace, with the point itself free.
double constexpr kPickLineWidth = 2;
double constexpr kPickHaloWidth = 1.5;
double constexpr kPickDotRadius = 2;
double constexpr kPickRingRadius = 13;
int constexpr kPickCirclePoints = 32;
}  // namespace

std::string DebugPrint(PickedPoint::Kind kind)
{
  switch (kind)
  {
  case PickedPoint::Kind::Point: return "Point";
  case PickedPoint::Kind::Place: return "Place";
  case PickedPoint::Kind::Junction: return "Junction";
  case PickedPoint::Kind::Stop: return "Stop";
  case PickedPoint::Kind::Direction: return "Direction";
  }
  UNREACHABLE();
}

bool MayRemoveStop(bool isRoutePlanned, bool isRouteFollowed, bool isAlongTrack)
{
  return (isRoutePlanned || isRouteFollowed) && !isAlongTrack;
}

std::optional<PickStop> GetNearestStop(std::vector<PickStop> const & stops, m2::PointD const & point, double radius)
{
  auto const nearest = std::ranges::min_element(stops, {}, [&](PickStop const & s) { return s.m_point.Length(point); });
  if (nearest == stops.end() || nearest->m_point.Length(point) > radius)
    return {};
  return *nearest;
}

size_t GetStopIndex(m2::PointD const & start, std::vector<m2::PointD> const & stops, m2::PointD const & finish,
                    m2::PointD const & stop)
{
  size_t best = 0;
  double least = std::numeric_limits<double>::max();
  for (size_t i = 0; i <= stops.size(); ++i)
  {
    auto const & from = i == 0 ? start : stops[i - 1];
    auto const & to = i == stops.size() ? finish : stops[i];
    double const added = mercator::DistanceOnEarth(from, stop) + mercator::DistanceOnEarth(stop, to) -
                         mercator::DistanceOnEarth(from, to);
    if (added < least)
    {
      least = added;
      best = i;
    }
  }
  return best;
}

std::string GetStopLetter(size_t index, bool isStartMarked)
{
  size_t constexpr kLetters = 26;
  size_t const point = index + (isStartMarked ? 1 : 0);
  return point < kLetters ? std::string(1, static_cast<char>('A' + point)) : std::to_string(point + 1);
}

bool IsSameNode(m2::PointD const & l, m2::PointD const & r)
{
  return l.EqualDxDy(r, kMwmPointAccuracy);
}

std::vector<WayNode> GetWayNodes(std::vector<PickWay> const & ways, m2::PointD const & point, double radius)
{
  std::vector<WayNode> nodes;
  for (auto const & way : ways)
  {
    auto const & line = way.m_points;
    for (size_t i = 0; i < line.size(); ++i)
    {
      if (line[i].Length(point) > radius)
        continue;
      auto node = std::ranges::find_if(nodes, [&](WayNode const & n) { return IsSameNode(n.m_point, line[i]); });
      if (node == nodes.end())
        node = nodes.insert(nodes.end(), {line[i], {}, {}});
      auto const addNext = [&](m2::PointD const & next)
      {
        if (!IsSameNode(next, node->m_point) &&
            std::ranges::none_of(node->m_next, [&](m2::PointD const & p) { return IsSameNode(p, next); }))
          node->m_next.push_back(next);
      };
      if (i > 0)
        addNext(line[i - 1]);
      if (i + 1 < line.size())
        addNext(line[i + 1]);
      if (!way.m_name.empty() && std::ranges::find(node->m_names, way.m_name) == node->m_names.end())
        node->m_names.push_back(way.m_name);
    }
  }
  return nodes;
}

std::vector<PickWay> ReadWays(DataSource & dataSource, m2::RectD const & rect, int scale, std::optional<int8_t> lang)
{
  std::vector<PickWay> ways;
  dataSource.ForEachInRect([&](FeatureType & feature)
  {
    feature::TypesHolder const types(feature);
    if (feature.GetGeomType() != feature::GeomType::Line || !IsNamedWay(types))
      return;
    PickWay way;
    for (uint32_t const type : types)
      way.m_rank = std::max<uint8_t>(way.m_rank, ftypes::IsWayChecker::Instance().GetSearchRank(type));
    feature.ForEachPoint([&](m2::PointD const & p) { way.m_points.push_back(p); }, FeatureType::BEST_GEOMETRY);
    if (lang)
      way.m_name = GetWayName(feature, *lang);
    ways.push_back(std::move(way));
  }, rect, scale);
  return ways;
}

std::optional<PickJunction> GetNearestJunction(std::vector<PickWay> const & ways, m2::PointD const & point,
                                               double radius)
{
  auto nodes = GetWayNodes(ways, point, radius);
  std::erase_if(nodes, [](WayNode const & node) { return node.m_next.size() < 3; });
  auto const nearest =
      std::ranges::min_element(nodes, {}, [&](WayNode const & node) { return node.m_point.SquaredLength(point); });
  if (nearest == nodes.end())
    return {};
  PickJunction junction{nearest->m_point, {}};
  for (size_t i = 0; i < std::min(nearest->m_names.size(), kMaxJunctionNames); ++i)
    junction.m_name += (i == 0 ? "" : " / ") + nearest->m_names[i];
  return junction;
}

std::optional<PickJunction> FindJunction(DataSource & dataSource, m2::PointD const & point, double radius, double zoom,
                                         int8_t lang)
{
  if (zoom < kPickJunctionMinZoom)
    return {};
  auto const ways =
      ReadWays(dataSource, m2::RectD(point.x - radius, point.y - radius, point.x + radius, point.y + radius),
               std::min(static_cast<int>(std::lround(zoom)), scales::GetUpperScale()), lang);
  return GetNearestJunction(ways, point, radius);
}

std::string FormatDistance(ms::LatLon const & from, ms::LatLon const & to)
{
  return platform::Distance::CreateFormatted(ms::DistanceOnEarth(from, to)).ToString();
}

std::string GetPickDetail(PickedPoint const & picked, std::optional<m2::PointD> const & position)
{
  ms::LatLon const latLon = mercator::ToLatLon(picked.m_point);
  if (position)
    return FormatDistance(mercator::ToLatLon(*position), latLon);
  return measurement_utils::FormatLatLon(latLon.m_lat, latLon.m_lon, true /* withComma */, 5);
}

PickMarkColors GetPickMarkColors(View view, bool hasTarget)
{
  Look const & colors = GetLook(view);
  // Dark on the light map, light on the others, with an edge of the opposite.
  bool const isLight = view == View::Light;
  return {.m_ink = hasTarget ? colors.m_accent
                 : isLight   ? colors.m_capsuleText
                             : colors.m_primaryText,
          .m_edge = isLight ? colors.m_capsule : colors.m_panel};
}

std::vector<m2::PointD> MakePickCircle(double radius)
{
  std::vector<m2::PointD> points;
  points.reserve(kPickCirclePoints);
  for (int i = 0; i < kPickCirclePoints; ++i)
  {
    double const angle = 2 * std::numbers::pi * i / kPickCirclePoints;
    points.emplace_back(radius * std::cos(angle), radius * std::sin(angle));
  }
  return points;
}

std::vector<PickMarkPart> GetPickMark(View view, bool hasTarget)
{
  auto const [ink, edge] = GetPickMarkColors(view, hasTarget);
  auto const ring = MakePickCircle(kPickRingRadius);
  return {{ring, kPickLineWidth + 2 * kPickHaloWidth, edge},
          {ring, kPickLineWidth, ink},
          {MakePickCircle(kPickDotRadius + kPickHaloWidth), 0, edge},
          {MakePickCircle(kPickDotRadius), 0, ink}};
}
}  // namespace wearable
