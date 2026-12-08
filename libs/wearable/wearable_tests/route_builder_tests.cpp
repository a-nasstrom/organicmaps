#include "testing/testing.hpp"

#include "wearable/route_builder.hpp"
#include "wearable/wearable_framework.hpp"

#include "base/file_name_utils.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <cstdlib>

namespace route_builder_tests
{
using namespace wearable;

UNIT_TEST(RouteBuilder_NeedsMaps)
{
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<routing::Route> route;
  auto const code = builder.Build(routing::VehicleType::Pedestrian, mercator::FromLatLon(53.9, 27.56),
                                  mercator::FromLatLon(53.91, 27.57), route);
  TEST_EQUAL(code, routing::RouterResultCode::NeedMoreMaps, ());
  TEST(!route, ());
}

UNIT_TEST(RouteBuilder_Ruler)
{
  // No maps: the ruler measures straight lines.
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::vector<m2::PointD> const points = {mercator::FromLatLon(53.9, 27.56), mercator::FromLatLon(53.91, 27.56),
                                          mercator::FromLatLon(53.91, 27.58)};
  std::shared_ptr<routing::Route> route;
  TEST_EQUAL(builder.BuildRuler(points, route), routing::RouterResultCode::NoError, ());
  TEST(route, ());
  double const length =
      mercator::DistanceOnEarth(points[0], points[1]) + mercator::DistanceOnEarth(points[1], points[2]);
  TEST_ALMOST_EQUAL_ABS(route->GetTotalDistanceMeters(), length, 1.0, ());
  // Through the stop.
  auto const & polyline = route->GetPoly().GetPoints();
  TEST(std::find(polyline.begin(), polyline.end(), points[1]) != polyline.end(), ());
}
// Not a test: whether public transport is routed on a real map, given by OMIM_ROUTE_MAP as the path to an
// .mwm with its transit section; skipped without it.
UNIT_TEST(RouteBuilder_TransitRealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  // Klagenfurt: the main station to the university.
  std::shared_ptr<routing::Route> route;
  auto const code = builder.Build(routing::VehicleType::Transit, mercator::FromLatLon(46.6153, 14.3108),
                                  mercator::FromLatLon(46.6167, 14.2650), route);
  LOG(LINFO, ("Transit", code, route ? route->GetTotalDistanceMeters() : 0.0, "m",
              route ? route->GetTotalTimeSec() : 0.0, "s"));
  TEST_EQUAL(code, routing::RouterResultCode::NoError, ());
}
}  // namespace route_builder_tests
