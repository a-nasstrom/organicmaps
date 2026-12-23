#include "wearable/way_back.hpp"

#include "wearable/route_builder.hpp"
#include "wearable/workout_route.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"
#include "geometry/simplification.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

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
  points.reserve(track.size() - first + 1);
  for (size_t i = track.size(); i-- > first;)
  {
    bool const isUncounted = i + 1 < track.size() && track[i + 1].m_startsStretch;
    points.push_back({{track[i].m_lat, track[i].m_lon}, track[i].m_seconds, isUncounted});
  }
  if (end)
    points.push_back(*end);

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
  back.m_line = {rest.front()};
  double const length = getLength(line);
  double meters = length - getLength(rest);
  auto next = breaks.begin();
  while (next != breaks.end() && next->m_toMeters <= meters + kRoundingMeters)
    ++next;
  for (size_t i = 1; i < rest.size(); ++i)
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
