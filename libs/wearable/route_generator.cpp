#include "wearable/route_generator.hpp"

#include "wearable/elevation_profile.hpp"
#include "wearable/place_search.hpp"
#include "wearable/route_builder.hpp"

#include "routing/route.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"
#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <utility>

namespace wearable
{
namespace
{
// Directions tried from the start: every 60 degrees.
size_t constexpr kBearings = 6;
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

// Lower is better: how far from the length and the grade asked, and how much of the way is repeated. The
// grade by the score itself, not its class: a harder loop of the same class is nearer to a harder grade.
double GetPenalty(LoopRequest const & request, LoopRoute const & loop)
{
  double const lengthError = std::abs(loop.m_lengthMeters - request.m_lengthMeters) / request.m_lengthMeters;
  double gradeError = 0;
  if (request.m_grade > 0)
  {
    gradeError = request.m_type == routing::VehicleType::Bicycle
                   ? GetCyclingGradeDistance(loop.m_lengthMeters, loop.m_ascentMeters, request.m_grade)
                   : GetHikingGradeDistance(loop.m_lengthMeters, loop.m_ascentMeters, request.m_grade);
  }
  return 2 * lengthError + 0.5 * gradeError + 1.5 * loop.m_repeatedShare;
}
}  // namespace

LoopGenerator::LoopGenerator(RouteBuilder & builder) : m_builder(builder) {}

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
  // A segment is gone again when it joins the same points: the router's ways meet at the same vertices.
  auto const key = [](m2::PointD const & a, m2::PointD const & b)
  {
    auto const round = [](m2::PointD const & p)
    {
      double constexpr kStep = 1e-6;
      return std::make_pair(std::llround(p.x / kStep), std::llround(p.y / kStep));
    };
    auto ka = round(a), kb = round(b);
    return ka < kb ? std::make_pair(ka, kb) : std::make_pair(kb, ka);
  };
  std::set<decltype(key(line[0], line[1]))> seen;
  double total = 0, repeated = 0;
  for (size_t i = 1; i < line.size(); ++i)
  {
    double const length = mercator::DistanceOnEarth(line[i - 1], line[i]);
    total += length;
    if (!seen.insert(key(line[i - 1], line[i])).second)
      repeated += length;
  }
  return total > 0 ? repeated / total : 0;
}

std::vector<LoopRoute> LoopGenerator::Generate(LoopRequest const & request, size_t maxCount,
                                               OnProgress const & onProgress)
{
  ASSERT(request.m_type == routing::VehicleType::Pedestrian || request.m_type == routing::VehicleType::Bicycle, ());
  ASSERT_GREATER(request.m_lengthMeters, 0, ());

  std::vector<std::pair<double, LoopRoute>> found;
  size_t const totalTries = kBearings * kTriesPerBearing;
  size_t tries = 0;
  for (size_t i = 0; i < kBearings; ++i)
  {
    double const bearing = 2 * math::pi * i / kBearings;
    double detour = request.m_type == routing::VehicleType::Bicycle ? kBicycleDetour : kPedestrianDetour;
    std::optional<LoopRoute> best;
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
      loop.m_repeatedShare = GetRepeatedShare(route->GetPoly().GetPoints());
      if (loop.m_lengthMeters <= 0)
        break;

      double const error = (loop.m_lengthMeters - request.m_lengthMeters) / request.m_lengthMeters;
      if (!best || GetPenalty(request, loop) < GetPenalty(request, *best))
        best = loop;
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
    if (best && std::abs(best->m_lengthMeters - request.m_lengthMeters) <= kMaxLengthError * request.m_lengthMeters)
      found.emplace_back(GetPenalty(request, *best), std::move(*best));
  }

  std::sort(found.begin(), found.end(), [](auto const & a, auto const & b) { return a.first < b.first; });
  std::vector<LoopRoute> loops;
  for (auto & [penalty, loop] : found)
  {
    if (loops.size() == maxCount)
      break;
    loops.push_back(std::move(loop));
  }
  return loops;
}
}  // namespace wearable
