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
// moved; after six it tells once that no route was found and goes on trying at the longest pause after 50 m moved,
// as the phone's rebuilds never stop (review 5, P1-2); back on the route it starts anew.
UNIT_TEST(RouteRebuild_BacksOffAndTellsOnce)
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
  TEST(!rebuild.CouldNotRebuild(), ());
  auto const told = rebuild.OnPosition(now + 1, At(north), true);
  TEST_EQUAL(told, Action::CouldNotRebuild, ());
  TEST(rebuild.CouldNotRebuild(), ());
  // Still trying: not while standing, after the longest pause and 50 m moved; told no more.
  TEST_EQUAL(rebuild.OnPosition(now + 500, At(north + 20), true), Action::None, ());
  TEST_EQUAL(rebuild.OnPosition(now + 501, At(north + 60), true), Action::Build, ());
  rebuild.OnBuilt(now + 502, false);
  TEST_EQUAL(rebuild.OnPosition(now + 600, At(north + 200), true), Action::None, ());
  TEST_EQUAL(rebuild.OnPosition(now + 623, At(north + 200), true), Action::Build, ());
  rebuild.OnBuilt(now + 624, true);
  TEST(!rebuild.CouldNotRebuild(), ());
  // Back on the route, and off it again: from the start.
  TEST_EQUAL(rebuild.OnPosition(now + 700, At(north), false), Action::None, ());
  TEST_EQUAL(rebuild.OnPosition(now + 701, At(north), true), Action::Build, ());
  rebuild.Reset();
  TEST(!rebuild.IsBuilding(), ());
  TEST_EQUAL(rebuild.OnPosition(now + 703, At(north), true), Action::Build, ());
}

// Off the route where the watch has no map (run G1: a failed StartPointNotFound, never retried, nothing told): no build
// is tried there, it is told at once and once (NoMap) for "No map here" with Try Again; on a map again a build starts
// at once, its failures counted anew; Try Again builds at the next position, map or not.
UNIT_TEST(RouteRebuild_OutOfTheMapsToldAtOnce)
{
  RouteRebuild rebuild;
  TEST_EQUAL(rebuild.OnPosition(0, At(0), true, false /* hasMap */), Action::CouldNotRebuild, ());
  TEST(rebuild.CouldNotRebuild(), ());
  TEST_EQUAL(rebuild.GetReason(), RouteRebuild::Reason::NoMap, ());
  double now = 0;
  for (int i = 0; i < 10; ++i)
  {
    now += 130;
    TEST_EQUAL(rebuild.OnPosition(now, At(100.0 * (i + 1)), true, false), Action::None, ("nothing tried, told once"));
  }
  TEST(rebuild.CouldNotRebuild(), ());
  // On a map again, at once: no pause, no way to move first.
  TEST_EQUAL(rebuild.OnPosition(now + 1, At(1000), true, true), Action::Build, ());
  TEST(!rebuild.CouldNotRebuild(), ());
  rebuild.OnBuilt(now + 2, false);
  // Then the usual pauses and way moved.
  TEST_EQUAL(rebuild.OnPosition(now + 5, At(1000), true, true), Action::None, ());
  TEST_EQUAL(rebuild.OnPosition(now + 40, At(1100), true, true), Action::Build, ());
  rebuild.OnBuilt(now + 41, false);

  // Out of the maps again: told already.
  TEST_EQUAL(rebuild.OnPosition(now + 50, At(1200), true, false), Action::None, ());
  // Try Again: a build at the next position although there is no map, failing, told again.
  rebuild.Retry();
  TEST(!rebuild.CouldNotRebuild(), ());
  TEST_EQUAL(rebuild.OnPosition(now + 51, At(1200), true, false), Action::Build, ());
  rebuild.OnBuilt(now + 52, false);
  TEST_EQUAL(rebuild.OnPosition(now + 53, At(1200), true, false), Action::CouldNotRebuild, ());
  TEST_EQUAL(rebuild.GetReason(), RouteRebuild::Reason::NoMap, ());

  // Back on the route: all cleared.
  TEST_EQUAL(rebuild.OnPosition(now + 60, At(1200), false, false), Action::None, ());
  TEST(!rebuild.CouldNotRebuild(), ());
}

// Review 9: "No map here" once per time off the route, not at each crossing of the maps' border; a user who was told
// of no route found and walks off the maps sees the reason there is now.
UNIT_TEST(RouteRebuild_NoMapToldOnceOffTheRoute)
{
  RouteRebuild rebuild;
  TEST_EQUAL(rebuild.OnPosition(0, At(0), true, false /* hasMap */), Action::CouldNotRebuild, ());
  double now = 0;
  for (int i = 1; i <= 3; ++i)
  {
    now += 200;
    TEST_EQUAL(rebuild.OnPosition(now, At(200.0 * i), true, true), Action::Build, (i));
    rebuild.OnBuilt(now + 1, false);
    TEST_EQUAL(rebuild.OnPosition(now + 20, At(200.0 * i + 100), true, false), Action::None, (i));
    TEST(!rebuild.CouldNotRebuild(), (i));
  }
  // Back on the route and off it again: told anew.
  TEST_EQUAL(rebuild.OnPosition(now + 30, At(800), false, false), Action::None, ());
  TEST_EQUAL(rebuild.OnPosition(now + 40, At(900), true, false), Action::CouldNotRebuild, ());

  rebuild.Reset();
  for (size_t i = 0; i < RouteRebuild::kMaxFailures; ++i)
  {
    now += 200;
    TEST_EQUAL(rebuild.OnPosition(now, At(100.0 * (i + 1)), true), Action::Build, (i));
    rebuild.OnBuilt(now + 1, false);
  }
  TEST_EQUAL(rebuild.OnPosition(now + 200, At(1000), true), Action::CouldNotRebuild, ());
  TEST_EQUAL(rebuild.OnPosition(now + 210, At(1100), true, false), Action::None, ());
  TEST_EQUAL(rebuild.GetReason(), RouteRebuild::Reason::NoMap, ());
}

// Try Again, then back on the route before a build: the next time off it outside the maps is told, not tried.
UNIT_TEST(RouteRebuild_RetryEndsBackOnTheRoute)
{
  RouteRebuild rebuild;
  TEST_EQUAL(rebuild.OnPosition(0, At(0), true, false), Action::CouldNotRebuild, ());
  rebuild.Retry();
  TEST_EQUAL(rebuild.OnPosition(1, At(0), false, false), Action::None, ());
  TEST_EQUAL(rebuild.OnPosition(60, At(100), true, false), Action::CouldNotRebuild, ());
}

// Failures with a map told as no route found, not "no map".
UNIT_TEST(RouteRebuild_ReasonOfTheFailures)
{
  RouteRebuild rebuild;
  double now = 0;
  for (size_t i = 0; i < RouteRebuild::kMaxFailures; ++i)
  {
    now += 200;
    TEST_EQUAL(rebuild.OnPosition(now, At(100.0 * (i + 1)), true), Action::Build, (i));
    rebuild.OnBuilt(now + 1, false);
  }
  TEST_EQUAL(rebuild.OnPosition(now + 200, At(1000), true), Action::CouldNotRebuild, ());
  TEST_EQUAL(rebuild.GetReason(), RouteRebuild::Reason::NoRoute, ());
}
}  // namespace route_rebuild_tests
