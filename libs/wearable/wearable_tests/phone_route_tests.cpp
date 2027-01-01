#include "testing/testing.hpp"

#include "wearable/phone_route.hpp"

#include "geometry/distance_on_sphere.hpp"

#include <vector>

namespace phone_route_tests
{
using routing::RouterType;
using routing::VehicleType;
using wearable::phone_route::GetHandOverLine;
using wearable::phone_route::GetWatchVehicle;

// A point some meters east and north of a place near Klagenfurt.
ms::LatLon At(double east, double north)
{
  return {46.62 + north / 111'320.0, 14.30 + east / (111'320.0 * 0.6871)};
}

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
// The phone's route taken over by the watch, the phone lost (nothing known of what it had left) or still navigating:
// forward from the user's point, never reversed, never back to its start (review 5, P1-4).
UNIT_TEST(PhoneRoute_HandOverGoesOnForward)
{
  // An out-and-back of 600 m whose way back runs 10 m beside the way out.
  std::vector<ms::LatLon> const outAndBack = {At(0, 0), At(0, 600), At(10, 600), At(10, 0)};
  // Lost on the way out, 300 m along: on from there to the turn and back.
  auto line = GetHandOverLine(outAndBack, -1, At(-3, 300));
  TEST_EQUAL(line.size(), 4, ());
  TEST_LESS(ms::DistanceOnEarth(line.front(), At(0, 300)), 5, ());
  TEST_EQUAL(line.back(), outAndBack.back(), ());
  // Past the middle of the line by its points, still on the way out: not reversed.
  line = GetHandOverLine(outAndBack, -1, At(0, 590));
  TEST_EQUAL(line.size(), 4, ());
  // On the way back, the phone having 300 m left: on along the way back only.
  line = GetHandOverLine(outAndBack, 300, At(13, 300));
  TEST_EQUAL(line.size(), 2, ());
  TEST_LESS(ms::DistanceOnEarth(line.front(), At(10, 300)), 5, ());

  // A loop of 2 km, lost near its start: the whole loop, from the start.
  std::vector<ms::LatLon> const loop = {At(0, 0), At(0, 500), At(500, 500), At(500, 0), At(0, 0)};
  line = GetHandOverLine(loop, -1, At(5, 5));
  TEST_EQUAL(line.size(), loop.size(), ());
  TEST_LESS(ms::DistanceOnEarth(line.front(), loop.front()), 10, ());
}

// Far from the line the whole of a route not begun is taken, whatever point of it is the nearest; one the phone
// navigated goes on from its progress.
UNIT_TEST(PhoneRoute_HandOverFarFromTheLine)
{
  std::vector<ms::LatLon> const line = {At(0, 0), At(0, 1000), At(1000, 1000), At(1000, 2000)};
  // Beside its start, its middle and its finish.
  for (auto const & user : {At(-430, 0), At(500, 1100), At(1000, 2100), At(1430, 2000)})
    TEST_EQUAL(GetHandOverLine(line, -1, user), line, (user));
  // On the line the rest of it, up to where the approach begins.
  TEST_LESS(ms::DistanceOnEarth(GetHandOverLine(line, -1, At(-55, 300)).front(), At(0, 300)), 5, ());
  TEST_EQUAL(GetHandOverLine(line, -1, At(-65, 300)), line, ());

  // 2000 m left, 1000 m done: on from there, also when the start is nearer.
  auto rest = GetHandOverLine(line, 2000, At(-300, 200));
  TEST_LESS(ms::DistanceOnEarth(rest.front(), line[1]), 5, ());
  TEST_EQUAL(rest.back(), line.back(), ());
  // Strayed 80 m since, along the route: to the point beside the user.
  rest = GetHandOverLine(line, 2000, At(400, 1080));
  TEST_LESS(ms::DistanceOnEarth(rest.front(), At(400, 1000)), 5, ());
  TEST_EQUAL(rest.size(), 3, ());
  // All of it done: its end.
  rest = GetHandOverLine(line, 0, At(1300, 2000));
  TEST_EQUAL(rest.size(), 2, ());
  TEST_LESS(ms::DistanceOnEarth(rest.front(), line.back()), 5, ());
}

// The way back of an out-and-back being nearer to a user away from both does not cut the turn between them.
UNIT_TEST(PhoneRoute_HandOverFarFromAnOutAndBack)
{
  std::vector<ms::LatLon> const outAndBack = {At(0, 0), At(0, 600), At(10, 600), At(10, 0)};
  auto const user = At(90, 400);
  TEST_EQUAL(GetHandOverLine(outAndBack, -1, user), outAndBack, ());
  // 200 m done: to the way out.
  auto rest = GetHandOverLine(outAndBack, 1010, user);
  TEST_EQUAL(rest.size(), 4, ());
  TEST_LESS(ms::DistanceOnEarth(rest.front(), At(0, 400)), 5, ());
  // 300 m left: to the way back.
  rest = GetHandOverLine(outAndBack, 300, user);
  TEST_EQUAL(rest.size(), 2, ());
  TEST_LESS(ms::DistanceOnEarth(rest.front(), At(10, 300)), 5, ());
}
}  // namespace phone_route_tests
