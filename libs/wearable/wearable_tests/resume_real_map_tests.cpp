#include "testing/testing.hpp"

#include "wearable/guidance.hpp"
#include "wearable/phone_route.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/wearable_framework.hpp"
#include "wearable/workout_route.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"
#include "geometry/point_with_altitude.hpp"

#include "base/file_name_utils.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <optional>
#include <vector>

// Where a recovered navigation (GetResumeLine) and a phone's route taken over (GetHandOverLine) go on, on the real
// map's geometry of the real-map walk (OMIM_ROUTE_MAP, the Carinthia map): many short segments, bends and a street
// grid, where the synthetic lines of the other tests have four points. Skipped without the map.
namespace resume_real_map_tests
{
using namespace wearable;
using routing::VehicleType;

struct Walk
{
  std::unique_ptr<WearableFramework> m_framework;
  std::shared_ptr<routing::Route> m_route;
  std::vector<ms::LatLon> m_line;
};

std::optional<Walk> RealWalk()
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return {};
  Walk walk;
  walk.m_framework = std::make_unique<WearableFramework>(WearableFramework::Params{});
  TEST(walk.m_framework->RegisterMap(path), ());
  RouteBuilder builder(walk.m_framework->GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  TEST_EQUAL(builder.Build(VehicleType::Pedestrian, mercator::FromLatLon(46.6215, 14.2878),
                           mercator::FromLatLon(46.6307, 14.2586), walk.m_route),
             routing::RouterResultCode::NoError, ());
  for (auto const & point : walk.m_route->GetPoly().GetPoints())
    walk.m_line.push_back(mercator::ToLatLon(point));
  return walk;
}

double Length(std::vector<ms::LatLon> const & line)
{
  double meters = 0;
  for (size_t i = 1; i < line.size(); ++i)
    meters += ms::DistanceOnEarth(line[i - 1], line[i]);
  return meters;
}

// The point `meters` along the line, and `aside` meters to the right of it.
ms::LatLon Along(std::vector<ms::LatLon> const & line, double meters, double aside)
{
  for (size_t i = 1; i < line.size(); ++i)
  {
    double const segment = ms::DistanceOnEarth(line[i - 1], line[i]);
    if (meters <= segment)
    {
      m2::PointD const a = mercator::FromLatLon(line[i - 1]), b = mercator::FromLatLon(line[i]);
      m2::PointD const point = a + (b - a) * (meters / std::max(segment, 1e-9));
      m2::PointD const right = m2::PointD((b - a).y, -(b - a).x).Normalize();
      return mercator::ToLatLon(point + right * mercator::MetersToMercator(aside));
    }
    meters -= segment;
  }
  return line.back();
}

UNIT_TEST(ResumeRealMap_GoesOnFromTheUser)
{
  auto const walk = RealWalk();
  if (!walk)
    return;
  double const total = Length(walk->m_line);
  LOG(LINFO, ("The walk", total, "m in", walk->m_line.size(), "points"));
  for (double const share : {0.2, 0.5, 0.8})
  {
    double const at = total * share;
    ms::LatLon const user = Along(walk->m_line, at, 6);
    // The progress journaled up to a minute before the kill: some 80 m behind.
    auto const rest = GetResumeLine(walk->m_line, at - 80, user);
    TEST_GREATER_OR_EQUAL(rest.size(), 2, (share));
    // From the user's point on the line, the rest of it to the same finish.
    TEST_LESS(ms::DistanceOnEarth(rest.front(), user), 15.0, (share));
    TEST(rest.back().EqualDxDy(walk->m_line.back(), 1e-9), (share));
    TEST_ALMOST_EQUAL_ABS(Length(rest), total - at, 25.0, (share));

    // Joined at once where the user is: guided on to the finish, never sent back on an approach.
    kml::TrackGeometry track;
    for (auto const & point : rest)
      track.emplace_back(mercator::FromLatLon(point), geometry::kDefaultAltitudeMeters);
    RouteBuilder builder(walk->m_framework->GetDataSource());
    std::shared_ptr<routing::Route> resumed;
    TEST_EQUAL(builder.BuildTrack(VehicleType::Pedestrian, mercator::FromLatLon(user), track, resumed),
               routing::RouterResultCode::NoError, (share));
    Guidance guidance(resumed, VehicleType::Pedestrian);
    location::GpsInfo info;
    info.m_latitude = user.m_lat;
    info.m_longitude = user.m_lon;
    info.m_horizontalAccuracy = 5;
    info.m_timestamp = 1;
    auto const state = guidance.Update(info);
    TEST(!state.m_onApproach, (share));
    TEST(state.m_onRoute, (share));
    TEST_LESS(state.m_completion, 0.05, (share));
  }
}

UNIT_TEST(ResumeRealMap_HandOverFromWhatThePhoneHadLeft)
{
  auto const walk = RealWalk();
  if (!walk)
    return;
  double const total = Length(walk->m_line);
  for (double const share : {0.3, 0.7})
  {
    double const at = total * share;
    ms::LatLon const user = Along(walk->m_line, at, 4);
    // Known (the phone's last guidance a few seconds old) or not.
    for (double const metersLeft : {total - at + 20, -1.0})
    {
      auto const rest = phone_route::GetHandOverLine(walk->m_line, metersLeft, user);
      TEST_GREATER_OR_EQUAL(rest.size(), 2, (share, metersLeft));
      TEST_LESS(ms::DistanceOnEarth(rest.front(), user), 15.0, (share, metersLeft));
      TEST_ALMOST_EQUAL_ABS(Length(rest), total - at, 25.0, (share, metersLeft));
    }
  }
}
}  // namespace resume_real_map_tests
