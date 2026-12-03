#include "testing/testing.hpp"

#include "wearable/route_builder.hpp"
#include "wearable/wearable_framework.hpp"

#include "geometry/mercator.hpp"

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
}  // namespace route_builder_tests
