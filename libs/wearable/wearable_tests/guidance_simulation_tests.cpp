#include "testing/testing.hpp"

#include "wearable/wearable_tests/gps_simulator.hpp"

#include "wearable/route_builder.hpp"
#include "wearable/route_follower.hpp"
#include "wearable/wearable_framework.hpp"

#include "base/file_name_utils.hpp"

#include "geometry/mercator.hpp"

#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <vector>

namespace guidance_simulation_tests
{
using namespace routing;
using namespace wearable;
using namespace wearable_tests;

// What the guidance told over a whole simulated way.
struct Run
{
  // The notices of each turn, by its place along the route rounded to 10 m.
  std::map<long, int> m_approaching;
  std::map<long, int> m_turns;
  uint32_t m_maxOffRouteCount = 0;
  bool m_finished = false;
  size_t m_stopsReached = 0;
  size_t m_turnArounds = 0;
  // Positions shown on the route's line, and the farthest one moved there.
  size_t m_snapped = 0;
  double m_maxSnapMeters = 0;
};

Run Follow(std::shared_ptr<Route> const & route, VehicleType type, std::vector<location::GpsInfo> const & fixes)
{
  RouteFollower follower(route, type);
  double const total = route->GetTotalDistanceMeters();
  Run run;
  for (auto const & fix : fixes)
  {
    auto const state = follower.Update(fix);
    run.m_maxOffRouteCount = std::max(run.m_maxOffRouteCount, follower.GetOffRouteCount());
    run.m_finished |= state.m_finished;
    run.m_stopsReached += state.m_stopReached ? 1 : 0;
    run.m_turnArounds += state.m_notice == RouteFollower::Notice::TurnAround ? 1 : 0;
    if (state.m_snapped)
    {
      ++run.m_snapped;
      run.m_maxSnapMeters = std::max(
          run.m_maxSnapMeters,
          mercator::DistanceOnEarth(state.m_shownPoint, mercator::FromLatLon(fix.m_latitude, fix.m_longitude)));
    }
    long const turnAt = std::lround((total - state.m_distanceToEndMeters + state.m_distanceToTurnMeters) / 10);
    if (state.m_notice == RouteFollower::Notice::Approaching)
      ++run.m_approaching[turnAt];
    else if (state.m_notice == RouteFollower::Notice::Turn)
      ++run.m_turns[turnAt];
  }
  return run;
}

// Each turn is told at most once ahead and once at it.
void TestEachTurnOnce(Run const & run)
{
  for (auto const & [at, count] : run.m_approaching)
    TEST_LESS_OR_EQUAL(count, 1, (at * 10));
  for (auto const & [at, count] : run.m_turns)
    TEST_LESS_OR_EQUAL(count, 1, (at * 10));
}

// About 1.1 km north, right for 700 m, left for 500 m: a walk with two turns, along a track.
std::shared_ptr<Route> MakeWalk()
{
  m2::PointD const start = mercator::FromLatLon(53.9, 27.56);
  std::vector<m2::PointD> const points = {start, start + m2::PointD(0, 0.016), start + m2::PointD(0.0063, 0.016),
                                          start + m2::PointD(0.0063, 0.0232)};
  kml::TrackGeometry track;
  for (auto const & point : points)
    track.emplace_back(point, geometry::kDefaultAltitudeMeters);
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<Route> route;
  TEST_EQUAL(builder.BuildTrack(VehicleType::Pedestrian, start, track, route), RouterResultCode::NoError, ());
  return route;
}

UNIT_TEST(GuidanceSimulation_WalkWithNoise)
{
  auto const route = MakeWalk();
  // The saving GPS: a fix every 20 m, drifting up to 6 m.
  GpsSimulation simulation;
  simulation.m_noiseMeters = 6;
  auto const run = Follow(route, VehicleType::Pedestrian, Simulate(*route, simulation));
  TestEachTurnOnce(run);
  // Both turns tapped, the noise never taken for leaving the route, the end reached.
  TEST_EQUAL(run.m_turns.size(), 2, (run.m_turns));
  TEST_LESS(run.m_maxOffRouteCount, 3, ());
  TEST(run.m_finished, ());
  // The drift is never taken for going back; on foot the position is moved onto the route by 10 m at most.
  TEST_EQUAL(run.m_turnArounds, 0, ());
  TEST_GREATER(run.m_snapped, 0, ());
  TEST_LESS_OR_EQUAL(run.m_maxSnapMeters, 10.0, ());
}

UNIT_TEST(GuidanceSimulation_PathBesideTheRoute)
{
  auto const route = MakeWalk();
  // A path 15 m beside the route for 300 m, still matched to it: shown where the user is, not on the route.
  GpsSimulation simulation;
  auto const fixes = Simulate(*route, simulation, {{200, 300, 15}});
  RouteFollower follower(route, VehicleType::Pedestrian);
  for (auto const & fix : fixes)
  {
    auto const state = follower.Update(fix);
    m2::PointD const position = mercator::FromLatLon(fix.m_latitude, fix.m_longitude);
    if (state.m_onRoute && state.m_distanceToEndMeters < route->GetTotalDistanceMeters() - 260 &&
        state.m_distanceToEndMeters > route->GetTotalDistanceMeters() - 460)
    {
      TEST(!state.m_snapped, (state.m_distanceToEndMeters));
      TEST_EQUAL(state.m_shownPoint, position, ());
    }
  }
}

UNIT_TEST(GuidanceSimulation_WalkingBack)
{
  auto const route = MakeWalk();
  // 400 m along the route, then 150 m back along it: one "turn around".
  // The first stretch goes 1.1 km north.
  m2::PointD const start = mercator::FromLatLon(53.9, 27.56);
  m2::PointD const there = start + m2::PointD(0, 0.016 * 400 / 1100);
  GpsSimulation simulation;
  simulation.m_noiseMeters = 4;
  auto fixes = Simulate(std::vector<m2::PointD>{start, there}, 1.4, simulation);
  auto const back = Simulate(std::vector<m2::PointD>{there, start}, 1.4, simulation);
  fixes.insert(fixes.end(), back.begin(), back.begin() + 8);
  auto const run = Follow(route, VehicleType::Pedestrian, fixes);
  TEST_EQUAL(run.m_turnArounds, 1, ());
}

UNIT_TEST(GuidanceSimulation_WalkWithDropouts)
{
  auto const route = MakeWalk();
  // Under trees: a fifth of the fixes lost, the precise GPS's step.
  GpsSimulation simulation;
  simulation.m_stepMeters = 5;
  simulation.m_noiseMeters = 4;
  simulation.m_dropoutShare = 0.2;
  simulation.m_seed = 7;
  auto const run = Follow(route, VehicleType::Pedestrian, Simulate(*route, simulation));
  TestEachTurnOnce(run);
  TEST_EQUAL(run.m_turns.size(), 2, (run.m_turns));
  TEST(run.m_finished, ());
}

UNIT_TEST(GuidanceSimulation_DetourLeavesTheRoute)
{
  auto const route = MakeWalk();
  // 60 m to the side for 200 m on the first stretch: off the route, as a wrong path taken.
  GpsSimulation simulation;
  auto const run = Follow(route, VehicleType::Pedestrian, Simulate(*route, simulation, {{300, 200, 60}}));
  TEST_GREATER_OR_EQUAL(run.m_maxOffRouteCount, 3, ());
}

// A walk of the real map, with the saving GPS's noise: the same over the roads' turns. Turns closer than the
// GPS's step may get no tap of their own: the one before tells them as "then".
UNIT_TEST(GuidanceSimulation_RealMapWalk)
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
  for (uint32_t seed : {1, 2, 3})
  {
    // A route of its own for each walk: a route keeps how far along it the user is.
    std::shared_ptr<Route> route;
    TEST_EQUAL(builder.Build(VehicleType::Pedestrian, mercator::FromLatLon(46.6215, 14.2878),
                             mercator::FromLatLon(46.6307, 14.2586), route),
               RouterResultCode::NoError, ());
    GpsSimulation simulation;
    simulation.m_noiseMeters = 6;
    simulation.m_seed = seed;
    auto const fixes = Simulate(*route, simulation);
    auto const run = Follow(route, VehicleType::Pedestrian, fixes);
    LOG(LINFO,
        ("Seed", seed, "turns tapped", run.m_turns.size(), "ahead", run.m_approaching.size(), "most off-route",
         run.m_maxOffRouteCount, "finished", run.m_finished, "shown on the route", run.m_snapped, "of", fixes.size()));
    TestEachTurnOnce(run);
    TEST_EQUAL(run.m_turnArounds, 0, (seed));
    TEST_LESS_OR_EQUAL(run.m_maxSnapMeters, 10.0, (seed));
    TEST_LESS(run.m_maxOffRouteCount, 3, (seed));
    TEST(run.m_finished, (seed));
  }
}
}  // namespace guidance_simulation_tests
