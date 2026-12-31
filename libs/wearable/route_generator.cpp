#include "wearable/route_generator.hpp"

#include "wearable/elevation_profile.hpp"
#include "wearable/place_search.hpp"
#include "wearable/route_builder.hpp"

#include "routing/route.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "base/assert.hpp"
#include "base/math.hpp"
#include "base/scope_guard.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <utility>

namespace wearable
{
namespace
{
using SegmentKey = std::pair<std::pair<int64_t, int64_t>, std::pair<int64_t, int64_t>>;

// A segment is gone again when it joins the same points: the router's ways meet at the same vertices.
SegmentKey GetSegmentKey(m2::PointD const & a, m2::PointD const & b)
{
  auto const round = [](m2::PointD const & p)
  {
    double constexpr kStep = 1e-6;
    return std::make_pair(static_cast<int64_t>(std::llround(p.x / kStep)),
                          static_cast<int64_t>(std::llround(p.y / kStep)));
  };
  auto ka = round(a), kb = round(b);
  return ka < kb ? std::make_pair(ka, kb) : std::make_pair(kb, ka);
}

// Directions tried from the start: every 60 degrees; or the one asked and these to its sides, a general
// direction as Garmin's round trips take it.
size_t constexpr kBearings = 6;
double constexpr kSideBearing = math::pi * 40 / 180;
// A loop going this much of its way near a better one is no other choice to the user: a street or a path
// alongside counts as the same way (our choices).
double constexpr kMaxNearShare = 0.5;
double constexpr kNearMeters = 75;
// What the wishes weigh beside the length and the repeated way (our choices, by the loops of a flat place, of hills and
// around a town in Carinthia): 25 m of climb per km, or half of the way by the surface asked, weigh as much as 3/8 of
// the length. With less the loop nearest to the length came first whatever was asked.
double constexpr kClimbWeight = 30;
double constexpr kSurfaceWeight = 1.5;
// Points of the loop's shape.
size_t constexpr kOutlinePoints = 40;
// Routes built per direction to correct the radius by the length found.
size_t constexpr kTriesPerBearing = 2;
// A loop within this share of the length needs no more tries in its direction.
double constexpr kLengthTolerance = 0.07;
// Loops farther than this from the length are not offered.
double constexpr kMaxLengthError = 0.25;
// The way along roads is longer than the square through its corners, by about this much at first.
double constexpr kPedestrianDetour = 1.3;
double constexpr kBicycleDetour = 1.25;
// The perimeter of a square in a circle of radius 1.
double const kSquarePerimeter = 4 * std::sqrt(2.0);
// For the heights of the loop; as the charts.
size_t constexpr kProfilePoints = 500;

// The name of the road at the end of the subroute: of its last segments or the next ones, as the point may
// be reached by an unnamed approach.
std::string GetRoadNameAt(routing::Route const & route, size_t subroute)
{
  size_t constexpr kLookAround = 5;
  auto const & segments = route.GetRouteSegments();
  size_t const end = route.GetSubrouteAttrs(subroute).GetEndSegmentIdx();
  for (size_t step = 0; step < kLookAround; ++step)
  {
    for (size_t const index : {end - 1 - step, end + step})
    {
      if (index >= segments.size())
        continue;
      auto const & name = segments[index].GetRoadNameInfo().m_name;
      if (IsTellingName(name))
        return name;
    }
  }
  return {};
}

int GetGrade(routing::VehicleType type, double lengthMeters, double ascentMeters)
{
  return type == routing::VehicleType::Bicycle ? GetCyclingGrade(lengthMeters, ascentMeters)
                                               : GetHikingGrade(lengthMeters, ascentMeters);
}

}  // namespace

LoopGenerator::LoopGenerator(RouteBuilder & builder) : m_builder(builder) {}

double LoopGenerator::GetPenalty(LoopRequest const & request, LoopRoute const & loop)
{
  double penalty =
      2 * std::abs(loop.m_lengthMeters - request.m_lengthMeters) / request.m_lengthMeters + 1.5 * loop.m_repeatedShare;
  double const climb = kClimbWeight * loop.m_ascentMeters / loop.m_lengthMeters;
  switch (request.m_climb)
  {
  case LoopClimb::Any: break;
  case LoopClimb::Flatter: penalty += climb; break;
  case LoopClimb::Hilly: penalty -= climb; break;
  }
  switch (request.m_surface)
  {
  case LoopSurface::Any: break;
  case LoopSurface::Trails: penalty -= kSurfaceWeight * loop.m_trailShare; break;
  case LoopSurface::Paved: penalty -= kSurfaceWeight * loop.m_pavedShare; break;
  }
  return penalty;
}

std::vector<m2::PointD> LoopGenerator::GetWaypoints(m2::PointD const & start, double radiusMeters, double bearing)
{
  // The start is a corner of the square; the center is the radius away towards the bearing.
  auto const offset = [](m2::PointD const & from, double meters, double angle)
  { return mercator::GetSmPoint(from, meters * std::sin(angle), meters * std::cos(angle)); };
  auto const center = offset(start, radiusMeters, bearing);
  std::vector<m2::PointD> waypoints;
  // The other corners, a quarter of the circle apart, from the start's one around clockwise.
  for (int corner = 1; corner <= 3; ++corner)
    waypoints.push_back(offset(center, radiusMeters, bearing + math::pi + corner * math::pi / 2));
  return waypoints;
}

double LoopGenerator::GetRepeatedShare(std::vector<m2::PointD> const & line)
{
  if (line.size() < 2)
    return 0;
  std::set<SegmentKey> seen;
  double total = 0, repeated = 0;
  for (size_t i = 1; i < line.size(); ++i)
  {
    double const length = mercator::DistanceOnEarth(line[i - 1], line[i]);
    total += length;
    if (!seen.insert(GetSegmentKey(line[i - 1], line[i])).second)
      repeated += length;
  }
  return total > 0 ? repeated / total : 0;
}

double LoopGenerator::GetNearShare(std::vector<m2::PointD> const & outline, std::vector<m2::PointD> const & line,
                                   double maxMeters)
{
  if (outline.empty())
    return 0;
  size_t near = 0;
  for (auto const & point : outline)
  {
    for (size_t i = 1; i < line.size(); ++i)
    {
      m2::ParametrizedSegment<m2::PointD> const segment(line[i - 1], line[i]);
      if (mercator::DistanceOnEarth(point, segment.ClosestPointTo(point)) <= maxMeters)
      {
        ++near;
        break;
      }
    }
  }
  return static_cast<double>(near) / outline.size();
}

double LoopGenerator::GetBearing(m2::PointD const & start, std::vector<m2::PointD> const & line)
{
  // The middle of the way, not of its points: the router puts more of them on curvy roads.
  m2::PointD sum(0, 0);
  double total = 0;
  for (size_t i = 1; i < line.size(); ++i)
  {
    double const length = mercator::DistanceOnEarth(line[i - 1], line[i]);
    sum += (line[i - 1] + line[i]) * (length / 2);
    total += length;
  }
  if (total <= 0)
    return 0;
  return GetBearing(start, sum / total);
}

double LoopGenerator::GetBearing(m2::PointD const & start, m2::PointD const & to)
{
  // Mercator's y grows to the north, as the bearing's cosine.
  double const bearing = std::atan2(to.x - start.x, to.y - start.y);
  // A hair west of the north is not 2π.
  double const wrapped = bearing < 0 ? bearing + 2 * math::pi : bearing;
  return wrapped < 2 * math::pi ? wrapped : 0;
}

std::optional<double> LoopGenerator::GetWantedBearing(LoopRequest const & request)
{
  if (request.m_towards)
    return GetBearing(request.m_start, *request.m_towards);
  if (request.m_side)
    return *request.m_side * math::pi / 4;
  return {};
}

std::vector<double> LoopGenerator::GetBearings(std::optional<double> const & bearing)
{
  if (bearing)
    return {*bearing, *bearing - kSideBearing, *bearing + kSideBearing};
  std::vector<double> bearings;
  for (size_t i = 0; i < kBearings; ++i)
    bearings.push_back(2 * math::pi * i / kBearings);
  return bearings;
}

std::vector<m2::PointD> LoopGenerator::GetOutline(std::vector<m2::PointD> const & line, size_t count)
{
  ASSERT_GREATER_OR_EQUAL(count, 2, ());
  if (line.size() <= count)
    return line;
  std::vector<double> lengths(1, 0);
  for (size_t i = 1; i < line.size(); ++i)
    lengths.push_back(lengths.back() + line[i - 1].Length(line[i]));
  std::vector<m2::PointD> outline;
  size_t segment = 1;
  for (size_t i = 0; i < count; ++i)
  {
    double const at = lengths.back() * i / (count - 1);
    while (segment + 1 < line.size() && lengths[segment] < at)
      ++segment;
    double const length = lengths[segment] - lengths[segment - 1];
    double const t = length > 0 ? std::clamp((at - lengths[segment - 1]) / length, 0.0, 1.0) : 0;
    outline.push_back(line[segment - 1] + (line[segment] - line[segment - 1]) * t);
  }
  return outline;
}

std::vector<LoopRoute> LoopGenerator::Generate(LoopRequest const & request, size_t maxCount,
                                               OnProgress const & onProgress)
{
  ASSERT(request.m_type == routing::VehicleType::Pedestrian || request.m_type == routing::VehicleType::Bicycle, ());
  ASSERT_GREATER(request.m_lengthMeters, 0, ());

  struct Found
  {
    double m_penalty;
    LoopRoute m_loop;
    std::vector<m2::PointD> m_line;
  };
  std::vector<Found> found;
  auto const bearings = GetBearings(GetWantedBearing(request));
  size_t const totalTries = bearings.size() * kTriesPerBearing;
  size_t tries = 0;
  // Reading the graph takes longer than a short route by it.
  m_builder.KeepGraph(true);
  SCOPE_GUARD(freeGraph, [this] { m_builder.KeepGraph(false); });
  for (size_t i = 0; i < bearings.size(); ++i)
  {
    double const bearing = bearings[i];
    double detour = request.m_type == routing::VehicleType::Bicycle ? kBicycleDetour : kPedestrianDetour;
    std::optional<LoopRoute> best;
    std::vector<m2::PointD> bestLine;
    for (size_t attempt = 0; attempt < kTriesPerBearing; ++attempt)
    {
      double const radius = request.m_lengthMeters / (detour * kSquarePerimeter);
      auto waypoints = GetWaypoints(request.m_start, radius, bearing);
      std::vector<m2::PointD> checkpoints = {request.m_start};
      checkpoints.insert(checkpoints.end(), waypoints.begin(), waypoints.end());
      checkpoints.push_back(request.m_start);

      std::shared_ptr<routing::Route> route;
      auto const code = m_builder.Build(request.m_type, std::move(checkpoints), route);
      ++tries;
      if (onProgress)
        onProgress(static_cast<double>(tries) / totalTries);
      if (code == routing::RouterResultCode::Cancelled)
        return {};
      if (code != routing::RouterResultCode::NoError || !route)
        break;

      LoopRoute loop;
      loop.m_waypoints = std::move(waypoints);
      // The route has a part to each waypoint, then to the finish.
      for (size_t subroute = 0; subroute < loop.m_waypoints.size() && subroute < route->GetSubrouteCount(); ++subroute)
        loop.m_waypointNames.push_back(GetRoadNameAt(*route, subroute));
      loop.m_waypointNames.resize(loop.m_waypoints.size());
      loop.m_lengthMeters = route->GetTotalDistanceMeters();
      loop.m_ascentMeters = MakeElevationProfile(*route, kProfilePoints).m_ascentMeters;
      loop.m_grade = GetGrade(request.m_type, loop.m_lengthMeters, loop.m_ascentMeters);
      auto const & line = route->GetPoly().GetPoints();
      loop.m_repeatedShare = GetRepeatedShare(line);
      auto const composition = m_builder.GetComposition(*route);
      loop.m_trailShare = composition.GetTrailShare();
      loop.m_pavedShare = composition.GetPavedShare();
      loop.m_bearing = GetBearing(request.m_start, line);
      if (loop.m_lengthMeters <= 0)
        break;

      double const error = (loop.m_lengthMeters - request.m_lengthMeters) / request.m_lengthMeters;
      if (std::abs(error) <= kMaxLengthError && (!best || GetPenalty(request, loop) < GetPenalty(request, *best)))
      {
        loop.m_outline = GetOutline(line, kOutlinePoints);
        best = loop;
        bestLine = line;
      }
      if (std::abs(error) <= kLengthTolerance)
        break;
      // The detour of this direction, for the next radius.
      detour = loop.m_lengthMeters / (radius * kSquarePerimeter);
    }
    if (onProgress)
    {
      tries = (i + 1) * kTriesPerBearing;
      onProgress(static_cast<double>(tries) / totalTries);
    }
    if (best)
      found.push_back({GetPenalty(request, *best), std::move(*best), std::move(bestLine)});
  }

  std::sort(found.begin(), found.end(), [](auto const & a, auto const & b) { return a.m_penalty < b.m_penalty; });
  // Other choices, not the same way again: neighbouring directions often meet on the same roads.
  std::vector<LoopRoute> loops;
  std::vector<std::vector<m2::PointD> const *> taken;
  for (auto & f : found)
  {
    if (loops.size() == maxCount)
      break;
    bool const same = std::any_of(taken.begin(), taken.end(), [&f](auto const * line)
    { return GetNearShare(f.m_loop.m_outline, *line, kNearMeters) > kMaxNearShare; });
    if (same)
      continue;
    taken.push_back(&f.m_line);
    loops.push_back(std::move(f.m_loop));
  }
  return loops;
}

std::string DebugPrint(LoopClimb climb)
{
  switch (climb)
  {
  case LoopClimb::Any: return "Any";
  case LoopClimb::Flatter: return "Flatter";
  case LoopClimb::Hilly: return "Hilly";
  }
  UNREACHABLE();
}

std::string DebugPrint(LoopSurface surface)
{
  switch (surface)
  {
  case LoopSurface::Any: return "Any";
  case LoopSurface::Trails: return "Trails";
  case LoopSurface::Paved: return "Paved";
  }
  UNREACHABLE();
}
}  // namespace wearable
