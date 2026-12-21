#include "testing/testing.hpp"

#include "wearable/phone_route.hpp"

namespace phone_route_tests
{
using routing::RouterType;
using routing::VehicleType;
using wearable::phone_route::GetWatchVehicle;

// Only routes on foot and by bicycle go between a phone and a watch; the phones' mirrors pin the same numbers.
UNIT_TEST(PhoneRoute_OnFootAndByBicycleOnly)
{
  TEST_EQUAL(GetWatchVehicle(RouterType::Pedestrian), VehicleType::Pedestrian, ());
  TEST_EQUAL(GetWatchVehicle(RouterType::Bicycle), VehicleType::Bicycle, ());
  TEST(!GetWatchVehicle(RouterType::Vehicle), ());
  TEST(!GetWatchVehicle(RouterType::Transit), ());
  TEST(!GetWatchVehicle(RouterType::Ruler), ());
  // The numbers the phones' mirrors are pinned to (WearRouter, WatchRouterType.coreRouter).
  TEST_EQUAL(static_cast<int>(RouterType::Pedestrian), 1, ());
  TEST_EQUAL(static_cast<int>(RouterType::Bicycle), 2, ());
}
}  // namespace phone_route_tests
