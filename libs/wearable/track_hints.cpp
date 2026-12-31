#include "wearable/track_hints.hpp"

#include "routing/route.hpp"
#include "routing/turns.hpp"
#include "routing/turns_generator_utils.hpp"

#include "indexer/scales.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"
#include "geometry/rect2d.hpp"

#include "base/assert.hpp"
#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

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

// A fork is told from this angle of the line on: at a lesser one the line goes as straight on as the other way.
double constexpr kMinForkAngle = 20;
// The other way is straighter by this much.
double constexpr kStraighterAngle = 10;
// The line lies on the way: a track simplified to 1 m does.
double constexpr kOnLineMeters = 3;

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

double GetMeter(m2::PointD const & point)
{
  return mercator::RectByCenterXYAndSizeInMeters(point, 1).SizeX() / 2;
}

// In degrees, to the right above 0, as TrackRouter's.
double GetAngle(m2::PointD const & point, m2::PointD const & from, m2::PointD const & to)
{
  return math::RadToDeg(routing::turns::PiMinusTwoVectorsAngle(point, from, to));
}

// None at the ends of the line.
std::optional<double> GetLineAngle(Line const & line, size_t point)
{
  double const length = kForkMeters * GetMeter(line[point]);
  auto const before = GetLineArm(line, point, false /* isForward */, length);
  auto const after = GetLineArm(line, point, true /* isForward */, length);
  if (GetLength(before) < length || GetLength(after) < length)
    return {};
  return GetAngle(line[point], GetPointAt(before, length), GetPointAt(after, length));
}

// Of the way between two points next to each other.
uint8_t GetRank(std::vector<PickWay> const & ways, m2::PointD const & a, m2::PointD const & b)
{
  uint8_t rank = 0;
  for (auto const & way : ways)
  {
    for (size_t i = 1; i < way.m_points.size(); ++i)
    {
      auto const & l = way.m_points[i - 1];
      auto const & r = way.m_points[i];
      if ((IsSameNode(l, a) && IsSameNode(r, b)) || (IsSameNode(l, b) && IsSameNode(r, a)))
        rank = std::max(rank, way.m_rank);
    }
  }
  return rank;
}

bool IsHint(routing::turns::TurnItem const & turn)
{
  using routing::turns::CarDirection, routing::turns::PedestrianDirection;
  return (turn.m_turn != CarDirection::None && turn.m_turn != CarDirection::ReachedYourDestination) ||
         (turn.m_pedestrianTurn != PedestrianDirection::None &&
          turn.m_pedestrianTurn != PedestrianDirection::ReachedYourDestination);
}
void SetHint(routing::RouteSegment & segment, double angle, bool isOnFoot)
{
  auto turn = segment.GetTurn();
  if (isOnFoot)
    turn.m_pedestrianTurn = routing::turns::IntermediateDirectionPedestrian(angle);
  else
    turn.m_turn = routing::turns::IntermediateDirection(angle);
  routing::RouteSegment told(segment.GetSegment(), turn, segment.GetJunction(), segment.GetRoadNameInfo());
  told.SetDistancesAndTime(segment.GetDistFromBeginningMeters(), segment.GetDistFromBeginningMerc(),
                           segment.GetTimeFromBeginningSec());
  segment = std::move(told);
}
}  // namespace

