#include "wearable/pick_point.hpp"

#include "wearable/map_labels.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/scales.hpp"

#include "platform/distance.hpp"
#include "platform/measurement_utils.hpp"

#include "coding/point_coding.hpp"

#include "geometry/mercator.hpp"
#include "geometry/rect2d.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>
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
double constexpr kRingRadius = 13;
double constexpr kBracketHalfSide = 13;
double constexpr kBracketArm = 7;
double constexpr kCrossInner = 5;
double constexpr kCrossOuter = 16;
double constexpr kPinRadius = 9;
// From the pin's tip to the middle of its head.
double constexpr kPinHeight = 22;
double constexpr kPinHoleRadius = 3.5;
double constexpr kPinLift = 9;

int constexpr kPickCirclePoints = 32;

std::vector<m2::PointD> MakeEllipse(m2::PointD const & center, double radiusX, double radiusY)
{
  std::vector<m2::PointD> points;
  points.reserve(kPickCirclePoints);
  for (int i = 0; i < kPickCirclePoints; ++i)
  {
    double const angle = 2 * std::numbers::pi * i / kPickCirclePoints;
    points.emplace_back(center.x + radiusX * std::cos(angle), center.y + radiusY * std::sin(angle));
  }
  return points;
}

std::vector<m2::PointD> MakeCircle(m2::PointD const & center, double radius)
{
  return MakeEllipse(center, radius, radius);
}

// Its tip at the point, the sides tangent to the head.
std::vector<m2::PointD> MakePin(m2::PointD const & tip)
{
  m2::PointD const head = tip - m2::PointD(0, kPinHeight);
  double const half = std::acos(kPinRadius / kPinHeight);
  double const down = std::numbers::pi / 2;
  std::vector<m2::PointD> points = {tip};
  for (int i = 0; i <= kPickCirclePoints; ++i)
  {
    double const angle = down + half + 2 * (std::numbers::pi - half) * i / kPickCirclePoints;
    points.emplace_back(head.x + kPinRadius * std::cos(angle), head.y + kPinRadius * std::sin(angle));
  }
  return points;
}

Look::Color WithOpacity(Look::Color color, double opacity)
{
  return (color & 0x00FFFFFF) | (static_cast<Look::Color>(std::lround(255 * opacity)) << 24);
}
}  // namespace

std::string DebugPrint(PickedPoint::Kind kind)
{
  switch (kind)
  {
  case PickedPoint::Kind::Point: return "Point";
  case PickedPoint::Kind::Place: return "Place";
  case PickedPoint::Kind::Junction: return "Junction";
  }
  UNREACHABLE();
}

std::string DebugPrint(PickMarkLook look)
{
  switch (look)
  {
  case PickMarkLook::Ring: return "Ring";
  case PickMarkLook::Pin: return "Pin";
  case PickMarkLook::Brackets: return "Brackets";
  case PickMarkLook::Crosshair: return "Crosshair";
  case PickMarkLook::Count: return "Count";
  }
  UNREACHABLE();
}

