#include "wearable/track_hints.hpp"

#include "routing/route.hpp"

#include "indexer/scales.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"
#include "geometry/rect2d.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <limits>

namespace wearable
{
namespace
{
// The window TrackRouter measures a bend in: another way leaving within it is what the hint may be for.
double constexpr kForkMeters = 20;
// Before and after the bend the line is compared with the way as far as this: nearer, a line that leaves the way is not
// told from one beside it (at 30 m twice as many were missed along the trails of Carinthia).
double constexpr kArmMeters = 50;
double constexpr kArmStepMeters = 10;
// A recorded track lies this far beside its way. By the same trails with a GPS's error of 5 m added: with 10 m twice as
// many plain bends are left, with 20 m twice as many places where the line leaves the way are not told.
double constexpr kBesideMeters = 15;
// The ways are needed up to the ends of these arms.
double constexpr kReadMeters = kArmMeters + kBesideMeters;
// The ways are read at once for the bends within a square of this side: looking into the map takes most of the time.
double constexpr kAreaMeters = 500;

using Line = std::vector<m2::PointD>;

double GetLength(Line const & line)
{
  double length = 0;
  for (size_t i = 1; i < line.size(); ++i)
    length += line[i - 1].Length(line[i]);
  return length;
}

m2::PointD GetPointAt(Line const & line, double distance)
{
  for (size_t i = 1; i < line.size(); ++i)
  {
    double const length = line[i - 1].Length(line[i]);
    if (length > 0 && distance <= length)
      return line[i - 1] + (line[i] - line[i - 1]) * (distance / length);
    distance -= length;
  }
  return line.back();
}

double GetDistance(Line const & line, m2::PointD const & point)
{
  double nearest = std::numeric_limits<double>::max();
  for (size_t i = 1; i < line.size(); ++i)
  {
    auto const closest = m2::ParametrizedSegment<m2::PointD>(line[i - 1], line[i]).ClosestPointTo(point);
    nearest = std::min(nearest, closest.Length(point));
  }
  return nearest;
}

// Of the line from its point, forward or back.
Line GetLineArm(Line const & line, size_t from, bool isForward, double length)
{
  Line arm = {line[from]};
  for (size_t i = from; length > 0 && (isForward ? i + 1 < line.size() : i > 0);)
  {
    i = isForward ? i + 1 : i - 1;
    length -= arm.back().Length(line[i]);
    arm.push_back(line[i]);
  }
  return arm;
}

// Of the way from a point on its segment towards `to`, on over the ends of the map's ways up to a fork.
Line GetWayArm(std::vector<WayNode> const & nodes, m2::PointD const & from, m2::PointD previous, m2::PointD to,
               double length)
{
  Line arm = {from};
  while (true)
  {
    length -= arm.back().Length(to);
    arm.push_back(to);
    if (length <= 0)
      return arm;
    auto const node = std::ranges::find_if(nodes, [&](WayNode const & n) { return IsSameNode(n.m_point, to); });
    if (node == nodes.end() || node->m_next.size() != 2)
      return arm;
    auto const next = node->m_next[IsSameNode(node->m_next[0], previous) ? 1 : 0];
    previous = to;
    to = next;
  }
}

// In meters of the map, `meter` of its units each.
bool IsAlong(Line const & line, Line const & way, double meter)
{
  double const lineLength = GetLength(line);
  // The way ends before the line does.
  if (GetLength(way) < std::min(kForkMeters * meter, lineLength))
    return false;
  double const compared = std::min({lineLength, GetLength(way), kArmMeters * meter});
  for (double distance = 0; distance < compared; distance += kArmStepMeters * meter)
    if (GetDistance(way, GetPointAt(line, distance)) > kBesideMeters * meter)
      return false;
  return GetDistance(way, GetPointAt(line, compared)) <= kBesideMeters * meter;
}

bool IsHint(routing::turns::TurnItem const & turn)
{
  using routing::turns::CarDirection, routing::turns::PedestrianDirection;
  return (turn.m_turn != CarDirection::None && turn.m_turn != CarDirection::ReachedYourDestination) ||
         (turn.m_pedestrianTurn != PedestrianDirection::None &&
          turn.m_pedestrianTurn != PedestrianDirection::ReachedYourDestination);
}
}  // namespace

bool IsPlainBend(std::vector<PickWay> const & ways, std::vector<m2::PointD> const & line, size_t bend)
{
  auto const & point = line[bend];
  double const meter = mercator::RectByCenterXYAndSizeInMeters(point, 1).SizeX() / 2;
  auto const nodes = GetWayNodes(ways, point, kReadMeters * meter);
  if (std::ranges::any_of(nodes, [&](WayNode const & node)
  { return node.m_next.size() > 2 && node.m_point.Length(point) <= kForkMeters * meter; }))
    return false;

  auto const before = GetLineArm(line, bend, false /* isForward */, kArmMeters * meter);
  auto const after = GetLineArm(line, bend, true /* isForward */, kArmMeters * meter);
  for (auto const & way : ways)
  {
    for (size_t i = 1; i < way.m_points.size(); ++i)
    {
      auto const & a = way.m_points[i - 1];
      auto const & b = way.m_points[i];
      auto const start = m2::ParametrizedSegment<m2::PointD>(a, b).ClosestPointTo(point);
      if (start.Length(point) > kBesideMeters * meter)
        continue;
      // Each side of the line by its own side of the way: turned back, both are by the same one.
      auto const toA = GetWayArm(nodes, start, b, a, kReadMeters * meter);
      auto const toB = GetWayArm(nodes, start, a, b, kReadMeters * meter);
      if ((IsAlong(before, toA, meter) && IsAlong(after, toB, meter)) ||
          (IsAlong(before, toB, meter) && IsAlong(after, toA, meter)))
        return true;
    }
  }
  return false;
}

void RemovePlainBends(DataSource & dataSource, routing::Route & route)
{
  // Without the straight approach to the track, the first segment.
  auto const & points = route.GetPoly().GetPoints();
  ASSERT_GREATER(points.size(), 1, ());
  Line const track(points.begin() + 1, points.end());
  auto & segments = route.GetRouteSegments();
  ASSERT_EQUAL(segments.size(), track.size(), ());
  std::vector<size_t> hints;
  for (size_t i = 0; i < segments.size(); ++i)
    if (IsHint(segments[i].GetTurn()))
      hints.push_back(i);

  for (size_t begin = 0; begin < hints.size();)
  {
    m2::RectD area;
    size_t end = begin;
    for (; end < hints.size(); ++end)
    {
      auto const & bend = track[hints[end]];
      auto wider = area;
      wider.Add(mercator::RectByCenterXYAndSizeInMeters(bend, kReadMeters));
      auto const limit = mercator::RectByCenterXYAndSizeInMeters(bend, kAreaMeters / 2);
      if (end > begin && std::max(wider.SizeX(), wider.SizeY()) > limit.SizeX())
        break;
      area = wider;
    }
    auto const ways = ReadWays(dataSource, area, scales::GetUpperScale(), {});
    for (; begin < end; ++begin)
      if (IsPlainBend(ways, track, hints[begin]))
        segments[hints[begin]].ClearTurn();
  }
}
}  // namespace wearable