bool IsPlainBend(std::vector<PickWay> const & ways, std::vector<m2::PointD> const & line, size_t bend)
{
  auto const & point = line[bend];
  double const meter = GetMeter(point);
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

std::optional<double> GetForkAngle(std::vector<PickWay> const & ways, std::vector<m2::PointD> const & line,
                                   size_t point)
{
  auto const own = GetLineAngle(line, point);
  if (!own || std::fabs(*own) < kMinForkAngle)
    return {};
  double const meter = GetMeter(line[point]);
  auto const nodes = GetWayNodes(ways, line[point], kForkMeters * meter);
  auto const fork = std::ranges::find_if(nodes, [&](WayNode const & node)
  { return node.m_next.size() > 2 && node.m_point.Length(line[point]) <= kOnLineMeters * meter; });
  if (fork == nodes.end())
    return {};

  auto const before = GetLineArm(line, point, false /* isForward */, kForkMeters * meter);
  auto const after = GetLineArm(line, point, true /* isForward */, kForkMeters * meter);
  auto const from = GetPointAt(before, kForkMeters * meter);
  std::optional<uint8_t> beforeRank, afterRank;
  // Of the ways the line does not go by: the angle and the rank.
  std::vector<std::pair<double, uint8_t>> others;
  for (auto const & next : fork->m_next)
  {
    auto const arm = GetWayArm(nodes, fork->m_point, fork->m_point, next, kForkMeters * meter);
    auto const near = GetPointAt(arm, kForkMeters / 2 * meter);
    auto const rank = GetRank(ways, fork->m_point, next);
    if (GetDistance(before, near) <= kOnLineMeters * meter)
      beforeRank = rank;
    else if (GetDistance(after, near) <= kOnLineMeters * meter)
      afterRank = rank;
    else
      others.emplace_back(GetAngle(fork->m_point, from, GetPointAt(arm, kForkMeters * meter)), rank);
  }
  if (!beforeRank || !afterRank)
    return {};
  // A driveway or a field track off the road the line goes on by is no question.
  uint8_t const rank = std::min(*beforeRank, *afterRank);
  if (std::ranges::none_of(others, [&](auto const & other)
  { return other.second >= rank && std::fabs(other.first) + kStraighterAngle <= std::fabs(*own); }))
    return {};
  return own;
}

void UpdateTrackHints(DataSource & dataSource, routing::Route & route)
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

  // The points to look at in the map: the hints, and the lesser bends clear of them.
  auto const isNear = [&](size_t l, size_t r)
  {
    return std::fabs(segments[l].GetDistFromBeginningMeters() - segments[r].GetDistFromBeginningMeters()) < kForkMeters;
  };
  std::vector<std::pair<size_t, bool /* isHint */>> bends;
  for (size_t i = 0, next = 0; i < segments.size(); ++i)
  {
    if (next < hints.size() && hints[next] == i)
    {
      bends.emplace_back(i, true);
      ++next;
      continue;
    }
    if ((next > 0 && isNear(hints[next - 1], i)) || (next < hints.size() && isNear(i, hints[next])))
      continue;
    if (auto const angle = GetLineAngle(track, i); angle && std::fabs(*angle) >= kMinForkAngle)
      bends.emplace_back(i, false);
  }

  bool const isOnFoot = segments.back().GetTurn().m_pedestrianTurn != routing::turns::PedestrianDirection::None;
  std::optional<size_t> lastFork;
  for (size_t begin = 0; begin < bends.size();)
  {
    m2::RectD area;
    size_t end = begin;
    for (; end < bends.size(); ++end)
    {
      auto const & bend = track[bends[end].first];
      auto wider = area;
      wider.Add(mercator::RectByCenterXYAndSizeInMeters(bend, kReadMeters));
      auto const limit = mercator::RectByCenterXYAndSizeInMeters(bend, kAreaMeters / 2);
      if (end > begin && std::max(wider.SizeX(), wider.SizeY()) > limit.SizeX())
        break;
      area = wider;
    }
    auto const ways = ReadWays(dataSource, area, scales::GetUpperScale(), {});
    for (; begin < end; ++begin)
    {
      auto const [i, isHint] = bends[begin];
      if (isHint)
      {
        if (IsPlainBend(ways, track, i))
          segments[i].ClearTurn();
        continue;
      }
      if (lastFork && isNear(*lastFork, i))
        continue;
      if (auto const angle = GetForkAngle(ways, track, i))
      {
        SetHint(segments[i], *angle, isOnFoot);
        lastFork = i;
      }
    }
  }
}
}  // namespace wearable
