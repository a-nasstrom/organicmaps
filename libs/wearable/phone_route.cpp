#include "wearable/phone_route.hpp"

#include "wearable/guidance.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/workout_route.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include <algorithm>

namespace wearable
{
namespace phone_route
{
namespace
{
// The line from `passed` meters along it to its end.
std::vector<ms::LatLon> GetLineAhead(std::vector<ms::LatLon> const & line, double passed)
{
  for (size_t i = 1; i < line.size(); ++i)
  {
    double const segment = ms::DistanceOnEarth(line[i - 1], line[i]);
    if (passed < segment)
    {
      m2::PointD const a = mercator::FromLatLon(line[i - 1]), b = mercator::FromLatLon(line[i]);
      std::vector<ms::LatLon> ahead = {mercator::ToLatLon(a + (b - a) * (passed / segment))};
      ahead.insert(ahead.end(), line.begin() + i, line.end());
      return ahead;
    }
    passed -= segment;
  }
  // All of it is passed: its last segment.
  return {line.end() - 2, line.end()};
}

// The line from where a user away from it comes back to it.
std::vector<ms::LatLon> GetLineToReturnTo(std::vector<ms::LatLon> const & ahead, ms::LatLon const & user)
{
  // As far along as GetResumeIndex looks.
  double const window = std::max(1000.0, 2 * ms::DistanceOnEarth(ahead.front(), user));
  m2::PointD const point = mercator::FromLatLon(user);
  struct Entry
  {
    m2::PointD m_point;
    double m_meters;
  };
  // The nearest point of each segment.
  std::vector<Entry> entries;
  double along = 0;
  for (size_t i = 1; i < ahead.size() && along <= window; ++i)
  {
    auto const entry =
        m2::ParametrizedSegment<m2::PointD>(mercator::FromLatLon(ahead[i - 1]), mercator::FromLatLon(ahead[i]))
            .ClosestPointTo(point);
    entries.push_back({entry, mercator::DistanceOnEarth(entry, point)});
    along += ms::DistanceOnEarth(ahead[i - 1], ahead[i]);
  }
  auto const isNearer = [](Entry const & l, Entry const & r) { return l.m_meters < r.m_meters; };
  double const enough = std::min_element(entries.begin(), entries.end(), isNearer)->m_meters + kSameLegMeters;
  size_t best = 0;
  while (entries[best].m_meters > enough)
    ++best;
  while (best + 1 < entries.size() && isNearer(entries[best + 1], entries[best]))
    ++best;
  std::vector<ms::LatLon> rest = {mercator::ToLatLon(entries[best].m_point)};
  rest.insert(rest.end(), ahead.begin() + best + 1, ahead.end());
  return rest;
}
}  // namespace

std::optional<routing::VehicleType> GetWatchVehicle(routing::RouterType router)
{
  switch (router)
  {
  case routing::RouterType::Pedestrian: return routing::VehicleType::Pedestrian;
  case routing::RouterType::Bicycle: return routing::VehicleType::Bicycle;
  // The ruler is a measuring tool of the phone, not a route to follow: not sent (the owner's decision).
  case routing::RouterType::Ruler:
  case routing::RouterType::Vehicle:
  case routing::RouterType::Transit:
  case routing::RouterType::Count: return {};
  }
  return {};
}

std::vector<ms::LatLon> GetHandOverLine(std::vector<ms::LatLon> const & line, double metersLeft,
                                        ms::LatLon const & user)
{
  if (line.size() < 2)
    return line;
  double passed = 0;
  if (metersLeft >= 0)
  {
    double length = 0;
    for (size_t i = 1; i < line.size(); ++i)
      length += ms::DistanceOnEarth(line[i - 1], line[i]);
    passed = std::max(length - metersLeft, 0.0);
  }
  auto rest = GetResumeLine(line, passed, user);
  if (ms::DistanceOnEarth(rest.front(), user) <= RouteBuilder::kApproachMeters)
    return rest;
  return metersLeft < 0 ? line : GetLineToReturnTo(GetLineAhead(line, passed), user);
}
}  // namespace phone_route
}  // namespace wearable
