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

// The user asks to try again after the failures were told: at once, from where the user stands, and from the first
// pause again.
UNIT_TEST(RouteRebuild_RetryByTheUser)
{
  RouteRebuild rebuild;
  double now = 0;
  for (size_t i = 0; i < RouteRebuild::kMaxFailures; ++i)
  {
    TEST_EQUAL(rebuild.OnPosition(now, At(i * 60.0), true), Action::Build, (i));
    rebuild.OnBuilt(now, false);
    now += 200;
  }
  TEST_EQUAL(rebuild.OnPosition(now, At(400), true), Action::CouldNotRebuild, ());
  rebuild.Retry();
  TEST(!rebuild.CouldNotRebuild(), ());
  TEST_EQUAL(rebuild.OnPosition(now + 1, At(400), true), Action::Build, ());
  rebuild.OnBuilt(now + 2, false);
  // One failure since the retry: the 30 s pause.
  TEST_EQUAL(rebuild.OnPosition(now + 33, At(460), true), Action::Build, ());
}
// Out of the maps (watchos F14): the first try of a run off the route is built (and "Recalculating" said, as with any
// build); later ones where the position has no map are not started, so nothing is said, each a failure for the
// pauses; once back in the maps a try starts again.
UNIT_TEST(RouteRebuild_OutOfTheMapsToldOnce)
{
  RouteRebuild rebuild;
  TEST_EQUAL(rebuild.OnPosition(0, At(0), true, false /* hasMap */), Action::Build, ());
  rebuild.OnBuilt(1, false);
  size_t builds = 0;
  double now = 1;
  for (int i = 0; i < 10; ++i)
  {
    now += 130;
    builds += rebuild.OnPosition(now, At(100.0 * (i + 1)), true, false) == Action::Build ? 1 : 0;
  }
  TEST_EQUAL(builds, 0, ());
  // Back in the maps, moved on, after the longest pause: built.
  TEST_EQUAL(rebuild.OnPosition(now + 130, At(2000), true, true), Action::Build, ());
  rebuild.OnBuilt(now + 131, false);
  TEST_EQUAL(rebuild.OnPosition(now + 300, At(2200), true, true), Action::Build, ());
}
}  // namespace route_rebuild_tests
