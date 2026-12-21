#include "testing/testing.hpp"

#include "wearable/route_rebuild.hpp"

namespace route_rebuild_tests
{
using wearable::RouteRebuild;
using Action = RouteRebuild::Action;

ms::LatLon At(double northMeters)
{
  return {46.62 + northMeters / 111'320.0, 14.30};
}

// Off the route: a build at once; on the route nothing; one build at a time.
UNIT_TEST(RouteRebuild_OffRouteBuildsOnce)
{
  RouteRebuild rebuild;
  TEST_EQUAL(rebuild.OnPosition(0, At(0), false), Action::None, ());
  TEST_EQUAL(rebuild.OnPosition(1, At(0), true), Action::Build, ());
  TEST(rebuild.IsBuilding(), ());
  TEST_EQUAL(rebuild.OnPosition(2, At(5), true), Action::None, ());
  rebuild.OnBuilt(3, true);
  // Off the new route at once: not before the 10 s pause.
  TEST_EQUAL(rebuild.OnPosition(12, At(10), true), Action::None, ());
  TEST_EQUAL(rebuild.OnPosition(13.5, At(10), true), Action::Build, ());
}

// After failures in a row the pause grows (30, 60, 120 s; 10 s after a route found) and a try waits for 50 m
// moved; then it gives up, once, until the user is back on the route.
UNIT_TEST(RouteRebuild_BacksOffAndGivesUp)
{
  RouteRebuild rebuild;
  double now = 0;
  double north = 0;
  size_t builds = 0;
  for (double const pause : {30.0, 60.0, 120.0, 120.0, 120.0})
  {
    TEST_EQUAL(rebuild.OnPosition(now, At(north), true), Action::Build, (builds));
    ++builds;
    rebuild.OnBuilt(now, false);
    // The pause is not over yet; then over, but the user stood.
    auto const early = rebuild.OnPosition(now + pause - 1, At(north + 100), true);
    TEST_EQUAL(early, Action::None, (pause));
    auto const stood = rebuild.OnPosition(now + pause + 1, At(north + 20), true);
    TEST_EQUAL(stood, Action::None, (pause));
    now += pause + 1;
    north += 60;
  }
  TEST_EQUAL(rebuild.OnPosition(now, At(north), true), Action::Build, ());
  rebuild.OnBuilt(now, false);
  TEST_EQUAL(builds + 1, RouteRebuild::kMaxFailures, ());
  auto const giveUp = rebuild.OnPosition(now + 1, At(north), true);
  TEST_EQUAL(giveUp, Action::GiveUp, ());
  TEST_EQUAL(rebuild.OnPosition(now + 500, At(north + 500), true), Action::None, ());
  TEST(rebuild.HasGivenUp(), ());
  // Back on the route, and off it again: from the start.
  TEST_EQUAL(rebuild.OnPosition(now + 501, At(north), false), Action::None, ());
  TEST_EQUAL(rebuild.OnPosition(now + 502, At(north), true), Action::Build, ());
  rebuild.Reset();
  TEST(!rebuild.IsBuilding(), ());
  TEST_EQUAL(rebuild.OnPosition(now + 503, At(north), true), Action::Build, ());
}
}  // namespace route_rebuild_tests
