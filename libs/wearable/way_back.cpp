#include "wearable/way_back.hpp"

#include "wearable/route_builder.hpp"
#include "wearable/workout_route.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"
#include "geometry/rect2d.hpp"
#include "geometry/simplification.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace wearable
{
namespace
{
struct Point
{
  ms::LatLon m_position;
  double m_seconds = 0;
  // The way between this point and the one before it on the way back was not counted.
  bool m_isUncounted = false;
};

// Farther apart than an approach is straight, and not counted, or counted straight across a gap of the GPS.
bool IsBreak(Point const & from, Point const & to)
{
  return (to.m_isUncounted || std::abs(from.m_seconds - to.m_seconds) >= kGapSeconds) &&
         ms::DistanceOnEarth(from.m_position, to.m_position) > RouteBuilder::kApproachMeters;
}

// The way back passes its target within this, once this far away from it before.
double constexpr kPassMeters = 25;
double constexpr kAwayMeters = kMinBackMeters;
// The same path walked there and back: the GPS's errors of both times (a walker's corridor).
double constexpr kSamePathMeters = 20;
// For so long at least, in a straight line. The legs of a path's hairpins are as near and walked against each other
// too: longer than most of them. From the user on it is short, not to lead out again to where they just turned.
double constexpr kBothWaysMeters = 100;
double constexpr kBothWaysFromUserMeters = 25;

// The points in meters on a plane, near enough within a walk or a ride.
std::vector<m2::PointD> ToMeters(std::vector<Point> const & points)
{
  double const perMercator =
      std::cos(math::DegToRad(points.front().m_position.m_lat)) / mercator::MetersToMercator(1.0);
  auto const origin = mercator::FromLatLon(points.front().m_position);
  std::vector<m2::PointD> meters;
  meters.reserve(points.size());
  for (auto const & point : points)
    meters.push_back((mercator::FromLatLon(point.m_position) - origin) * perMercator);
  return meters;
}

double GetDistance(m2::PointD const & point, m2::PointD const & from, m2::PointD const & to)
{
  return point.Length(m2::ParametrizedSegment<m2::PointD>(from, to).ClosestPointTo(point));
}

// Where the GPS jumped to and came back from (WorkoutRouteFilter confirms a jump by its next positions) the user never
// was: left out, as if no position came meanwhile. Back when the two jumps undo each other, the way across could be
// walked, and it is short, or nearer than they went. One of the two may look like a way: an auto-pause ends with it.
// The first `pending` points come after a jump not confirmed yet: they stay only when it is the one back.
void DropJumps(std::vector<Point> & points, size_t pending, routing::VehicleType vehicle)
{
  // Between the positions around a jump at most, a walker's with the battery saving's filter of 20 m; longer, a ride
  // may be as fast.
  double constexpr kJumpSeconds = 30;
  double constexpr kAwaySeconds = 120;
  // What the user walked meanwhile is left of the two, less than this share of the longer.
  double constexpr kMaxRestShare = 0.5;
  struct Step
  {
    size_t m_to;
    m2::PointD m_way;
    bool m_isJump;
  };
  double const waySpeed = GetGapSpeedBounds(vehicle).m_max;
  auto const meters = ToMeters(points);
  auto const getSeconds = [&points](size_t from, size_t to)
  { return std::abs(points[from].m_seconds - points[to].m_seconds); };
  std::vector<Step> steps;
  for (size_t i = 1; i < points.size(); ++i)
  {
    auto const way = meters[i] - meters[i - 1];
    double const length = way.Length();
    double const seconds = getSeconds(i - 1, i);
    // After a stand, its positions not in the track, a jump is no fast step: the filter knew it, and did not count it.
    bool const isJump =
        points[i].m_isUncounted ? seconds < kAwaySeconds : seconds < kJumpSeconds && length > waySpeed * seconds;
    if (length > kSamePathMeters)
      steps.push_back({i, way, isJump});
  }
  auto const isThereAndBack = [&](Step const & away, Step const & back)
  {
    double const first = away.m_way.Length(), second = back.m_way.Length();
    double const seconds = getSeconds(away.m_to - 1, back.m_to);
    double const across = meters[away.m_to - 1].Length(meters[back.m_to]);
    return (away.m_isJump || back.m_isJump) &&
           (away.m_way + back.m_way).Length() < kMaxRestShare * std::max(first, second) &&
           across <= waySpeed * seconds &&
           (seconds <= kAwaySeconds || (away.m_isJump && back.m_isJump && across <= std::min(first, second)));
  };

  // After several jumps, what lies between a return and the next jump looks like one there and back too: the pairs that
  // leave the fewest jumps alone, then the shortest. From each step on, the jumps left alone and the seconds dropped.
  std::vector<std::pair<size_t, double>> costs(steps.size() + 1);
  std::vector<size_t> backs(steps.size());
  for (size_t i = steps.size(); i-- > 0;)
  {
    costs[i] = {costs[i + 1].first + (steps[i].m_isJump ? 1 : 0), costs[i + 1].second};
    for (size_t j = i + 1; j < steps.size(); ++j)
    {
      double const seconds = getSeconds(steps[i].m_to - 1, steps[j].m_to);
      if (seconds > kAwaySeconds && !steps[i].m_isJump)
        break;
      if (isThereAndBack(steps[i], steps[j]))
      {
        std::pair const cost(costs[j + 1].first, costs[j + 1].second + seconds);
        if (cost < costs[i])
        {
          costs[i] = cost;
          backs[i] = j;
        }
      }
      // Long away: to the next jump only.
      if (seconds > kAwaySeconds && steps[j].m_isJump)
        break;
    }
  }

  std::vector<Point> kept;
  size_t begin = 0;
  for (size_t i = 0; i < steps.size(); ++i)
  {
    if (backs[i] == 0)
      continue;
    size_t const away = steps[i].m_to;
    kept.insert(kept.end(), points.begin() + begin, points.begin() + away);
    if (away == pending)
      pending = 0;
    i = backs[i];
    begin = steps[i].m_to;
    points[begin].m_isUncounted = false;
  }
  kept.insert(kept.end(), points.begin() + begin, points.end());
  kept.erase(kept.begin(), kept.begin() + pending);
  points = std::move(kept);
}

// The way back ends at the target's first pass.
void EndAtTarget(std::vector<Point> & points, ms::LatLon const & target)
{
  bool isAway = false;
  std::optional<size_t> nearest;
  double nearestMeters = kPassMeters;
  for (size_t i = 0; i < points.size(); ++i)
  {
    double const meters = ms::DistanceOnEarth(points[i].m_position, target);
    isAway = isAway || meters > kAwayMeters;
    if (!isAway)
      continue;
    if (meters <= nearestMeters)
    {
      nearest = i;
      nearestMeters = meters;
    }
    else if (nearest)
    {
      break;
    }
  }
  if (!nearest || *nearest + 1 == points.size())
    return;
  points.resize(*nearest + 1);
  points.push_back({target, points.back().m_seconds, false /* m_isUncounted */});
}

// Whether the way back from `from` on is the path the user came by, from the way between `to` - 1 and `to` on: walked
// there, then back. Across a break of either walk too, straight: only the ends of a gap of the GPS or of a jump have to
// be on the other walk, as far apart along it.
bool IsWalkedBothWays(std::vector<m2::PointD> const & meters, size_t from, size_t to, double length)
{
  // How far along the earlier walk its next point near the later one may be: past a bend cut, a longer step.
  double constexpr kAheadMeters = 3 * kSamePathMeters;
  auto const isNear = [&](size_t at, size_t end)
  { return GetDistance(meters[at], meters[end - 1], meters[end]) <= kSamePathMeters; };
  if (!isNear(from, to))
    return false;
  for (size_t i = from + 1; i + 1 < to; ++i)
  {
    double ahead = 0;
    while (!isNear(i, to))
    {
      // Of the first one only the rest of it.
      double const step = meters[to].Length(meters[to - 1]);
      ahead += ahead > 0 ? step : std::min(step, meters[i - 1].Length(meters[to - 1]));
      if (ahead > kAheadMeters + meters[i].Length(meters[i - 1]) || --to <= i + 1)
        return false;
    }
    if (meters[i].Length(meters[from]) >= length)
      return true;
  }
  return false;
}

// What was walked there and back is not walked again: from its end on the way goes on where it began.
void DropBothWays(std::vector<Point> & points)
{
  auto const meters = ToMeters(points);
  // A day's track has tens of thousands of points: those far away are passed over by blocks.
  size_t constexpr kBlock = 64;
  std::vector<m2::RectD> blocks((points.size() + kBlock - 1) / kBlock);
  for (size_t i = 0; i < points.size(); ++i)
  {
    blocks[i / kBlock].Add(meters[i]);
    // With the way from the block before.
    if (i > 0)
      blocks[i / kBlock].Add(meters[i - 1]);
  }
  for (auto & block : blocks)
    block.Inflate(kSamePathMeters, kSamePathMeters);

  std::vector<Point> kept;
  double passed = 0;
  for (size_t i = 0; i < points.size(); ++i)
  {
    if (!kept.empty())
      passed += ms::DistanceOnEarth(kept.back().m_position, points[i].m_position);
    kept.push_back(points[i]);
    double const length = passed <= kSamePathMeters ? kBothWaysFromUserMeters : kBothWaysMeters;
    for (size_t to = points.size() - 1; to > i + 1; --to)
    {
      if (!blocks[to / kBlock].IsPointInside(meters[i]))
      {
        to -= to % kBlock;
        continue;
      }
      if (!IsWalkedBothWays(meters, i, to, length))
        continue;
      points[to].m_isUncounted = false;
      i = to - 1;
      break;
    }
  }
  points = std::move(kept);
}

void AppendSimplified(std::vector<Point> const & points, size_t begin, size_t end, std::vector<ms::LatLon> & line)
{
  if (end - begin == 1)
  {
    line.push_back(points[begin].m_position);
    return;
  }
  std::vector<m2::PointD> stretch;
  stretch.reserve(end - begin);
  for (size_t i = begin; i < end; ++i)
    stretch.push_back(mercator::FromLatLon(points[i].m_position));
  double const tolerance =
      mercator::MetersToMercator(kWayBackToleranceMeters) / std::cos(math::DegToRad(points[begin].m_position.m_lat));
  SimplifyDP(stretch.begin(), stretch.end(), math::Pow2(tolerance), m2::SquaredDistanceFromSegmentToPoint(),
             [&line](m2::PointD const & point) { line.push_back(mercator::ToLatLon(point)); });
}
}  // namespace

std::vector<BackChoice> GetBackChoices(WorkoutSession const & session, BackSetting setting)
{
  auto const & user = session.GetLastPosition();
  auto const & track = session.GetTrack();
  if (!user || track.empty())
    return {};
  auto const isFar = [&user](ms::LatLon const & place) { return ms::DistanceOnEarth(*user, place) > kMinBackMeters; };
  std::vector<int> targets;
  if (auto const & marks = session.GetMarks(); !marks.empty() && isFar(marks.back().m_position))
    targets.push_back(marks.back().m_number);
  if (isFar({track.front().m_lat, track.front().m_lon}))
    targets.push_back(0);
  std::vector<BackChoice> choices;
  for (auto const mode : {BackMode::Track, BackMode::Shortest})
  {
    if (setting != BackSetting::Ask && (mode == BackMode::Track) != (setting == BackSetting::Track))
      continue;
    for (int const target : targets)
      choices.push_back({target, mode});
  }
  return choices;
}

std::optional<WayBack> GetWayBack(WorkoutSession const & session, BackChoice const & choice)
{
  auto const & track = session.GetTrack();
  if (track.empty())
    return {};
  // The track's first point on the way back's end: the start, or the first one after the mark was dropped.
  size_t first = 0;
  std::optional<Point> end;
  WayBack back;
  back.m_target = {track.front().m_lat, track.front().m_lon};
  if (choice.m_mark != 0)
  {
    auto const & marks = session.GetMarks();
    auto const mark =
        std::find_if(marks.begin(), marks.end(), [&](auto const & m) { return m.m_number == choice.m_mark; });
    if (mark == marks.end())
      return {};
    back.m_target = mark->m_position;
    // By its time: the track may pass the place more than once.
    auto const after = std::upper_bound(track.begin(), track.end(), mark->m_seconds,
                                        [](double seconds, auto const & p) { return seconds < p.m_seconds; });
    // Dropped since the last point of the track: from that point to it.
    first = std::min<size_t>(std::distance(track.begin(), after), track.size() - 1);
    end = Point{mark->m_position, mark->m_seconds, after != track.end() && after->m_startsStretch};
  }
  if (choice.m_mode == BackMode::Shortest)
    return back;

  std::vector<Point> points;
  points.reserve(track.size() - first + 3);
  auto const pending = session.GetPendingTrack();
  for (size_t i = pending.size(); i-- > 0;)
    points.push_back({{pending[i].m_lat, pending[i].m_lon}, pending[i].m_seconds});
  for (size_t i = track.size(); i-- > first;)
  {
    bool const isUncounted = i + 1 < track.size() ? track[i + 1].m_startsStretch : !pending.empty();
    points.push_back({{track[i].m_lat, track[i].m_lon}, track[i].m_seconds, isUncounted});
  }
  if (end)
    points.push_back(*end);
  DropJumps(points, pending.size(), session.GetHeader().m_vehicle);
  EndAtTarget(points, back.m_target);
  DropBothWays(points);

  double length = 0;
  size_t begin = 0;
  for (size_t i = 1; i <= points.size(); ++i)
  {
    if (i < points.size())
      length += ms::DistanceOnEarth(points[i - 1].m_position, points[i].m_position);
    if (i < points.size() && !IsBreak(points[i - 1], points[i]))
      continue;
    if (begin > 0)
      back.m_breaks.push_back(back.m_line.size());
    AppendSimplified(points, begin, i, back.m_line);
    begin = i;
  }
  // The user has not left the target.
  if (length < 1)
    back.m_line.clear();
  return back;
}

WayBack GetResumeWayBack(std::vector<ms::LatLon> const & line, std::vector<RouteBreak> const & breaks,
                         double passedMeters, ms::LatLon const & user)
{
  // The line saved is rounded: its meters are not quite the route's.
  double constexpr kRoundingMeters = 2;
  auto const getLength = [](std::vector<ms::LatLon> const & points)
  {
    double length = 0;
    for (size_t i = 1; i < points.size(); ++i)
      length += ms::DistanceOnEarth(points[i - 1], points[i]);
    return length;
  };
  auto const rest = GetResumeLine(line, passedMeters, user);
  WayBack back;
  if (rest.empty())
    return back;
  back.m_target = rest.back();
  double const length = getLength(line);
  double meters = length - getLength(rest);
  auto next = breaks.begin();
  while (next != breaks.end() && next->m_toMeters <= meters + kRoundingMeters)
    ++next;
  size_t begin = 0;
  if (next != breaks.end() && meters > next->m_fromMeters + kRoundingMeters)
  {
    // Killed in a break: the user may be far from the way proposed over it, and is led to its end from where they are.
    do
    {
      ++begin;
      meters += ms::DistanceOnEarth(rest[begin - 1], rest[begin]);
    }
    while (meters < next->m_toMeters - kRoundingMeters && begin + 1 < rest.size());
    ++next;
  }
  back.m_line = {rest[begin]};
  for (size_t i = begin + 1; i < rest.size(); ++i)
  {
    meters += ms::DistanceOnEarth(rest[i - 1], rest[i]);
    if (next != breaks.end() && meters > next->m_fromMeters + kRoundingMeters)
    {
      if (meters < next->m_toMeters - kRoundingMeters && i + 1 < rest.size())
        continue;
      back.m_breaks.push_back(back.m_line.size());
      ++next;
    }
    back.m_line.push_back(rest[i]);
  }
  return back;
}

std::string DebugPrint(BackChoice const & choice)
{
  return (choice.m_mark == 0 ? "start" : "mark " + std::to_string(choice.m_mark)) +
         (choice.m_mode == BackMode::Track ? " by the track" : " by the shortest way");
}
}  // namespace wearable