std::optional<PickJunction> GetNearestJunction(std::vector<PickWay> const & ways, m2::PointD const & point,
                                               double radius)
{
  struct Node
  {
    m2::PointD m_point;
    // The next points of the ways from here, each once: a road at the border is in both maps.
    std::vector<m2::PointD> m_next;
    std::vector<std::string> m_names;
  };
  auto const isSame = [](m2::PointD const & l, m2::PointD const & r) { return l.EqualDxDy(r, kMwmPointAccuracy); };

  std::vector<Node> nodes;
  for (auto const & way : ways)
  {
    auto const & line = way.m_points;
    for (size_t i = 0; i < line.size(); ++i)
    {
      if (line[i].Length(point) > radius)
        continue;
      auto node = std::ranges::find_if(nodes, [&](Node const & n) { return isSame(n.m_point, line[i]); });
      if (node == nodes.end())
        node = nodes.insert(nodes.end(), {line[i], {}, {}});
      auto const addNext = [&](m2::PointD const & next)
      {
        if (!isSame(next, node->m_point) &&
            std::ranges::none_of(node->m_next, [&](m2::PointD const & p) { return isSame(p, next); }))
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

  std::erase_if(nodes, [](Node const & node) { return node.m_next.size() < 3; });
  auto const nearest =
      std::ranges::min_element(nodes, {}, [&](Node const & node) { return node.m_point.SquaredLength(point); });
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
  std::vector<PickWay> ways;
  dataSource.ForEachInRect(
      [&](FeatureType & feature)
  {
    if (feature.GetGeomType() != feature::GeomType::Line || !IsNamedWay(feature::TypesHolder(feature)))
      return;
    PickWay way;
    feature.ForEachPoint([&](m2::PointD const & p) { way.m_points.push_back(p); }, FeatureType::BEST_GEOMETRY);
    way.m_name = GetWayName(feature, lang);
    ways.push_back(std::move(way));
  }, m2::RectD(point.x - radius, point.y - radius, point.x + radius, point.y + radius),
      std::min(static_cast<int>(std::lround(zoom)), scales::GetUpperScale()));
  return GetNearestJunction(ways, point, radius);
}

std::string GetPickDetail(PickedPoint const & picked, std::optional<m2::PointD> const & position)
{
  if (position)
    return platform::Distance::CreateFormatted(mercator::DistanceOnEarth(*position, picked.m_point)).ToString();
  ms::LatLon const latLon = mercator::ToLatLon(picked.m_point);
  return measurement_utils::FormatLatLon(latLon.m_lat, latLon.m_lon, true /* withComma */, 5);
}

std::vector<PickMarkPart> GetPickMark(PickMarkLook look, View view, double lift, bool hasTarget)
{
  Look const & colors = GetLook(view);
  // Dark lines on the light map, light ones on the others, each with an edge of the opposite.
  bool const isLight = view == View::Light;
  auto const edge = isLight ? colors.m_capsule : colors.m_panel;
  auto const ink = hasTarget ? colors.m_accent : isLight ? colors.m_capsuleText : colors.m_primaryText;

  std::vector<PickMarkPart> parts;
  // The edges go first, under all the lines.
  auto const addLines = [&](std::vector<std::vector<m2::PointD>> const & lines, bool isClosed)
  {
    for (bool const isEdge : {true, false})
      for (auto const & line : lines)
        parts.push_back(
            {line, isClosed, isEdge ? kPickLineWidth + 2 * kPickHaloWidth : kPickLineWidth, isEdge ? edge : ink});
  };
  auto const addDot = [&]
  {
    parts.push_back({MakeCircle({0, 0}, kPickDotRadius + kPickHaloWidth), true, 0, edge});
    parts.push_back({MakeCircle({0, 0}, kPickDotRadius), true, 0, ink});
  };

  switch (look)
  {
  case PickMarkLook::Ring:
    addLines({MakeCircle({0, 0}, kRingRadius)}, true);
    addDot();
    break;
  case PickMarkLook::Pin:
  {
    // The shadow stays on the point, the higher the pin the wider and the fainter.
    parts.push_back(
        {MakeEllipse({0, 0}, 4 + 3 * lift, 1.8 + 1.2 * lift), true, 0, WithOpacity(colors.m_panel, 0.55 - 0.2 * lift)});
    if (lift > 0)
    {
      // The point itself, seen under the raised tip.
      parts.push_back({MakeCircle({0, 0}, kPickDotRadius + kPickHaloWidth), true, 0, WithOpacity(edge, lift)});
      parts.push_back({MakeCircle({0, 0}, kPickDotRadius), true, 0, WithOpacity(ink, lift)});
    }
    m2::PointD const tip(0, -kPinLift * lift);
    auto const pin = MakePin(tip);
    parts.push_back({pin, true, 2 * kPickHaloWidth, edge});
    parts.push_back({pin, true, 0, hasTarget ? colors.m_accent : colors.m_danger});
    parts.push_back({MakeCircle(tip - m2::PointD(0, kPinHeight), kPinHoleRadius), true, 0, edge});
    break;
  }
  case PickMarkLook::Brackets:
  {
    std::vector<std::vector<m2::PointD>> corners;
    for (double const x : {-1.0, 1.0})
    {
      for (double const y : {-1.0, 1.0})
      {
        double constexpr kSide = kBracketHalfSide;
        double constexpr kInner = kBracketHalfSide - kBracketArm;
        corners.push_back({{x * kInner, y * kSide}, {x * kSide, y * kSide}, {x * kSide, y * kInner}});
      }
    }
    addLines(corners, false);
    addDot();
    break;
  }
  case PickMarkLook::Crosshair:
    addLines({{{0, -kCrossOuter}, {0, -kCrossInner}},
              {{0, kCrossInner}, {0, kCrossOuter}},
              {{-kCrossOuter, 0}, {-kCrossInner, 0}},
              {{kCrossInner, 0}, {kCrossOuter, 0}}},
             false);
    break;
  case PickMarkLook::Count: UNREACHABLE();
  }
  return parts;
}
}  // namespace wearable
