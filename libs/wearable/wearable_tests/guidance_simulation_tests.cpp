#include "testing/testing.hpp"

#include "wearable/wearable_tests/gps_simulator.hpp"

#include "wearable/guidance.hpp"
#include "wearable/navigation_screen.hpp"
#include "wearable/position_heading.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_follower.hpp"
#include "wearable/route_rebuild.hpp"
#include "wearable/side_panel.hpp"
#include "wearable/wearable_framework.hpp"
#include "wearable/workout_route.hpp"

#include "base/file_name_utils.hpp"

#include "routing/routing_helpers.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <utility>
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
  // The off-route alerts, the returns told, how often the banner came and went.
  size_t m_offRouteAlerts = 0;
  size_t m_backOnRoute = 0;
  size_t m_bannerChanges = 0;
  // Positions shown on the route's line, and the farthest one moved there.
  size_t m_snapped = 0;
  double m_maxSnapMeters = 0;
};

Run Follow(std::shared_ptr<Route> const & route, VehicleType type, std::vector<location::GpsInfo> const & fixes)
{
  RouteFollower follower(route, type);
  double const total = route->GetTotalDistanceMeters();
  Run run;
  bool banner = false;
  for (auto const & fix : fixes)
  {
    auto const state = follower.Update(fix);
    run.m_maxOffRouteCount = std::max(run.m_maxOffRouteCount, follower.GetOffRouteCount());
    run.m_finished |= state.m_finished;
    run.m_stopsReached += state.m_stopReached ? 1 : 0;
    run.m_turnArounds += state.m_notice == RouteFollower::Notice::TurnAround ? 1 : 0;
    run.m_offRouteAlerts += state.m_notice == RouteFollower::Notice::OffRoute ? 1 : 0;
    run.m_backOnRoute += state.m_notice == RouteFollower::Notice::BackOnRoute ? 1 : 0;
    run.m_bannerChanges += state.m_offRoute != banner ? 1 : 0;
    banner = state.m_offRoute;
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

// A walk along a track of these points, from its first one.
std::shared_ptr<Route> MakeTrack(std::vector<m2::PointD> const & points)
{
  kml::TrackGeometry track;
  for (auto const & point : points)
    track.emplace_back(point, geometry::kDefaultAltitudeMeters);
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<Route> route;
  TEST_EQUAL(builder.BuildTrack(VehicleType::Pedestrian, points.front(), track, route), RouterResultCode::NoError, ());
  return route;
}

// A route by the roads through these points, a turn at each: matched forward only, unlike a track.
std::shared_ptr<Route> MakeRoadRoute(std::vector<m2::PointD> const & points, VehicleType type = VehicleType::Pedestrian)
{
  std::vector<m2::PointD> geometry = {points.front()};
  geometry.insert(geometry.end(), points.begin(), points.end());
  std::vector<RouteSegment> segments;
  std::vector<double> times;
  for (size_t i = 1; i < geometry.size(); ++i)
  {
    bool const isLast = i + 1 == geometry.size();
    turns::TurnItem const turn(static_cast<uint32_t>(i), isLast ? turns::PedestrianDirection::ReachedYourDestination
                                                                : turns::PedestrianDirection::None);
    segments.emplace_back(Segment(0, 0, static_cast<uint32_t>(i - 1), true), turn,
                          geometry::PointWithAltitude(geometry[i], geometry::kDefaultAltitudeMeters),
                          RouteSegment::RoadNameInfo());
    times.push_back((times.empty() ? 0 : times.back()) + mercator::DistanceOnEarth(geometry[i - 1], geometry[i]) / 1.4);
  }
  FillSegmentInfo(times, segments);
  auto route = std::make_shared<Route>();
  route->SetGeometry(geometry.begin(), geometry.end());
  route->SetRouteSegments(std::move(segments));
  route->SetRoutingSettings(GetRoutingSettings(type));
  return route;
}

m2::PointD const kWalkStart = mercator::FromLatLon(53.9, 27.56);

// A point some meters east and north of the walk's start.
m2::PointD Offset(double east, double north)
{
  double const perMeter = mercator::MetersToMercator(1);
  return kWalkStart +
         m2::PointD(east * perMeter / std::cos(53.9 * M_PI / 180), north * perMeter / std::cos(53.9 * M_PI / 180));
}

// About 1.1 km north, right for 700 m, left for 500 m: a walk with two turns, along a track.
std::shared_ptr<Route> MakeWalk()
{
  m2::PointD const start = kWalkStart;
  return MakeTrack(
      {start, start + m2::PointD(0, 0.016), start + m2::PointD(0.0063, 0.016), start + m2::PointD(0.0063, 0.0232)});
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
  // The drift is never taken for going back or off the route; on foot the position is moved onto the route by
  // 10 m at most.
  TEST_EQUAL(run.m_turnArounds, 0, ());
  TEST_EQUAL(run.m_offRouteAlerts, 0, ());
  TEST_EQUAL(run.m_bannerChanges, 0, ());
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
  // Told at once and again after a minute (the 200 m take some 2.5 minutes), once back; the banner on and off
  // once.
  TEST_EQUAL(run.m_offRouteAlerts, 2, ());
  TEST_EQUAL(run.m_backOnRoute, 1, ());
  TEST_EQUAL(run.m_bannerChanges, 2, ());
}

UNIT_TEST(GuidanceSimulation_LongDetourRepeatsTheAlert)
{
  // 60 m to the side for 600 m (some 7 minutes): told at once, after a minute, after 2.5 minutes more; back
  // on the route told, the notice of the turn ahead at the next position.
  auto const route = MakeWalk();
  GpsSimulation simulation;
  auto const run = Follow(route, VehicleType::Pedestrian, Simulate(*route, simulation, {{200, 600, 60}}));
  TEST_EQUAL(run.m_offRouteAlerts, 3, ());
  TEST_EQUAL(run.m_backOnRoute, 1, ());
}

UNIT_TEST(GuidanceSimulation_PathAlongTheRouteEdge)
{
  // A path 25 m beside the route for 70 m with the GPS's drift: told once, the banner not flickering.
  auto const route = MakeWalk();
  GpsSimulation simulation;
  simulation.m_noiseMeters = 3;
  auto const run = Follow(route, VehicleType::Pedestrian, Simulate(*route, simulation, {{200, 70, 25}}));
  TEST_EQUAL(run.m_offRouteAlerts, 1, ());
  TEST_LESS_OR_EQUAL(run.m_bannerChanges, 2, ());
}

UNIT_TEST(GuidanceSimulation_StandingBesideTheRoute)
{
  // Resting 25 m from the route for two minutes, the positions jumping about by a few meters: not off it.
  auto const route = MakeWalk();
  RouteFollower follower(route, VehicleType::Pedestrian);
  auto const fixAt = [](m2::PointD const & point, double time)
  {
    location::GpsInfo info;
    ms::LatLon const latLon = mercator::ToLatLon(point);
    info.m_latitude = latLon.m_lat;
    info.m_longitude = latLon.m_lon;
    info.m_timestamp = time;
    info.m_horizontalAccuracy = 5;
    return info;
  };
  follower.Update(fixAt(Offset(0, 100), 0));
  for (int i = 1; i <= 120; ++i)
  {
    auto const state = follower.Update(fixAt(Offset(25 + 3 * std::sin(i), 130 + 3 * std::cos(i * 0.7)), i));
    TEST(!state.m_offRoute, (i));
    TEST_NOT_EQUAL(state.m_notice, RouteFollower::Notice::OffRoute, (i));
  }
}

UNIT_TEST(GuidanceSimulation_InaccuratePositionsTellNothing)
{
  // A minute of positions 60 m off with an accuracy of 60 m (as under trees or in a canyon): not off the route.
  auto const route = MakeWalk();
  GpsSimulation simulation;
  simulation.m_accuracyMeters = 60;
  auto fixes = Simulate(*route, simulation, {{200, 100, 60}});
  fixes.resize(std::min<size_t>(fixes.size(), 20));
  auto const run = Follow(route, VehicleType::Pedestrian, fixes);
  TEST_EQUAL(run.m_offRouteAlerts, 0, ());
  TEST_EQUAL(run.m_bannerChanges, 0, ());
}

UNIT_TEST(GuidanceSimulation_ApproachThenRoute)
{
  // 300 m west and 200 m south of the walk's start: the approach goes north, then east to the start.
  auto const route = MakeWalk();
  auto const approach = MakeTrack({Offset(-300, -200), Offset(-300, 0), kWalkStart});
  Guidance guidance(route, VehicleType::Pedestrian, approach);
  GpsSimulation simulation;
  simulation.m_noiseMeters = 4;
  auto fixes = Simulate(*approach, simulation);
  auto const along = Simulate(*route, simulation);
  fixes.insert(fixes.end(), along.begin(), along.end());

  size_t starts = 0, routeTurns = 0;
  bool finished = false, wasOnApproach = false;
  double lastToStart = std::numeric_limits<double>::max();
  for (auto const & fix : fixes)
  {
    auto const state = guidance.Update(fix);
    starts += state.m_notice == RouteFollower::Notice::RouteStart ? 1 : 0;
    TEST_EQUAL(state.m_routeStarted, state.m_notice == RouteFollower::Notice::RouteStart, ());
    if (state.m_onApproach)
    {
      wasOnApproach = true;
      // The route's progress waits for its start; the way to it shrinks.
      TEST_EQUAL(state.m_completion, 0, ());
      TEST_LESS_OR_EQUAL(state.m_leftMeters, lastToStart + 1, ());
      lastToStart = state.m_leftMeters;
      TEST_EQUAL(starts, 0, ());
      continue;
    }
    routeTurns += state.m_notice == RouteFollower::Notice::Turn ? 1 : 0;
    finished |= state.m_finished;
  }
  TEST(wasOnApproach, ());
  TEST_EQUAL(starts, 1, ());
  // The approach's own turn is not the route's: the route's two turns, then its end.
  TEST_EQUAL(routeTurns, 2, ());
  TEST(finished, ());
  TEST(!guidance.IsOnApproach(), ());
}

// A route from a chosen start planned without a position: the way there comes with the first one, before the guidance
// starts. Without it the user far away was off the route at once.
UNIT_TEST(GuidanceSimulation_LateApproach)
{
  auto const route = MakeWalk();
  auto const approach = MakeTrack({Offset(-300, -200), Offset(-300, 0), kWalkStart});
  GpsSimulation simulation;
  auto fixes = Simulate(*approach, simulation);
  auto const along = Simulate(*route, simulation);
  fixes.insert(fixes.end(), along.begin(), along.end());
  auto const follow = [&fixes](Guidance & guidance)
  {
    size_t starts = 0, off = 0;
    bool finished = false;
    for (auto const & fix : fixes)
    {
      auto const state = guidance.Update(fix);
      starts += state.m_routeStarted ? 1 : 0;
      off += state.m_offRoute ? 1 : 0;
      finished |= state.m_finished;
    }
    return std::tuple(starts, off > 0, finished);
  };

  Guidance without(route, VehicleType::Pedestrian);
  TEST(std::get<1>(follow(without)), ("Off the route"));

  Guidance guidance(route, VehicleType::Pedestrian);
  double const seconds = guidance.GetPlannedArrivalSeconds();
  double const meters = guidance.GetRoute().GetTotalDistanceMeters();
  // No way found from there: the route is as it was.
  guidance.OnApproachBuilt(RouterResultCode::RouteNotFound, nullptr);
  TEST(!guidance.IsOnApproach(), ());
  guidance.OnApproachBuilt(RouterResultCode::NoError, approach);
  TEST(guidance.IsOnApproach(), ());
  TEST_EQUAL(guidance.GetRoute().GetTotalDistanceMeters(), meters, ());
  TEST_ALMOST_EQUAL_ABS(guidance.GetPlannedArrivalSeconds(), seconds + approach->GetTotalTimeSec(), 1.0, ());
  TEST(follow(guidance) == std::tuple(size_t{1}, false, true), ());
}

UNIT_TEST(GuidanceSimulation_StartReachedAnotherWay)
{
  // The approach goes round by the west; the user walks straight to the start instead: the route begins there.
  auto const route = MakeWalk();
  auto const approach = MakeTrack({Offset(-300, -200), Offset(-300, 0), kWalkStart});
  Guidance guidance(route, VehicleType::Pedestrian, approach);
  GpsSimulation simulation;
  auto const fixes = Simulate(std::vector<m2::PointD>{Offset(-300, -200), kWalkStart, Offset(0, 100)}, 1.4, simulation);
  size_t starts = 0;
  for (auto const & fix : fixes)
    starts += guidance.Update(fix).m_notice == RouteFollower::Notice::RouteStart ? 1 : 0;
  TEST_EQUAL(starts, 1, ());
  TEST(!guidance.IsOnApproach(), ());
}

// The user joins the route 300 m after its start from the side, not by its start: the approach ends there and the
// route goes on from that point to its end (C0-1, the first run's U14).
UNIT_TEST(GuidanceSimulation_JoinsTheRouteFromTheSide)
{
  auto const route = MakeWalk();
  auto const approach = MakeTrack({Offset(-200, 300), Offset(-200, 0), kWalkStart});
  Guidance guidance(route, VehicleType::Pedestrian, approach);
  GpsSimulation simulation;
  simulation.m_noiseMeters = 4;
  auto fixes = Simulate(std::vector<m2::PointD>{Offset(-200, 300), Offset(0, 300)}, 1.4, simulation);
  auto const along = Simulate(*route, simulation);
  for (auto const & fix : along)
    if (mercator::DistanceOnEarth(kWalkStart, mercator::FromLatLon(fix.m_latitude, fix.m_longitude)) > 320)
      fixes.push_back(fix);
  bool finished = false;
  double completionAtJoin = -1;
  size_t routeTurns = 0;
  for (auto const & fix : fixes)
  {
    auto const state = guidance.Update(fix);
    if (state.m_onApproach)
      continue;
    if (completionAtJoin < 0)
      completionAtJoin = state.m_completion;
    // Never back to the start: what is left shrinks from the joined point.
    TEST(!guidance.IsOnApproach(), ());
    routeTurns += state.m_notice == RouteFollower::Notice::Turn ? 1 : 0;
    finished |= state.m_finished;
  }
  TEST_GREATER(completionAtJoin, 0.1, ());
  TEST_EQUAL(routeTurns, 2, ());
  TEST(finished, ());
}

// Nowhere near the route, the approach still leads to its far start, also when it crosses the route on the way.
UNIT_TEST(GuidanceSimulation_ApproachAcrossTheRouteStillLeadsToTheStart)
{
  auto const route = MakeWalk();
  auto const approach = MakeTrack({Offset(-300, 300), Offset(100, 300), Offset(100, 0), kWalkStart});
  Guidance guidance(route, VehicleType::Pedestrian, approach);
  GpsSimulation simulation;
  simulation.m_noiseMeters = 4;
  auto const fixes = Simulate(*approach, simulation);
  for (size_t i = 0; i < fixes.size(); ++i)
  {
    auto const state = guidance.Update(fixes[i]);
    m2::PointD const position = mercator::FromLatLon(fixes[i].m_latitude, fixes[i].m_longitude);
    if (mercator::DistanceOnEarth(position, kWalkStart) > 40)
      TEST(state.m_onApproach, (i));
  }
}

// Where the approach ended on the way given (the user's positions), with the completion then; whether the route was
// then walked to its end and finished only there.
struct Entry
{
  bool m_joined = false;
  double m_completion = -1;
  m2::PointD m_at;
};

Entry Enter(Guidance & guidance, std::vector<m2::PointD> const & way)
{
  GpsSimulation simulation;
  simulation.m_noiseMeters = 3;
  Entry entry;
  for (auto const & fix : Simulate(way, 1.4, simulation))
  {
    auto const state = guidance.Update(fix);
    if (state.m_onApproach)
      continue;
    entry = {true, state.m_completion, mercator::FromLatLon(fix.m_latitude, fix.m_longitude)};
    TEST(!state.m_finished, ());
    break;
  }
  return entry;
}

// Then on along the route to its end: finished there, not before.
void WalkOn(Guidance & guidance, std::vector<m2::PointD> const & rest)
{
  GpsSimulation simulation;
  simulation.m_noiseMeters = 3;
  bool finished = false;
  for (auto const & fix : Simulate(rest, 1.4, simulation))
  {
    auto const state = guidance.Update(fix);
    if (state.m_finished && !finished)
      TEST_GREATER(state.m_completion, 0.9, ());
    finished |= state.m_finished;
  }
  TEST(finished, ());
}

// A 2 km loop of four 500 m sides from a car park, the user coming along its last side, the way it comes back on,
// from 300 m before the start: the approach goes on to the start and the whole loop is guided (review 5, P0-1).
UNIT_TEST(GuidanceSimulation_LoopEnteredAlongItsWayBack)
{
  std::vector<m2::PointD> const loop = {kWalkStart, Offset(0, 500), Offset(500, 500), Offset(500, 0), kWalkStart};
  auto const route = MakeTrack(loop);
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(300, 0), kWalkStart}));
  auto const entry = Enter(guidance, {Offset(300, 0), kWalkStart, Offset(0, 50)});
  TEST(entry.m_joined, ());
  TEST_LESS(entry.m_completion, 0.05, ());
  TEST_LESS(mercator::DistanceOnEarth(entry.m_at, kWalkStart), 30, ());
  WalkOn(guidance, {Offset(0, 50), Offset(0, 500), Offset(500, 500), Offset(500, 0), kWalkStart});
}

// An out-and-back of 600 m whose way back runs 10 m beside the way out, within the corridor: joined from the side
// on the way out where the user goes out, not on the way back beside it.
UNIT_TEST(GuidanceSimulation_OutAndBackJoinedOnTheWayOut)
{
  std::vector<m2::PointD> const line = {kWalkStart, Offset(0, 600), Offset(10, 600), Offset(10, 0)};
  auto const route = MakeTrack(line);
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(-200, 300), Offset(-200, 0), kWalkStart}));
  auto const entry = Enter(guidance, {Offset(-200, 300), Offset(0, 300), Offset(0, 400)});
  TEST(entry.m_joined, ());
  // 300 m of 1210 along the way out; on the way back it would be some 0.75.
  TEST_GREATER(entry.m_completion, 0.2, ());
  TEST_LESS(entry.m_completion, 0.35, ());
  WalkOn(guidance, {Offset(0, 400), Offset(0, 600), Offset(10, 600), Offset(10, 0)});
}

// The same out-and-back recovered past its turn (GetResumeLine: the rest of the line from the journaled progress),
// with an approach from the side: joined on the way back, where the user goes.
UNIT_TEST(GuidanceSimulation_OutAndBackJoinedOnTheWayBackAfterARecovery)
{
  std::vector<ms::LatLon> line;
  for (auto const & point : {kWalkStart, Offset(0, 600), Offset(10, 600), Offset(10, 0)})
    line.push_back(mercator::ToLatLon(point));
  kml::TrackGeometry rest;
  for (auto const & latLon : GetResumeLine(line, 700, mercator::ToLatLon(Offset(10, 520))))
    rest.emplace_back(mercator::FromLatLon(latLon), geometry::kDefaultAltitudeMeters);
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<Route> route;
  TEST_EQUAL(builder.BuildTrack(VehicleType::Pedestrian, rest.front().GetPoint(), rest, route),
             RouterResultCode::NoError, ());
  Guidance guidance(route, VehicleType::Pedestrian,
                    MakeTrack({Offset(-200, 300), Offset(-200, 520), rest.front().GetPoint()}));
  auto const entry = Enter(guidance, {Offset(-200, 300), Offset(10, 300), Offset(10, 200)});
  TEST(entry.m_joined, ());
  TEST_GREATER(entry.m_completion, 0.3, ());
  WalkOn(guidance, {Offset(10, 200), Offset(10, 0)});
}

// A figure-8 crossing at its start: a 1.2 km lobe west, then a 1.2 km lobe east. Entered along the west lobe's last
// side toward the start: the approach goes on to the start, the west lobe is not skipped, and the crossing in the
// middle is not the end.
UNIT_TEST(GuidanceSimulation_FigureEightEnteredAlongItsMiddle)
{
  std::vector<m2::PointD> const eight = {kWalkStart,        Offset(0, 300), Offset(-300, 300),
                                         Offset(-300, 0),   kWalkStart,     Offset(0, -300),
                                         Offset(300, -300), Offset(300, 0), kWalkStart};
  auto const route = MakeTrack(eight);
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(-200, 0), kWalkStart}));
  auto const entry = Enter(guidance, {Offset(-200, 0), kWalkStart, Offset(0, 50)});
  TEST(entry.m_joined, ());
  TEST_LESS(entry.m_completion, 0.05, ());
  WalkOn(guidance, {Offset(0, 50), Offset(0, 300), Offset(-300, 300), Offset(-300, 0), kWalkStart, Offset(0, -300),
                    Offset(300, -300), Offset(300, 0), kWalkStart});
}

// A switchback up a slope 200 m after the start: legs of 300 m east, west and east 15 m apart, all within the corridor
// of the middle one. Walking west on the middle leg joins it, not the first leg beside it going the other way; walking
// east there joins the first leg, the first that goes that way.
UNIT_TEST(GuidanceSimulation_SwitchbackJoinedOnTheLegWalked)
{
  std::vector<m2::PointD> const zigzag = {Offset(-200, 0), Offset(300, 0),  Offset(300, 15), Offset(0, 15),
                                          Offset(0, 30),   Offset(300, 30), Offset(300, 300)};
  double total = 0;
  for (size_t i = 1; i < zigzag.size(); ++i)
    total += mercator::DistanceOnEarth(zigzag[i - 1], zigzag[i]);
  auto const approach = [] { return MakeTrack({Offset(150, -200), Offset(-200, -200), Offset(-200, 0)}); };
  {
    Guidance guidance(MakeTrack(zigzag), VehicleType::Pedestrian, approach());
    auto const entry = Enter(guidance, {Offset(250, 120), Offset(250, 15), Offset(50, 15)});
    TEST(entry.m_joined, ());
    double const along = entry.m_completion * total;
    TEST_GREATER(along, 515, (along));
    TEST_LESS(along, 815, (along));
  }
  {
    Guidance guidance(MakeTrack(zigzag), VehicleType::Pedestrian, approach());
    auto const entry = Enter(guidance, {Offset(50, 120), Offset(50, 15), Offset(250, 15)});
    TEST(entry.m_joined, ());
    TEST_LESS(entry.m_completion * total, 500, ());
  }
}

// The route joined from the side some 20 m before its turn: the turn is told rather than the start, and the route
// still starts there, once, for the workout that waits for it (review 5, P1-1).
UNIT_TEST(GuidanceSimulation_RouteStartsWithATurnDueThere)
{
  auto const route = MakeTrack({kWalkStart, Offset(0, 300), Offset(300, 300)});
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(-100, 255), Offset(-100, 0), kWalkStart}));
  GpsSimulation simulation;
  size_t starts = 0;
  auto const way = std::vector<m2::PointD>{Offset(-100, 255), Offset(0, 275), Offset(0, 300), Offset(300, 300)};
  for (auto const & fix : Simulate(way, 1.4, simulation))
  {
    auto const state = guidance.Update(fix);
    if (!state.m_routeStarted)
      continue;
    ++starts;
    TEST(!state.m_onApproach, ());
    TEST_EQUAL(state.m_notice, RouteFollower::Notice::Turn, (state.m_distanceToTurnMeters));
  }
  TEST_EQUAL(starts, 1, ());
}

// An out-and-back of 1 km whose way back, 200 m east of the way out, ends 200 m from its start (another bus stop),
// entered along its way back: not joined there, which would arrive at once; on to the start (review 5 follow-up).
UNIT_TEST(GuidanceSimulation_OutAndBackEndingAwayEnteredOnItsWayBack)
{
  auto const route = MakeTrack({kWalkStart, Offset(0, 1000), Offset(200, 1000), Offset(200, 0)});
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(400, 300), Offset(400, 0), kWalkStart}));
  auto const entry = Enter(guidance, {Offset(400, 300), Offset(200, 300), Offset(200, 0), kWalkStart, Offset(0, 50)});
  TEST(entry.m_joined, ());
  TEST_LESS(entry.m_completion, 0.05, ());
  TEST_LESS(mercator::DistanceOnEarth(entry.m_at, kWalkStart), 30, ());
}

// A straight route of 5 km joined from the side 4 km along: joined there, the way before it not walked.
UNIT_TEST(GuidanceSimulation_LongStraightRouteJoinedFarAlong)
{
  auto const route = MakeTrack({kWalkStart, Offset(0, 5000)});
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(-150, 4000), Offset(-150, 0), kWalkStart}));
  auto const entry = Enter(guidance, {Offset(-150, 4000), Offset(0, 4000), Offset(0, 4100)});
  TEST(entry.m_joined, ());
  TEST_GREATER(entry.m_completion, 0.75, ());
}

// A trail winding east, 1.6 times longer than the straight line, joined from the side halfway: joined there.
UNIT_TEST(GuidanceSimulation_WindingTrailJoinedMidway)
{
  std::vector<m2::PointD> trail;
  for (int i = 0; i <= 20; ++i)
    trail.push_back(Offset(100 * i, i % 2 == 0 ? 0 : 120));
  auto const route = MakeTrack(trail);
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(1000, -200), Offset(0, -200), kWalkStart}));
  auto const entry = Enter(guidance, {Offset(1000, -200), Offset(1000, 0), Offset(1050, 60), Offset(1100, 120)});
  TEST(entry.m_joined, ());
  TEST_GREATER(entry.m_completion, 0.45, ());
}

// The turn panel (wearable::screen::IsTurnPanelDue), decided by the guidance for both watches: for 8 s from its first
// state (the first instruction) and from the approaching notice ("in 250 m…"), by the positions' clock; else within
// 60 m of the turn on foot (150 m by bicycle).
UNIT_TEST(GuidanceSimulation_TurnPanelDue)
{
  // 600 m north, then right.
  auto const route = MakeTrack({kWalkStart, Offset(0, 600), Offset(300, 600)});
  Guidance guidance(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  simulation.m_stepMeters = 1.4;
  double first = -1;
  std::optional<double> approachingAt;
  for (auto const & fix : Simulate(*route, simulation))
  {
    auto const state = guidance.Update(fix);
    if (first < 0)
      first = fix.m_timestamp;
    if (state.m_notice == RouteFollower::Notice::Approaching || state.m_notice == RouteFollower::Notice::Turn)
      approachingAt = fix.m_timestamp;
    if (state.m_completion > 0.95)
      break;
    double const sinceTold = approachingAt ? fix.m_timestamp - *approachingAt : fix.m_timestamp - first;
    bool const told = sinceTold < screen::kTurnToldSeconds;
    bool const close = state.m_distanceToTurnMeters <= screen::kCloseTurnWalkMeters;
    if (state.m_distanceToTurnMeters > 0)
      TEST_EQUAL(state.m_isTurnPanelDue, told || close, (fix.m_timestamp - first, state.m_distanceToTurnMeters));
  }
  TEST(approachingAt, ());
}

// The out-and-back of 600 m whose way back runs 10 m beside the way out, entered at (10, 450) heading south, on its
// way back: not joined there (760 m along, 450 m from the start: the 2x+200 m rule let it in), on to the start
// (review 6 P1-2).
UNIT_TEST(GuidanceSimulation_OutAndBackEnteredOnItsWayBackFarOut)
{
  auto const route = MakeTrack({kWalkStart, Offset(0, 600), Offset(10, 600), Offset(10, 0)});
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(200, 450), Offset(200, 0), kWalkStart}));
  auto const entry = Enter(guidance, {Offset(200, 470), Offset(10, 470), Offset(10, 0), kWalkStart, Offset(0, 50)});
  TEST(entry.m_joined, ());
  TEST_LESS(entry.m_completion, 0.05, ());
}

// A route up one bank of a river to a bridge 2.5 km on and back down the other, entered from the side on its first
// bank 1 km up: joined there (the 2x+200 m rule refused such joins on the far bank and on a switchback).
UNIT_TEST(GuidanceSimulation_RiverRouteJoinedOnItsFirstBank)
{
  auto const route = MakeTrack({kWalkStart, Offset(0, 2500), Offset(300, 2500), Offset(300, 0)});
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(-200, 1000), Offset(-200, 0), kWalkStart}));
  auto const entry = Enter(guidance, {Offset(-200, 1000), Offset(0, 1000), Offset(0, 1100)});
  TEST(entry.m_joined, ());
  TEST_GREATER(entry.m_completion, 0.15, ());
}

// A round loop of 2 km entered from the side at 55 % of it: not joined (the second half of a loop), on to its start.
UNIT_TEST(GuidanceSimulation_RoundLoopEnteredPastItsHalf)
{
  auto const route = MakeTrack({kWalkStart, Offset(0, 500), Offset(500, 500), Offset(500, 0), kWalkStart});
  // 55 % is 1100 m along: on the third side, 400 m before its corner at (500, 0).
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(700, 400), Offset(700, -100), kWalkStart}));
  auto const entry = Enter(
      guidance, {Offset(700, 400), Offset(500, 400), Offset(500, 300), Offset(500, 0), kWalkStart, Offset(0, 50)});
  TEST(entry.m_joined, ());
  TEST_LESS(entry.m_completion, 0.05, ());
}

// The notice at a turn tells it too (review 6 P1-7): a fast bicycle hears the turn 150-250 m before it, and the panel
// shows those 8 s. Here at 10 m/s the turn is passed 3 s after its notice; the next is 300 m on, far, and the panel
// stays for the rest of the 8 s.
UNIT_TEST(GuidanceSimulation_TurnPanelAfterTheNoticeAtATurn)
{
  auto const route = MakeTrack({kWalkStart, Offset(0, 600), Offset(300, 600), Offset(300, 1200)});
  Guidance guidance(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  simulation.m_stepMeters = 5;
  simulation.m_speedMps = 10;
  double first = -1;
  std::optional<double> toldAt;
  size_t dueByTheTurnNotice = 0;
  for (auto const & fix : Simulate(*route, simulation))
  {
    auto const state = guidance.Update(fix);
    if (first < 0)
      first = toldAt.emplace(fix.m_timestamp);
    bool const isTurn = state.m_notice == RouteFollower::Notice::Turn;
    if (isTurn || state.m_notice == RouteFollower::Notice::Approaching)
      toldAt = fix.m_timestamp;
    if (state.m_completion > 0.95)
      break;
    bool const told = fix.m_timestamp - *toldAt < screen::kTurnToldSeconds;
    bool const close = state.m_distanceToTurnMeters <= screen::kCloseTurnWalkMeters;
    TEST_EQUAL(state.m_isTurnPanelDue, told || close, (fix.m_timestamp - first, state.m_distanceToTurnMeters));
    dueByTheTurnNotice +=
        state.m_isTurnPanelDue && !close && fix.m_timestamp - first >= screen::kTurnToldSeconds ? 1 : 0;
  }
  TEST_GREATER(dueByTheTurnNotice, 0, ());
}

// The position jumps 100 m off the route and stays there (the GPS back at a new place while the user waits): off the
// route at once, with the way back in what is left, not after moving on (watchos F7). Within the GPS's drift it waits
// as before.
UNIT_TEST(GuidanceSimulation_JumpOffTheRouteStanding)
{
  auto const route = MakeWalk();
  Guidance guidance(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  double last = 0;
  for (auto const & fix : Simulate(std::vector<m2::PointD>{kWalkStart, Offset(0, 300)}, 1.4, simulation))
  {
    TEST(!guidance.Update(fix).m_offRoute, ());
    last = fix.m_timestamp;
  }
  location::GpsInfo info;
  auto const away = mercator::ToLatLon(Offset(100, 300));
  info.m_latitude = away.m_lat;
  info.m_longitude = away.m_lon;
  info.m_horizontalAccuracy = 5;
  info.m_timestamp = last + 3;
  auto const state = guidance.Update(info);
  TEST(state.m_offRoute, ());
  TEST(state.m_rebuilds || route->IsTrack(), ());
  TEST_GREATER(state.m_leftMeters, state.m_distanceToEndMeters + 90, ());
  TEST_EQUAL(state.m_notice, RouteFollower::Notice::OffRoute, ());
  // 30 m off: drift or a path beside, waited for as before.
  Guidance near(MakeWalk(), VehicleType::Pedestrian);
  for (auto const & fix : Simulate(std::vector<m2::PointD>{kWalkStart, Offset(0, 300)}, 1.4, simulation))
    near.Update(fix);
  auto const beside = mercator::ToLatLon(Offset(30, 300));
  info.m_latitude = beside.m_lat;
  info.m_longitude = beside.m_lon;
  TEST(!near.Update(info).m_offRoute, ());
}

// A short straight route, 250 m end to end: no round however near its ends are, joined from the side past its half
// (the round rule looked only at the ends, review 6 follow-up). A round of the same ends still refuses its second half
// (GuidanceSimulation_OutAndBackEndingAwayEnteredOnItsWayBack).
UNIT_TEST(GuidanceSimulation_ShortStraightRouteJoinedPastItsHalf)
{
  auto const route = MakeTrack({kWalkStart, Offset(0, 250)});
  Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(-150, 180), Offset(-150, 0), kWalkStart}));
  auto const entry = Enter(guidance, {Offset(-150, 180), Offset(0, 180), Offset(0, 230)});
  TEST(entry.m_joined, ());
  TEST_GREATER(entry.m_completion, 0.6, ());
}

// A recovered navigation as both watches take it again (Navigator's resume): the rest of its line from the journaled
// progress (GetResumeLine), from the user, with no approach to the line's first point (C0-1).
Guidance Recover(std::vector<m2::PointD> const & line, double passedMeters, m2::PointD const & user)
{
  std::vector<ms::LatLon> latLons;
  for (auto const & point : line)
    latLons.push_back(mercator::ToLatLon(point));
  kml::TrackGeometry track;
  for (auto const & latLon : GetResumeLine(latLons, passedMeters, mercator::ToLatLon(user)))
    track.emplace_back(mercator::FromLatLon(latLon), geometry::kDefaultAltitudeMeters);
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<Route> route;
  TEST_EQUAL(builder.BuildTrack(VehicleType::Pedestrian, user, track, route), RouterResultCode::NoError, ());
  return Guidance(route, VehicleType::Pedestrian);
}

// After the recovery the user walks on to the finish: guided there and arriving, never sent back to a start.
void WalkToTheEnd(Guidance & guidance, std::vector<m2::PointD> const & rest, size_t expectedTurns)
{
  GpsSimulation simulation;
  simulation.m_noiseMeters = 4;
  bool finished = false;
  size_t turns = 0;
  for (auto const & fix : Simulate(rest, 1.4, simulation))
  {
    auto const state = guidance.Update(fix);
    TEST(!state.m_onApproach, ());
    TEST(state.m_notice != RouteFollower::Notice::TurnAround, ());
    turns += state.m_notice == RouteFollower::Notice::Turn ? 1 : 0;
    finished |= state.m_finished;
  }
  TEST(finished, ());
  TEST_EQUAL(turns, expectedTurns, ());
}

std::vector<m2::PointD> const kWalkLine = {kWalkStart, kWalkStart + m2::PointD(0, 0.016),
                                           kWalkStart + m2::PointD(0.0063, 0.016),
                                           kWalkStart + m2::PointD(0.0063, 0.0232)};

UNIT_TEST(GuidanceSimulation_RecoveredInTheMiddleOfARoute)
{
  // Killed 600 m along the first leg.
  auto guidance = Recover(kWalkLine, 600, Offset(0, 600));
  WalkToTheEnd(guidance, {Offset(0, 600), kWalkLine[1], kWalkLine[2], kWalkLine[3]}, 2);
}

UNIT_TEST(GuidanceSimulation_RecoveredInTheMiddleOfATrack)
{
  // Killed on the second leg, after the first turn, 5 m beside the line.
  m2::PointD const user =
      kWalkLine[1] + (kWalkLine[2] - kWalkLine[1]) * 0.5 + m2::PointD(0, mercator::MetersToMercator(5));
  double const passed =
      mercator::DistanceOnEarth(kWalkLine[0], kWalkLine[1]) + mercator::DistanceOnEarth(kWalkLine[1], kWalkLine[2]) / 2;
  auto guidance = Recover(kWalkLine, passed, user);
  WalkToTheEnd(guidance, {user, kWalkLine[2], kWalkLine[3]}, 1);
}

UNIT_TEST(GuidanceSimulation_RecoveredInTheMiddleOfALoop)
{
  // A 2 km loop of four 500 m sides, killed at the far corner: on to the start, which ends it.
  std::vector<m2::PointD> const loop = {kWalkStart, Offset(0, 500), Offset(500, 500), Offset(500, 0), kWalkStart};
  auto guidance = Recover(loop, 1000, Offset(500, 500));
  WalkToTheEnd(guidance, {Offset(500, 500), Offset(500, 0), kWalkStart}, 1);
}

// watchos-2 N1: 200 m along the route, 27 km away and back to the route, killed there; Continue; on to the finish:
// guided forward and arriving, not to a start behind.
UNIT_TEST(GuidanceSimulation_RecoveredAfterAFarDetour)
{
  auto const route = MakeWalk();
  Guidance guidance(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  simulation.m_noiseMeters = 4;
  auto fixes = Simulate(std::vector<m2::PointD>{kWalkStart, Offset(0, 200)}, 1.4, simulation);
  auto const detour =
      Simulate(std::vector<m2::PointD>{Offset(0, 200), Offset(27000, 200), Offset(0, 260)}, 15, simulation);
  fixes.insert(fixes.end(), detour.begin(), detour.end());
  double passed = 0;
  for (auto const & fix : fixes)
  {
    auto const state = guidance.Update(fix);
    passed = route->GetTotalDistanceMeters() - state.m_distanceToEndMeters;
  }
  auto recovered = Recover(kWalkLine, passed, Offset(0, 260));
  WalkToTheEnd(recovered, {Offset(0, 260), kWalkLine[1], kWalkLine[2], kWalkLine[3]}, 2);
}

// The notices told in the first seconds of a guidance (Guidance::kQuietSeconds) and after them.
struct QuietRun
{
  size_t m_earlyApproaching = 0;
  size_t m_earlyTurns = 0;
  size_t m_laterApproaching = 0;
  size_t m_laterTurns = 0;
};

QuietRun RunQuiet(Guidance & guidance, std::vector<location::GpsInfo> const & fixes)
{
  QuietRun run;
  double first = -1;
  for (auto const & fix : fixes)
  {
    auto const state = guidance.Update(fix);
    if (first < 0)
      first = fix.m_timestamp;
    bool const early = fix.m_timestamp - first < Guidance::kQuietSeconds;
    if (state.m_notice == RouteFollower::Notice::Approaching)
      ++(early ? run.m_earlyApproaching : run.m_laterApproaching);
    else if (state.m_notice == RouteFollower::Notice::Turn)
      ++(early ? run.m_earlyTurns : run.m_laterTurns);
  }
  return run;
}

// A route rebuilt from the user that turns four times within its first 60 m (wearos-2 N3: four prompts in 6 s): the
// first turn is spoken with its "then", each close turn after it, already shown as the "then" before, comes as a short
// tap; no turn is silent (review 5 follow-up). The turn after them is told in full as usual.
UNIT_TEST(GuidanceSimulation_CloseTurnsAfterARerouteAsTaps)
{
  auto const route = MakeTrack(
      {kWalkStart, Offset(0, 10), Offset(20, 10), Offset(20, 30), Offset(0, 30), Offset(0, 300), Offset(300, 300)});
  Guidance guidance(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  simulation.m_stepMeters = 1.4;
  size_t spoken = 0, brief = 0, turns = 0;
  double first = -1;
  for (auto const & fix : Simulate(*route, simulation))
  {
    auto const state = guidance.Update(fix);
    if (first < 0)
      first = fix.m_timestamp;
    if (state.m_notice != RouteFollower::Notice::Turn)
    {
      TEST(!state.m_isBrief, ());
      continue;
    }
    ++turns;
    // Its own side's tap always (review 6 P1-3): the side is told with a brief turn too.
    TEST(state.m_turn != turns::CarDirection::None || state.m_pedestrianTurn != turns::PedestrianDirection::None, ());
    if (fix.m_timestamp - first >= Guidance::kQuietSeconds)
    {
      TEST(!state.m_isBrief, ());
      continue;
    }
    (state.m_isBrief ? brief : spoken) += 1;
  }
  TEST_EQUAL(turns, 5, ());
  TEST_EQUAL(spoken, 1, ());
  TEST_GREATER_OR_EQUAL(brief, 1, ());
}

// A first notice ("in 200 m turn right") is spoken without its "then": the turn after it is not taken as told by it.
// With positions 45 m apart the notice at the first turn falls between two of them; the second turn's is then spoken
// in full, not left brief (review 6 P1-3).
UNIT_TEST(GuidanceSimulation_ThenOfAnApproachingIsNotTold)
{
  // Right 220 m on, then left 15 m after it.
  auto const route = MakeTrack({kWalkStart, Offset(0, 220), Offset(15, 220), Offset(15, 400)});
  Guidance guidance(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  simulation.m_stepMeters = 45;
  simulation.m_speedMps = 30;
  size_t brief = 0, turns = 0;
  for (auto const & fix : Simulate(*route, simulation))
  {
    auto const state = guidance.Update(fix);
    turns += state.m_notice == RouteFollower::Notice::Turn ? 1 : 0;
    brief += state.m_isBrief ? 1 : 0;
  }
  TEST_GREATER(turns, 0, ());
  TEST_EQUAL(brief, 0, ());
}

// A turn 10 m on, told at once, then the next one 200 m after it, whose first notice comes within the first seconds:
// that one is left out, the burst after a reroute (wearos-2 N3); its notice at the turn comes.
std::vector<m2::PointD> const kTurnThenFar = {Offset(0, 0), Offset(0, 10), Offset(200, 10), Offset(200, 300)};

UNIT_TEST(GuidanceSimulation_QuietAfterAReroute)
{
  auto const route = MakeTrack(kTurnThenFar);
  Guidance guidance(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  simulation.m_stepMeters = 1.4;
  auto const run = RunQuiet(guidance, Simulate(*route, simulation));
  TEST_EQUAL(run.m_earlyTurns, 1, ());
  TEST_EQUAL(run.m_earlyApproaching, 0, ());
  TEST_EQUAL(run.m_laterTurns, 1, ());
}

// The same after an approach rebuilt from the user well after the guidance began: the quiet seconds start again.
UNIT_TEST(GuidanceSimulation_QuietAfterAnApproachRebuild)
{
  auto const route = MakeWalk();
  auto const approach = MakeTrack({Offset(-300, -400), Offset(-300, 0), kWalkStart});
  Guidance guidance(route, VehicleType::Pedestrian, approach);
  GpsSimulation simulation;
  simulation.m_stepMeters = 1.4;
  auto fixes = Simulate(std::vector<m2::PointD>{Offset(-300, -400), Offset(-300, -370)}, 1.4, simulation);
  for (auto const & fix : fixes)
    guidance.Update(fix);
  // Strayed to the east: the new approach turns 10 m on, then 200 m after it.
  std::vector<m2::PointD> const way = {Offset(-200, -400), Offset(-200, -390), Offset(0, -390), Offset(0, -100)};
  guidance.OnApproachBuilt(RouterResultCode::NoError, MakeTrack({way[0], way[1], way[2], way[3], kWalkStart}));
  auto later = Simulate(way, 1.4, simulation);
  for (auto & fix : later)
    fix.m_timestamp += fixes.back().m_timestamp + 60;
  auto const run = RunQuiet(guidance, later);
  TEST_EQUAL(run.m_earlyTurns, 1, ());
  TEST_EQUAL(run.m_earlyApproaching, 0, ());
}

// Which positions off the way build a new one (both watches only act on it): off the approach always, a new approach
// from there; off a track or a trail never, the way back to it is shown (review 5, core first). A route by the roads,
// rebuilt off it, is checked on the real map (GuidanceSimulation_RealMapWalk).
UNIT_TEST(GuidanceSimulation_WhichWayOffIsRebuilt)
{
  auto const route = MakeWalk();
  GpsSimulation simulation;
  auto const away = Simulate(std::vector<m2::PointD>{Offset(-100, -400), Offset(-100, -700)}, 1.4, simulation);
  {
    Guidance guidance(route, VehicleType::Pedestrian, MakeTrack({Offset(-300, -200), Offset(-300, 0), kWalkStart}));
    bool rebuilds = false;
    for (auto const & fix : away)
    {
      auto const state = guidance.Update(fix);
      TEST_EQUAL(state.m_rebuilds, state.m_offRoute, ());
      rebuilds |= state.m_rebuilds;
    }
    TEST(rebuilds, ());
  }
  {
    Guidance guidance(route, VehicleType::Pedestrian);
    bool offRoute = false;
    for (auto const & fix :
         Simulate(std::vector<m2::PointD>{kWalkStart, Offset(0, 200), Offset(300, 200)}, 1.4, simulation))
    {
      auto const state = guidance.Update(fix);
      TEST(!state.m_rebuilds, ());
      offRoute |= state.m_offRoute;
    }
    TEST(offRoute, ());
  }
}

UNIT_TEST(GuidanceSimulation_FailedApproachRebuildKeepsTheApproach)
{
  auto const route = MakeWalk();
  auto const approach = MakeTrack({Offset(-300, -200), Offset(-300, 0), kWalkStart});
  Guidance guidance(route, VehicleType::Pedestrian, approach);

  // No way found from where the user strayed: the last approach still leads to the start, not the route's finish.
  guidance.OnApproachBuilt(RouterResultCode::RouteNotFound, nullptr);
  TEST(guidance.IsOnApproach(), ());
  TEST_EQUAL(guidance.GetApproach(), approach.get(), ());

  // Away from the kept approach, the user is told so, and is never taken as on the route or past its start.
  GpsSimulation simulation;
  auto const fixes = Simulate(std::vector<m2::PointD>{Offset(-100, -400), Offset(-100, -600)}, 1.4, simulation);
  bool toldOff = false;
  for (auto const & fix : fixes)
  {
    auto const state = guidance.Update(fix);
    TEST(state.m_onApproach, ());
    TEST(!state.m_onRoute, ());
    TEST_EQUAL(state.m_completion, 0, ());
    TEST_NOT_EQUAL(state.m_notice, RouteFollower::Notice::RouteStart, ());
    // Once told, the banner stays while the user is still away.
    TEST(!toldOff || state.m_offRoute, ());
    toldOff |= state.m_offRoute;
  }
  TEST(toldOff, ());
  TEST(guidance.IsOnApproach(), ());

  // A build stopped (by Cancel or its deadline) keeps the approach as well.
  guidance.OnApproachBuilt(RouterResultCode::Cancelled, nullptr);
  TEST_EQUAL(guidance.GetApproach(), approach.get(), ());

  auto const rebuilt = MakeTrack({Offset(-200, -200), Offset(-200, 0), kWalkStart});
  guidance.OnApproachBuilt(RouterResultCode::NoError, rebuilt);
  TEST_EQUAL(guidance.GetApproach(), rebuilt.get(), ());

  // Built with no approach: the user is near the start, the route begins here.
  guidance.OnApproachBuilt(RouterResultCode::NoError, nullptr);
  TEST(!guidance.IsOnApproach(), ());
}

UNIT_TEST(GuidanceSimulation_RejoinAheadOnAnOutAndBack)
{
  // 600 m north and back 15 m east of the way there: off the way there to the east, the way back is nearer,
  // but the point to rejoin is ahead on the way there.
  auto const route = MakeTrack({kWalkStart, Offset(0, 600), Offset(15, 600), Offset(15, 0)});
  RouteFollower follower(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  auto const fixes =
      Simulate(std::vector<m2::PointD>{kWalkStart, Offset(0, 300), Offset(40, 330), Offset(40, 400)}, 1.4, simulation);
  bool checked = false;
  for (auto const & fix : fixes)
  {
    auto const state = follower.Update(fix);
    if (!state.m_offRoute)
      continue;
    checked = true;
    // On the way there (x of the start), ahead of 300 m.
    TEST_LESS(std::abs(state.m_rejoinPoint.x - kWalkStart.x), std::abs(Offset(5, 0).x - kWalkStart.x), ());
    TEST_GREATER(state.m_rejoinPoint.y, Offset(0, 250).y, ());
    TEST_GREATER_OR_EQUAL(state.m_rejoinBearing, 0, ());
  }
  TEST(checked, ());
}

location::GpsInfo FixAt(m2::PointD const & point, double time)
{
  location::GpsInfo info;
  ms::LatLon const latLon = mercator::ToLatLon(point);
  info.m_latitude = latLon.m_lat;
  info.m_longitude = latLon.m_lon;
  info.m_timestamp = time;
  info.m_horizontalAccuracy = 5;
  return info;
}

// The way back's seconds a meter without a pace: the route's own average.
double AverageSecondsPerMeter(Route const & route)
{
  return route.GetTotalTimeSec() / route.GetTotalDistanceMeters();
}

UNIT_TEST(GuidanceSimulation_LeftOnTheRoute)
{
  // On the route what is left is the route's own, as before the way back counted.
  auto const route = MakeWalk();
  Guidance guidance(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  simulation.m_noiseMeters = 6;
  for (auto const & fix : Simulate(*route, simulation))
  {
    auto const state = guidance.Update(fix);
    TEST(!state.m_offRoute, ());
    TEST_EQUAL(state.m_leftMeters, state.m_distanceToEndMeters, ());
    TEST_EQUAL(state.m_leftSeconds, state.m_timeToEndSeconds, ());
  }
}

// A walk 100 m beside the route and back to it, at the route's own speed: the user's position on the walk.
std::vector<location::GpsInfo> BesideAndBack(Route const & route)
{
  GpsSimulation simulation;
  double const speed = route.GetTotalDistanceMeters() / route.GetTotalTimeSec();
  return Simulate(std::vector<m2::PointD>{kWalkStart, Offset(0, 300), Offset(100, 400), Offset(100, 600),
                                          Offset(0, 700), Offset(0, 1000)},
                  speed, simulation);
}

UNIT_TEST(GuidanceSimulation_LeftBesideTheRoute)
{
  // 100 m beside the route: the way back to the point to rejoin it, plus the route from there.
  auto const route = MakeWalk();
  double const total = route->GetTotalDistanceMeters();
  Guidance guidance(route, VehicleType::Pedestrian);
  bool checked = false;
  for (auto const & fix : BesideAndBack(*route))
  {
    auto const state = guidance.Update(fix);
    m2::PointD const position = mercator::FromLatLon(fix.m_latitude, fix.m_longitude);
    // On the 100 m beside the first stretch, the route's own numbers are those of where it was left, 300 m
    // and more behind.
    if (!state.m_offRoute || position.x < Offset(99, 0).x || position.y < Offset(0, 420).y)
      continue;
    checked = true;
    double const along = (position.y - kWalkStart.y) / (Offset(0, 1).y - kWalkStart.y);
    TEST_ALMOST_EQUAL_ABS(state.m_rejoinDistanceMeters, 100.0, 5.0, ());
    TEST_ALMOST_EQUAL_ABS(state.m_leftMeters, 100 + total - along, 20.0, (along));
    TEST_GREATER(state.m_leftMeters, state.m_distanceToEndMeters - (along - 300), ());
    double const rest = guidance.GetSeconds(state.m_rejoinRouteMeters, total);
    TEST_ALMOST_EQUAL_ABS(state.m_leftSeconds, state.m_rejoinDistanceMeters * AverageSecondsPerMeter(*route) + rest,
                          1e-6, ());
  }
  TEST(checked, ());
}

// The panel has the way to the route from the first position off it, the way back to it once that is sure.
UNIT_TEST(GuidanceSimulation_MetersToRouteShown)
{
  auto const route = MakeWalk();
  Guidance guidance(route, VehicleType::Pedestrian);
  size_t notSure = 0, sure = 0;
  for (auto const & fix : BesideAndBack(*route))
  {
    auto const state = guidance.Update(fix);
    double const meters = state.m_offRoute ? state.m_rejoinDistanceMeters : state.m_distanceToRouteMeters;
    TEST_EQUAL(state.m_metersToRouteShown.has_value(), (!state.m_onRoute || state.m_offRoute) && meters >= 10,
               (fix.m_timestamp));
    if (!state.m_metersToRouteShown)
      continue;
    ++(state.m_offRoute ? sure : notSure);
    TEST_EQUAL(*state.m_metersToRouteShown, meters, (fix.m_timestamp));
  }
  TEST_GREATER(notSure, 0, ());
  TEST_GREATER(sure, 0, ());
}

// Back along a route by the roads the matching, which goes forward only, soon takes the user for off it: on the line
// itself that is no "0 m" to the route (the last recheck on Wear OS), nor going forward again there.
UNIT_TEST(GuidanceSimulation_NoMetersToRouteOnTheLine)
{
  std::vector<m2::PointD> line;
  for (int i = 0; i <= 20; ++i)
    line.push_back(Offset(0, 20 * i));
  Guidance guidance(MakeRoadRoute(line), VehicleType::Pedestrian);
  GpsSimulation simulation;
  simulation.m_stepMeters = 1.6;
  size_t off = 0;
  for (auto const & fix : Simulate({Offset(0, 0), Offset(0, 200), Offset(0, 60), Offset(0, 300)}, 1.6, simulation))
  {
    auto const state = guidance.Update(fix);
    off += state.m_isOffRouteShown ? 1 : 0;
    TEST(!state.m_metersToRouteShown, (fix.m_timestamp));
  }
  TEST_GREATER(off, 0, ());
}

// To the route past the approach, then along it the other way, which does not join it: how far the way is that is near
// at every position, with nothing else to show.
UNIT_TEST(GuidanceSimulation_MetersToRouteShownOnTheApproach)
{
  auto const route = MakeTrack({Offset(0, 0), Offset(0, 1000)});
  auto const approach = MakeTrack({Offset(-300, 500), Offset(-300, 0), Offset(0, 0)});
  Guidance guidance(route, VehicleType::Pedestrian, approach);
  GpsSimulation simulation;
  simulation.m_stepMeters = 2;
  std::vector<m2::PointD> const way = {Offset(-300, 500), Offset(-300, 400), Offset(-12, 400), Offset(-12, 100)};
  size_t onApproach = 0, notSure = 0, sure = 0, nearRoute = 0;
  for (auto const & fix : Simulate(way, 1.4, simulation))
  {
    auto const state = guidance.Update(fix);
    TEST(state.m_onApproach, (fix.m_timestamp));
    bool const isOnApproach = state.m_onRoute && !state.m_offRoute;
    TEST_EQUAL(state.m_metersToRouteShown.has_value(), !isOnApproach, (fix.m_timestamp));
    if (isOnApproach)
    {
      ++onApproach;
    }
    else if (state.m_offRoute)
    {
      ++sure;
      TEST_EQUAL(*state.m_metersToRouteShown, state.m_rejoinDistanceMeters, ());
    }
    else if (*state.m_metersToRouteShown == state.m_distanceToRouteMeters)
    {
      ++notSure;
    }
    else
    {
      ++nearRoute;
      TEST_LESS(*state.m_metersToRouteShown, 21, (fix.m_timestamp));
    }
  }
  TEST_GREATER(onApproach, 0, ());
  TEST_GREATER(notSure, 0, ());
  TEST_GREATER(sure, 0, ());
  // More than the 23 s seen empty.
  TEST_GREATER(nearRoute, 100, ());
}

// Along the trail the way it was come by and back again, while the approach leads the other way (the last recheck on
// watchOS): on the trail the user is about to join it, neither off the way nor going the wrong way, and joins it soon
// after turning to go along it, not only once past all the way gone against it.
UNIT_TEST(GuidanceSimulation_AlongTheTrailAgainstTheApproach)
{
  auto const route = MakeTrack({Offset(0, 0), Offset(0, 1000)});
  for (double const beside : {0, 8})
  {
    for (double const stepMeters : {1.4, 5.0})
    {
      // To the trail, then back along it to its start.
      auto const approach = MakeTrack({Offset(-100, 700), Offset(beside, 700), Offset(beside, 300), Offset(-100, 300),
                                       Offset(-100, 0), Offset(0, 0)});
      Guidance guidance(route, VehicleType::Pedestrian, approach);
      GpsSimulation simulation;
      simulation.m_stepMeters = stepMeters;
      double const against = 60;
      std::vector<m2::PointD> const way = {Offset(-100, 700), Offset(beside, 700), Offset(beside, 700 - against),
                                           Offset(beside, 900)};
      double joinedAfter = -1;
      for (auto const & fix : Simulate(way, 1.4, simulation))
      {
        double const gone = (fix.m_timestamp - 1'800'000'000) * 1.4;
        auto const state = guidance.Update(fix);
        TEST(!state.m_wrongWay && state.m_notice != RouteFollower::Notice::TurnAround, (beside, stepMeters, gone));
        if (gone > 100)
          TEST(!state.m_metersToRouteShown, (beside, stepMeters, gone, *state.m_metersToRouteShown));
        if (!state.m_onApproach)
        {
          TEST_EQUAL(state.m_notice, RouteFollower::Notice::RouteStart, ());
          joinedAfter = gone - 100 - against;
          break;
        }
      }
      TEST(joinedAfter > 0 && joinedAfter < 25, (beside, stepMeters, joinedAfter));
    }
  }
}

// Back along the approach just past the trail it crosses: on the trail nothing is told, past it once.
UNIT_TEST(GuidanceSimulation_TurnAroundHeldAtTheTrail)
{
  auto const route = MakeTrack({Offset(0, 0), Offset(0, 1000)});
  auto const approach = MakeTrack({Offset(-200, 300), Offset(200, 300), Offset(200, 0), Offset(0, 0)});
  Guidance guidance(route, VehicleType::Pedestrian, approach);
  GpsSimulation simulation;
  simulation.m_stepMeters = 2;
  std::vector<m2::PointD> const way = {Offset(-200, 300), Offset(25, 300), Offset(-150, 300)};
  size_t told = 0;
  for (auto const & fix : Simulate(way, 1.4, simulation))
  {
    auto const state = guidance.Update(fix);
    double const fromTrail = (fix.m_timestamp - 1'800'000'000) * 1.4 - 250;
    TEST(state.m_onApproach, (fromTrail));
    if (state.m_notice == RouteFollower::Notice::TurnAround)
    {
      ++told;
      TEST(state.m_wrongWay, (fromTrail));
      TEST_GREATER(fromTrail, 15, ());
    }
    if (fromTrail > 25)
      TEST(state.m_wrongWay && told == 1, (fromTrail, told));
  }
}

// Turned back right after a turn (the last recheck on watchOS: the arrow and the map went on forward for 26 s, turning
// once more the wrong way on the way): 10 m past it and back, without the GPS's course and with it, the turn left and
// sharp. They turn with the user soon after, then only with the route's turn, never forward again.
void TestTurnedBackAfterATurn(bool isTrack)
{
  double constexpr kLeg = 150;
  double constexpr kPast = 10;
  for (double const turn : {-80, -130, 100})
  {
    double const out = turn * M_PI / 180;
    auto const past = [&](double meters) { return Offset(meters * std::sin(out), kLeg + meters * std::cos(out)); };
    std::vector<m2::PointD> const line = {Offset(0, 0), Offset(0, kLeg), past(kLeg)};
    std::vector<m2::PointD> const walk = {Offset(0, 0), Offset(0, kLeg), past(kPast), Offset(0, kLeg), Offset(0, 50)};
    for (double const stepMeters : {1.4, 5.0, 7.0})
    {
      for (bool const hasGpsCourse : {false, true})
      {
        Guidance guidance(isTrack ? MakeTrack(line) : MakeRoadRoute(line), VehicleType::Pedestrian);
        PositionHeading heading;
        heading.SetOuting(true);
        GpsSimulation simulation;
        simulation.m_stepMeters = stepMeters;
        double turnedAfter = -1;
        double way = 0;
        for (auto fix : Simulate(walk, 1.4, simulation))
        {
          double const gone = (fix.m_timestamp - 1'800'000'000) * 1.4;
          double const back = gone - kLeg - kPast;
          double const userCourse = fix.m_bearing;
          if (!hasGpsCourse)
            fix.m_bearing = fix.m_speed = -1;
          heading.OnFix(fix.m_latitude, fix.m_longitude, fix.m_horizontalAccuracy, fix.m_bearing, fix.m_speed,
                        fix.m_timestamp);
          auto const state = guidance.Update(fix);
          for (double wait = 0; wait < stepMeters / 1.4 - 0.1; wait += 0.2)
          {
            heading.Advance(fix.m_timestamp + wait);
            // None keeps the last one, as PositionMarker does.
            if (double const course = heading.GetWayCourse(state.m_routeBearing); course >= 0)
              way = course;
            if (back < 0.1)
              continue;
            double const off = std::abs(std::remainder(way - userCourse, 360.0));
            if (turnedAfter < 0 && off < 45)
              turnedAfter = back;
            // At the turn itself, passed back, a position may still be matched to the other side of it: with a sharp
            // one and no course of the GPS, until the positions tell it.
            if (turnedAfter >= 0 && std::abs(back - kPast) > 7 + stepMeters)
              TEST_LESS(off, turn == -130 && !hasGpsCourse ? 135 : 90,
                        (turn, stepMeters, hasGpsCourse, isTrack, back, way));
          }
        }
        TEST(turnedAfter >= 0 && turnedAfter <= (hasGpsCourse ? 10 + stepMeters : 10 + 2 * stepMeters),
             (turn, stepMeters, hasGpsCourse, isTrack, turnedAfter));
      }
    }
  }
}

UNIT_TEST(GuidanceSimulation_WayCourseTurnedBackAfterATurn)
{
  TestTurnedBackAfterATurn(true /* isTrack */);
  TestTurnedBackAfterATurn(false /* isTrack */);
}

// The way's course over a walk, a fix each `step` meters and second, without the GPS's course or with it: `check` gets
// the meters gone, the user's own course and the way's.
template <typename Check>
void WalkWayCourse(std::vector<std::shared_ptr<Route>> const & routes, double const changeAtMeters,
                   std::vector<m2::PointD> const & walk, double step, Check && check, bool hasGpsCourse = false,
                   double noiseMeters = 0)
{
  std::optional<Guidance> guidance;
  guidance.emplace(routes.front(), VehicleType::Pedestrian);
  bool isChanged = routes.size() == 1;
  PositionHeading heading;
  heading.SetOuting(true);
  GpsSimulation simulation;
  simulation.m_stepMeters = step;
  simulation.m_noiseMeters = noiseMeters;
  double way = -1;
  for (auto fix : Simulate(walk, step, simulation))
  {
    double const gone = (fix.m_timestamp - 1'800'000'000) * step;
    if (!isChanged && gone >= changeAtMeters)
    {
      isChanged = true;
      guidance.emplace(routes.back(), VehicleType::Pedestrian);
    }
    double const userCourse = fix.m_bearing;
    if (!hasGpsCourse)
      fix.m_bearing = fix.m_speed = -1;
    // The session says so all the while, on both watches.
    heading.SetMoving(true, fix.m_timestamp);
    heading.OnFix(fix.m_latitude, fix.m_longitude, fix.m_horizontalAccuracy, fix.m_bearing, fix.m_speed,
                  fix.m_timestamp);
    auto const state = guidance->Update(fix);
    for (double wait = 0; wait < 0.9; wait += 0.2)
    {
      heading.Advance(fix.m_timestamp + wait);
      if (double const course = heading.GetWayCourse(state.m_routeBearing); course >= 0)
        way = course;
      if (way >= 0)
        check(gone, userCourse, way);
    }
  }
}

// The last recheck's P3-1 on Wear OS: a step of the line to the side, as long as a road is wide, and the short piece to
// the road where a rebuilt route begins turned the arrow and the map across the way for some seconds and back.
UNIT_TEST(GuidanceSimulation_WayCourseOverShortPieces)
{
  for (bool const isTrack : {false, true})
  {
    auto const make = [isTrack](std::vector<m2::PointD> const & line)
    { return isTrack ? MakeTrack(line) : MakeRoadRoute(line); };
    for (double const side : {3, 5, -6})
    {
      std::vector<m2::PointD> const line = {Offset(0, 0), Offset(0, 100), Offset(side, 100), Offset(side, 250)};
      // Straight on, as people walk, and by the line itself.
      for (auto const & walk :
           {std::vector<m2::PointD>{Offset(0, 0), Offset(0, 90), Offset(side, 110), Offset(side, 200)},
            std::vector<m2::PointD>{Offset(0, 0), Offset(0, 100), Offset(side, 100), Offset(side, 200)}})
      {
        WalkWayCourse({make(line)}, 0, walk, 1.6, [&](double gone, double, double way)
        { TEST_LESS(std::abs(std::remainder(way, 360.0)), 20, (isTrack, side, gone, way)); });
      }

      // Rebuilt under way: to the road aside, then on, or back.
      for (double const end : {300, -100})
      {
        auto const rebuilt = make({Offset(0, 100), Offset(side, 100), Offset(side, end)});
        WalkWayCourse({make({Offset(0, 0), Offset(0, 90)}), rebuilt}, 100, {Offset(0, 0), Offset(0, 160)}, 1.6,
                      [&](double gone, double, double way)
        { TEST_LESS(std::abs(std::remainder(way, 360.0)), 30, (isTrack, side, end, gone, way)); });
      }
    }
  }
}

// The way's course turns at the route's corners themselves, at once: not some meters before and after them, the map
// standing across both streets meanwhile (the recheck on watchOS after 2f0a9748).
UNIT_TEST(GuidanceSimulation_WayCourseAtCorners)
{
  auto const bearing = [](m2::PointD const & a, m2::PointD const & b)
  { return std::atan2(b.x - a.x, b.y - a.y) * 180 / M_PI; };
  auto const past = [](double degrees, double meters)
  { return Offset(meters * std::sin(degrees * M_PI / 180), 100 + meters * std::cos(degrees * M_PI / 180)); };

  std::vector<std::vector<m2::PointD>> lines;
  for (double const turn : {45, 90, -90, 130})
    lines.push_back({Offset(0, 0), past(0, 0), past(turn, 100)});
  // A path's switchbacks, 18 m each. No more of them: without the GPS's course two steps of the positions the same way
  // tell it, and there are none here; held a minute, it is gone.
  std::vector<m2::PointD> switchbacks = {Offset(0, 0), Offset(0, 100)};
  for (int i = 1; i <= 4; ++i)
    switchbacks.push_back(Offset(i % 2 ? 17 : 0, 100 + 5 * i));
  switchbacks.push_back(Offset(0, 200));
  lines.push_back(switchbacks);

  for (auto const & line : lines)
  {
    for (bool const isTrack : {false, true})
    {
      for (bool const hasGpsCourse : {false, true})
      {
        for (double const step : {1.4, 5.0})
        {
          WalkWayCourse({isTrack ? MakeTrack(line) : MakeRoadRoute(line)}, 0, line, step,
                        [&](double gone, double, double way)
          {
            double from = 0;
            for (size_t i = 1; i < line.size(); ++i)
            {
              double const to = from + mercator::DistanceOnEarth(line[i - 1], line[i]);
              // The positions come a step apart, and a few meters past a switchback its legs are as near.
              if (gone > from + 3 + step && gone < to - 1)
                TEST_LESS(std::abs(std::remainder(way - bearing(line[i - 1], line[i]), 360.0)), 5,
                          (line.size(), i, isTrack, hasGpsCourse, step, gone, way));
              from = to;
            }
          }, hasGpsCourse);
        }
      }
    }
  }
}

// A bend is gone round smoothly, by no step the eye takes for a corner.
UNIT_TEST(GuidanceSimulation_WayCourseRoundABend)
{
  double constexpr kRadius = 30;
  std::vector<m2::PointD> line = {Offset(0, 0), Offset(0, 50)};
  for (double degrees = 10; degrees <= 90; degrees += 10)
  {
    double const angle = degrees * M_PI / 180;
    line.push_back(Offset(kRadius * (1 - std::cos(angle)), 50 + kRadius * std::sin(angle)));
  }
  line.push_back(Offset(100, 80));
  double last = 0;
  WalkWayCourse({MakeRoadRoute(line)}, 0, line, 1.4, [&](double gone, double, double way)
  {
    double const turned = std::remainder(way - last, 360.0);
    TEST(turned > -3 && turned < 15, (gone, last, way));
    last = way;
  });
  TEST_ALMOST_EQUAL_ABS(last, 90.0, 2.0, ());
}

// Straight on where the route turns: on the line, and on the side the route turns to, where the position comes to the
// new street. The map does not stay turned along the street not taken, also without the GPS's course.
UNIT_TEST(GuidanceSimulation_WayCoursePastATurn)
{
  std::vector<m2::PointD> const line = {Offset(0, 0), Offset(0, 100), Offset(100, 100)};
  for (double const beside : {0, 4})
  {
    for (bool const hasGpsCourse : {false, true})
    {
      for (double const step : {1.4, 5.0})
      {
        for (double const noise : {0, 3})
        {
          double turnedMeters = 0, last = 0;
          WalkWayCourse({MakeRoadRoute(line)}, 0, {Offset(beside, 0), Offset(beside, 200)}, step,
                        [&](double gone, double, double way)
          {
            if (std::abs(std::remainder(way, 360.0)) > 20)
              turnedMeters += gone - last;
            last = gone;
          }, hasGpsCourse, noise);
          TEST_LESS(turnedMeters, 9 + 2 * step, (beside, hasGpsCourse, step, noise));
          if (beside == 0 && noise == 0)
            TEST_EQUAL(turnedMeters, 0, (hasGpsCourse, step));
        }
      }
    }
  }
}

// The last recheck's P3-3 on Wear OS: against the route along a road that bends, then forward again, the route rebuilt
// about the turn, and over a step of the line: once the arrow goes forward it never points back.
UNIT_TEST(GuidanceSimulation_WayCourseForwardAgain)
{
  auto const make = [](bool isTrack, std::vector<m2::PointD> const & line)
  { return isTrack ? MakeTrack(line) : MakeRoadRoute(line); };
  double constexpr kTurnedAt = 150;
  double constexpr kStepAt = kTurnedAt - 48;
  for (double const bend : {-7, 0, 7})
  {
    // Down the road, its step to the side included.
    auto const road = [bend](double north) { return Offset(bend * std::sin(north / 45), north); };
    m2::PointD const side = Offset(-8, 0) - Offset(0, 0);
    auto const addDown = [&](double from, double to, std::vector<m2::PointD> & line)
    {
      for (double north = from; north > kStepAt; north -= 15)
        line.push_back(road(north));
      line.insert(line.end(), {road(kStepAt), road(kStepAt) + side, road(to) + side});
    };
    std::vector<m2::PointD> line, walk;
    addDown(260, -20, line);
    for (double north = 60; north < kTurnedAt; north += 15)
      walk.push_back(road(north));
    double toTurn = 0;
    for (size_t i = 1; i < walk.size(); ++i)
      toTurn += mercator::DistanceOnEarth(walk[i - 1], walk[i]);
    toTurn += mercator::DistanceOnEarth(walk.back(), road(kTurnedAt));
    addDown(kTurnedAt, 0, walk);

    for (bool const isTrack : {false, true})
    {
      for (double const rebuiltAfter : {-30, -10, -3, 0, 3, 8, 14})
      {
        std::vector<m2::PointD> rebuilt;
        addDown(kTurnedAt - std::abs(rebuiltAfter), -20, rebuilt);
        bool isForward = false;
        WalkWayCourse({make(isTrack, line), make(isTrack, rebuilt)}, toTurn + rebuiltAfter, walk, 1.6,
                      [&](double gone, double userCourse, double way)
        {
          if (gone < toTurn + 1)
            return;
          double const off = std::abs(std::remainder(way - userCourse, 360.0));
          isForward = isForward || off < 45;
          if (isForward)
            TEST_LESS(off, 120, (isTrack, bend, rebuiltAfter, gone - toTurn, way));
        });
        TEST(isForward, (isTrack, bend, rebuiltAfter));
      }
    }
  }
}

// The last recheck's P2-1 on Wear OS: against the route for a minute, the route rebuilt meanwhile, then forward again
// along the line, straight and round a bend: the arrow turns with the user each time, by the positions alone.
UNIT_TEST(GuidanceSimulation_WayCourseTurnsBackAndForward)
{
  double constexpr kSpeed = 1.4;
  double constexpr kOut = 100, kBack = 85;
  for (double const bend : {0, 7})
  {
    auto const road = [bend](double north) { return Offset(bend * std::sin(north / 45), north); };
    auto const add = [&](double from, double to, std::vector<m2::PointD> & line)
    {
      double const step = from < to ? 5 : -5;
      for (double north = from; std::abs(north - from) <= std::abs(to - from); north += step)
        line.push_back(road(north));
    };
    std::vector<m2::PointD> line, walk;
    add(0, 300, line);
    add(0, kOut, walk);
    add(kOut - 5, kOut - kBack, walk);
    add(kOut - kBack + 5, 250, walk);
    auto const length = [&](double north)
    {
      double result = 0;
      for (double at = 0; at < north; at += 5)
        result += mercator::DistanceOnEarth(road(at), road(at + 5));
      return result;
    };
    double const turnedBack = length(kOut);
    double const turnedForward = 2 * turnedBack - length(kOut - kBack);
    for (bool const isTrack : {false, true})
    {
      // Rebuilt some way back, right about the turn forward and after it.
      for (double const rebuiltAt : {-60, -30, -5, 0, 5, 10})
      {
        std::vector<m2::PointD> rebuilt;
        add(5 * std::round((kOut - kBack + std::abs(rebuiltAt)) / 5), 300, rebuilt);
        double backAfter = -1, forwardAfter = -1;
        auto const make = [&](std::vector<m2::PointD> const & points)
        { return isTrack ? MakeTrack(points) : MakeRoadRoute(points); };
        WalkWayCourse({make(line), make(rebuilt)}, turnedForward + rebuiltAt, walk, kSpeed,
                      [&](double gone, double userCourse, double way)
        {
          bool const isWithUser = std::abs(std::remainder(way - userCourse, 360.0)) < 45;
          if (gone > turnedForward + 1)
          {
            if (forwardAfter < 0 && isWithUser)
              forwardAfter = (gone - turnedForward) / kSpeed;
            if (forwardAfter >= 0)
              TEST(isWithUser, (isTrack, bend, rebuiltAt, gone - turnedForward, way));
          }
          else if (gone > turnedBack + 1 && backAfter < 0 && isWithUser)
          {
            backAfter = (gone - turnedBack) / kSpeed;
          }
        });
        TEST(backAfter >= 0 && backAfter <= 10, (isTrack, bend, rebuiltAt, backAfter));
        TEST(forwardAfter >= 0 && forwardAfter <= 10, (isTrack, bend, rebuiltAt, forwardAfter));
      }
    }
  }
}

UNIT_TEST(GuidanceSimulation_LeftAtTheUsersFlatPace)
{
  // With a pace learned, the way back is at the user's pace on flat ground: here twice the router's time.
  auto const route = MakeWalk();
  double const total = route->GetTotalDistanceMeters();
  PersonalPace pace;
  pace.SetRoute({0, total}, {200, 200}, {0, route->GetTotalTimeSec()});
  PersonalPace::Bands bands;
  bands[PersonalPace::GetBand(0)] = {100000, 200000};
  pace.SetBands(bands);
  Guidance guidance(route, VehicleType::Pedestrian);
  guidance.SetPace(std::move(pace));
  TEST_ALMOST_EQUAL_ABS(guidance.GetPace()->GetFlatSecondsPerMeter(), 2 * AverageSecondsPerMeter(*route), 0.01, ());
  bool checked = false;
  for (auto const & fix : BesideAndBack(*route))
  {
    auto const state = guidance.Update(fix);
    if (!state.m_offRoute || state.m_rejoinDistanceMeters < 50)
      continue;
    checked = true;
    // The pace goes on learning on the route: the factor as it is now.
    TEST_ALMOST_EQUAL_ABS(state.m_leftSeconds,
                          state.m_rejoinDistanceMeters * guidance.GetPace()->GetFlatSecondsPerMeter() +
                              guidance.GetSeconds(state.m_rejoinRouteMeters, total),
                          1e-6, ());
  }
  TEST(checked, ());
}

UNIT_TEST(GuidanceSimulation_LeftBackOnTheRoute)
{
  // Back on the route after the 100 m beside it: the route's own numbers again, the arrival not earlier by a
  // jump: it moves only by the difference between the way back in a straight line and the way walked.
  auto const route = MakeWalk();
  Guidance guidance(route, VehicleType::Pedestrian);
  std::optional<double> lastArrival;
  double firstArrival = 0, maxEarlier = 0;
  bool wasOff = false, isBack = false;
  double latest = 0, earliest = std::numeric_limits<double>::max();
  for (auto const & fix : BesideAndBack(*route))
  {
    auto const state = guidance.Update(fix);
    double const arrival = fix.m_timestamp + state.m_leftSeconds;
    if (!lastArrival)
      firstArrival = arrival;
    if (wasOff && lastArrival)
    {
      // A step of 20 m takes some 15 s: the arrival moves by less than that between two positions.
      TEST_GREATER(arrival, *lastArrival - 15, (fix.m_timestamp, state.m_offRoute));
      maxEarlier = std::max(maxEarlier, *lastArrival - arrival);
      latest = std::max(latest, arrival);
      earliest = std::min(earliest, arrival);
    }
    wasOff |= state.m_offRoute;
    if (wasOff && !state.m_offRoute)
    {
      isBack = true;
      TEST_EQUAL(state.m_leftMeters, state.m_distanceToEndMeters, ());
      TEST_EQUAL(state.m_leftSeconds, state.m_timeToEndSeconds, ());
    }
    lastArrival = arrival;
  }
  TEST(wasOff, ());
  TEST(isBack, ());
  LOG(LINFO, ("Arrival off the route and back: from", earliest - firstArrival, "to", latest - firstArrival,
              "s after the arrival before leaving; at most", maxEarlier, "s earlier from a position to the next"));
}

UNIT_TEST(GuidanceSimulation_LeftFarAway)
{
  // 300 m along the route, then 27 km east of it, as a GPS coming back far away (F8: "350 m left" while 27 km
  // away): what is left counts the 27 km.
  auto const route = MakeWalk();
  double const total = route->GetTotalDistanceMeters();
  Guidance guidance(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  double time = 0;
  for (auto const & fix : Simulate(std::vector<m2::PointD>{kWalkStart, Offset(0, 300)}, 1.4, simulation))
  {
    guidance.Update(fix);
    time = fix.m_timestamp;
  }
  RouteFollower::State state;
  for (int i = 1; i <= 30; ++i)
    state = guidance.Update(FixAt(Offset(27000 + i, 300), time + i));
  TEST(state.m_offRoute, ());
  // The route's own: what was left where it was left.
  TEST_ALMOST_EQUAL_ABS(state.m_distanceToEndMeters, total - 300, 25.0, ());
  TEST_GREATER(state.m_rejoinDistanceMeters, 26500.0, ());
  TEST_ALMOST_EQUAL_ABS(state.m_leftMeters, state.m_rejoinDistanceMeters + total - state.m_rejoinRouteMeters, 1e-6, ());
  TEST_GREATER(state.m_leftMeters, 26500.0, ());
  TEST_GREATER(state.m_leftSeconds, 26500 * AverageSecondsPerMeter(*route), ());
  LOG(LINFO, ("27 km away: left", state.m_leftMeters, "m", state.m_leftSeconds, "s; the route's own",
              state.m_distanceToEndMeters, "m", state.m_timeToEndSeconds, "s"));
}

UNIT_TEST(GuidanceSimulation_LeftOffTheApproach)
{
  // On the approach, 500 m west of it: "to the start" counts the way back to the approach and its rest
  // (F8: "To the start 9.4 km" beside a banner of 27.8 km).
  auto const route = MakeWalk();
  auto const approach = MakeTrack({Offset(-300, -200), Offset(-300, 0), kWalkStart});
  double const approachTotal = approach->GetTotalDistanceMeters();
  Guidance guidance(route, VehicleType::Pedestrian, approach);
  GpsSimulation simulation;
  double time = 0;
  for (auto const & fix : Simulate(std::vector<m2::PointD>{Offset(-300, -200), Offset(-300, -100)}, 1.4, simulation))
  {
    auto const state = guidance.Update(fix);
    TEST(state.m_onApproach, ());
    TEST_EQUAL(state.m_leftMeters, state.m_distanceToEndMeters, ());
    time = fix.m_timestamp;
  }
  RouteFollower::State state;
  for (int i = 1; i <= 30; ++i)
    state = guidance.Update(FixAt(Offset(-800 - i, -100), time + i));
  TEST(state.m_onApproach, ());
  TEST(state.m_offRoute, ());
  TEST_GREATER(state.m_rejoinDistanceMeters, 450.0, ());
  TEST_ALMOST_EQUAL_ABS(state.m_leftMeters, state.m_rejoinDistanceMeters + approachTotal - state.m_rejoinRouteMeters,
                        1e-6, ());
  // More than the approach's own rest and than the straight way to the start.
  TEST_GREATER(state.m_leftMeters, state.m_distanceToEndMeters + 400, ());
  TEST_GREATER(state.m_leftMeters, mercator::DistanceOnEarth(Offset(-830, -100), kWalkStart), ());
  TEST_GREATER(state.m_leftSeconds, state.m_timeToEndSeconds, ());
  LOG(LINFO, ("Off the approach: to the start", state.m_leftMeters, "m", state.m_leftSeconds, "s; the approach's own",
              state.m_distanceToEndMeters, "m"));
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
    TEST_EQUAL(run.m_offRouteAlerts, 0, (seed));
    TEST_EQUAL(run.m_bannerChanges, 0, (seed));
    TEST_LESS_OR_EQUAL(run.m_maxSnapMeters, 10.0, (seed));
    TEST_LESS(run.m_maxOffRouteCount, 3, (seed));
    TEST(run.m_finished, (seed));
  }

  // Off a route by the roads for sure, a new one is built (GuidanceSimulation_WhichWayOffIsRebuilt).
  std::shared_ptr<Route> route;
  TEST_EQUAL(builder.Build(VehicleType::Pedestrian, mercator::FromLatLon(46.6215, 14.2878),
                           mercator::FromLatLon(46.6307, 14.2586), route),
             RouterResultCode::NoError, ());
  TEST(!route->IsTrack(), ());
  Guidance guidance(route, VehicleType::Pedestrian);
  auto const start = route->GetPoly().GetPoints().front();
  bool rebuilds = false;
  for (auto const & fix :
       Simulate(std::vector<m2::PointD>{start, start + m2::PointD(0.004, -0.004)}, 1.4, GpsSimulation()))
  {
    auto const state = guidance.Update(fix);
    TEST_EQUAL(state.m_rebuilds, state.m_offRoute, ());
    rebuilds |= state.m_rebuilds;
  }
  TEST(rebuilds, ());
}
// Standing exactly on the chosen point arrives at the first position there, with no step after it (watchos F15: the
// core arrives; the watches dropped a position that came while the last one was being guided).
UNIT_TEST(GuidanceSimulation_ArrivesStandingOnThePin)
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
  std::shared_ptr<Route> route;
  // The pin of watchos F15.
  auto const pin = mercator::FromLatLon(46.61832, 14.30997);
  TEST_EQUAL(builder.Build(VehicleType::Pedestrian, mercator::FromLatLon(46.6215, 14.3078), pin, route),
             RouterResultCode::NoError, ());
  Guidance guidance(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  simulation.m_stepMeters = 5;
  double last = 0;
  for (auto const & fix : Simulate(*route, simulation))
  {
    auto const state = guidance.Update(fix);
    last = fix.m_timestamp;
    TEST(!state.m_finished, ());
    if (state.m_distanceToEndMeters < 32)
      break;
  }
  location::GpsInfo info;
  auto const latLon = mercator::ToLatLon(pin);
  info.m_latitude = latLon.m_lat;
  info.m_longitude = latLon.m_lon;
  info.m_horizontalAccuracy = 5;
  info.m_timestamp = last + 20;
  TEST(guidance.Update(info).m_finished, ());
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
double DistanceToLine(std::vector<m2::PointD> const & line, m2::PointD const & point)
{
  double nearest = std::numeric_limits<double>::max();
  for (size_t i = 1; i < line.size(); ++i)
  {
    m2::ParametrizedSegment<m2::PointD> const segment(line[i - 1], line[i]);
    nearest = std::min(nearest, mercator::DistanceOnEarth(point, segment.ClosestPointTo(point)));
  }
  return nearest;
}

// A trail north from its start, its approach from far off to the west; the user comes 60 m from the side to the trail
// 570 m in and walks on along it.
struct JoinFromThePark
{
  std::shared_ptr<Route> m_route;
  std::vector<location::GpsInfo> m_fixes;

  JoinFromThePark()
  {
    std::vector<m2::PointD> trail;
    for (int i = 0; i <= 50; ++i)
      trail.push_back(Offset(i % 2 == 0 ? 0 : 15, 100 * i));
    m_route = MakeTrack(trail);
    GpsSimulation simulation;
    simulation.m_noiseMeters = 3;
    m_fixes = Simulate(std::vector<m2::PointD>{Offset(-60, 570), Offset(4, 570), Offset(4, 800)}, 1.3, simulation);
  }

  // Where the approach ended (an index into the fixes), the approach rebuilt as both apps do: 3 s after a position off
  // it, from the user to the start along the way back, or once at `rebuildAt` whatever the state.
  size_t Join(std::optional<size_t> rebuildAt, size_t & offPrompts, size_t & rebuildsNearTheRoute) const
  {
    Guidance guidance(m_route, VehicleType::Pedestrian, MakeTrack({Offset(-2000, 570), Offset(-60, 570), kWalkStart}));
    std::optional<double> buildAt;
    offPrompts = 0;
    rebuildsNearTheRoute = 0;
    for (size_t i = 0; i < m_fixes.size(); ++i)
    {
      auto const & fix = m_fixes[i];
      m2::PointD const user = mercator::FromLatLon(fix.m_latitude, fix.m_longitude);
      if ((buildAt && fix.m_timestamp >= *buildAt) || rebuildAt == i)
      {
        guidance.OnApproachBuilt(RouterResultCode::NoError, MakeTrack({user, Offset(-60, 570), kWalkStart}));
        buildAt.reset();
      }
      auto const state = guidance.Update(fix);
      if (!state.m_onApproach)
        return i;
      offPrompts += state.m_notice == RouteFollower::Notice::OffRoute ? 1 : 0;
      bool const nearRoute = DistanceToLine(m_route->GetPoly().GetPoints(), user) < 12;
      rebuildsNearTheRoute += state.m_rebuilds && nearRoute ? 1 : 0;
      if (state.m_rebuilds && !buildAt)
        buildAt = fix.m_timestamp + 3;
    }
    return m_fixes.size();
  }
};

// Run G2: on the approach the route's corridor is never "off", nothing is told of being off the approach, and the join
// comes a few meters along the trail, also when a new approach lands meanwhile (it no longer restarts the join).
UNIT_TEST(GuidanceSimulation_JoinsTheTrailFromAPark)
{
  JoinFromThePark const walk;
  // The first position on the trail.
  size_t onTrail = 0;
  while (mercator::DistanceOnEarth(
             mercator::FromLatLon(walk.m_fixes[onTrail].m_latitude, walk.m_fixes[onTrail].m_longitude),
             Offset(4, 570)) > 8)
    ++onTrail;
  size_t offPrompts = 0, rebuildsNear = 0;
  size_t const join = walk.Join({}, offPrompts, rebuildsNear);
  TEST_LESS(join, walk.m_fixes.size(), ("joined"));
  TEST_EQUAL(offPrompts, 0, ("nothing told on the approach"));
  TEST_EQUAL(rebuildsNear, 0, ("not off on the route itself"));
  // Within 20 m along the trail.
  double const along = mercator::DistanceOnEarth(
      Offset(4, 570), mercator::FromLatLon(walk.m_fixes[join].m_latitude, walk.m_fixes[join].m_longitude));
  LOG(LINFO, ("Joined", along, "m along the trail,", join - onTrail, "positions after reaching it"));
  TEST_LESS(along, 20.0, ());
  // A new approach landing on the trail does not delay the join.
  for (size_t at = onTrail; at < join; ++at)
    TEST_EQUAL(walk.Join(at, offPrompts, rebuildsNear), join, (at));
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
// Run G4: after a detour of a kilometer, the position set back onto the route and held there, one position and then
// none (a standing walker with the 5 m filter): "off the route" ends at that position, not at the next one.
UNIT_TEST(GuidanceSimulation_BackOnTheRouteStanding)
{
  auto const route = MakeWalk();
  {
    Guidance guidance(route, VehicleType::Pedestrian);
    GpsSimulation simulation;
    simulation.m_noiseMeters = 2;
    auto fixes = Simulate(std::vector<m2::PointD>{kWalkStart, Offset(0, 300), Offset(1000, 300), Offset(1000, 600)},
                          1.4, simulation);
    bool wasOff = false;
    for (auto const & fix : fixes)
      wasOff |= guidance.Update(fix).m_offRoute;
    TEST(wasOff, ());
    // Set onto the route 600 m along it.
    location::GpsInfo back = fixes.back();
    auto const onRoute = mercator::ToLatLon(Offset(0, 600));
    back.m_latitude = onRoute.m_lat;
    back.m_longitude = onRoute.m_lon;
    back.m_timestamp += 5;
    back.m_speed = 0;
    auto const state = guidance.Update(back);
    TEST(!state.m_offRoute, ("at the position that shows it"));
    TEST_EQUAL(state.m_notice, RouteFollower::Notice::BackOnRoute, ());
  }
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
// Run G8: off the route and then standing there for five minutes, a position every 3 s jumping by a few meters: no
// repeat once standing (the run: one prompt repeated after 60 s standing); walking on, told again by the usual pauses.
UNIT_TEST(GuidanceSimulation_NoRepeatWhileStanding)
{
  auto const route = MakeWalk();
  RouteFollower follower(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  auto fixes = Simulate(std::vector<m2::PointD>{kWalkStart, Offset(0, 200), Offset(150, 200)}, 1.4, simulation);
  size_t told = 0;
  for (auto const & fix : fixes)
    told += follower.Update(fix).m_notice == RouteFollower::Notice::OffRoute ? 1 : 0;
  TEST_EQUAL(told, 1, ());
  double t = fixes.back().m_timestamp;
  for (int i = 0; i < 100; ++i)
  {
    t += 3;
    location::GpsInfo info = fixes.back();
    auto const latLon = mercator::ToLatLon(Offset(150 + 4 * std::sin(i), 200 + 4 * std::cos(i * 0.7)));
    info.m_latitude = latLon.m_lat;
    info.m_longitude = latLon.m_lon;
    info.m_timestamp = t;
    info.m_speed = 0.2;
    auto const state = follower.Update(info);
    TEST(state.m_offRoute, (i));
    // A repeat due just as the walk stops is told; none once the user has stood for 20 s.
    if (i * 3 >= 21)
      TEST_NOT_EQUAL(state.m_notice, RouteFollower::Notice::OffRoute, ("not while standing", i));
  }
  // On, 300 m farther from the route: told again.
  auto on = Simulate(std::vector<m2::PointD>{Offset(150, 200), Offset(450, 200)}, 1.4, simulation);
  size_t again = 0;
  for (auto & fix : on)
  {
    fix.m_timestamp += t + 1;
    again += follower.Update(fix).m_notice == RouteFollower::Notice::OffRoute ? 1 : 0;
  }
  TEST_GREATER_OR_EQUAL(again, 1, ());
}

// Review 9: standing off a route by roads (a track takes no such fix), a position of 80 m thrown 60 m away now and
// then says nothing of a move: no repeat still.
UNIT_TEST(GuidanceSimulation_NoRepeatOverAnInaccurateFix)
{
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<Route> route;
  TEST_EQUAL(builder.BuildRuler({kWalkStart, Offset(0, 1000)}, route), RouterResultCode::NoError, ());
  TEST(!route->IsTrack(), ());
  RouteFollower follower(route, VehicleType::Pedestrian);
  GpsSimulation simulation;
  size_t told = 0;
  double t = 0;
  for (auto const & fix :
       Simulate(std::vector<m2::PointD>{kWalkStart, Offset(0, 200), Offset(150, 200)}, 1.4, simulation))
  {
    told += follower.Update(fix).m_notice == RouteFollower::Notice::OffRoute ? 1 : 0;
    t = fix.m_timestamp;
  }
  TEST_EQUAL(told, 1, ());
  for (int i = 0; i < 100; ++i)
  {
    bool const isThrown = i % 5 == 4;
    location::GpsInfo info = FixAt(isThrown ? Offset(210, 200) : Offset(150 + 4 * std::sin(i), 200), t + 3 * (i + 1));
    info.m_horizontalAccuracy = isThrown ? 80 : 5;
    auto const state = follower.Update(info);
    TEST(state.m_offRoute, (i));
    if (i * 3 >= 21)
      TEST_NOT_EQUAL(state.m_notice, RouteFollower::Notice::OffRoute, ("not while standing", i));
  }
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
// Run G5: a navigation starts from a position at most 10 min old (the location turned off: the last known one is not
// where the user is); a standing walker's last position (no new one with the distance filter) still does.
UNIT_TEST(GuidanceSimulation_StartNeedsARecentPosition)
{
  TEST(Guidance::IsFreshForStart(0), ());
  TEST(Guidance::IsFreshForStart(5 * 60), ("standing at the trailhead"));
  TEST(Guidance::IsFreshForStart(Guidance::kMaxStartPositionAgeSeconds), ());
  TEST(!Guidance::IsFreshForStart(Guidance::kMaxStartPositionAgeSeconds + 1), ());
  TEST(!Guidance::IsFreshForStart(-1), ("a position from the future (a clock changed)"));
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
// Run G3: a trail of 60 km whose start is 40 km behind the user and whose line passes 1 km away is entered at its
// nearest point and followed on from there; Lendweg's case (its start 650 m off, its line 190 m) keeps its start; a
// user at the start, or nearer the start than 3 times the line, keeps it too. Chosen from the lines alone, before any
// route or approach is built (review 9 P1-3).
kml::TrackGeometry ToLine(std::vector<m2::PointD> const & points)
{
  kml::TrackGeometry line;
  for (auto const & point : points)
    line.emplace_back(point, geometry::kDefaultAltitudeMeters);
  return line;
}

double LengthOf(kml::TrackGeometry const & line)
{
  double length = 0;
  for (size_t i = 1; i < line.size(); ++i)
    length += mercator::DistanceOnEarth(line[i - 1].GetPoint(), line[i].GetPoint());
  return length;
}

UNIT_TEST(GuidanceSimulation_TrailEnteredAtItsNearestPoint)
{
  std::vector<m2::PointD> points;
  for (int i = 0; i <= 60; ++i)
    points.push_back(Offset(0, 1000.0 * i));
  auto const trail = ToLine(points);
  auto const entered = ChooseTrackEntry(trail, Offset(1000, 40'300), false);
  TEST(entered.m_entersAtNearest, ());
  TEST_LESS(mercator::DistanceOnEarth(entered.m_track.front().GetPoint(), Offset(0, 40'300)), 1.0, ());
  TEST_EQUAL(entered.m_track.size(), 21, ());
  TEST_EQUAL(entered.m_track.back().GetPoint(), points.back(), ());
  TEST_ALMOST_EQUAL_ABS(LengthOf(entered.m_track),
                        mercator::DistanceOnEarth(entered.m_track.front().GetPoint(), points.back()), 1.0, ());

  auto const fromStart = ChooseTrackEntry(trail, Offset(1000, 40'300), true);
  TEST(!fromStart.m_entersAtNearest, ("From the start"));
  TEST_EQUAL(fromStart.m_track, trail, ());
  TEST(!ChooseTrackEntry(trail, Offset(-300, 0), false).m_entersAtNearest, ("at the start"));
  TEST(!ChooseTrackEntry(trail, Offset(650, 0), false).m_entersAtNearest, ("as near the start as the line"));
  // Lendweg from the park: the start 650 m away, the line 190 m: not 2 km to gain.
  auto const lendweg = ToLine({Offset(0, 0), Offset(0, 1100), Offset(0, 5000)});
  TEST(!ChooseTrackEntry(lendweg, Offset(190, 620), false).m_entersAtNearest, ());
  // 3 km to the start, 1.2 km to the line: 2.5 times, not 3.
  TEST(!ChooseTrackEntry(trail, Offset(1200, 2700), false).m_entersAtNearest, ());

  // A trail of the map: its longest line followed from its end nearer to the user, and a shorter one.
  std::vector<m2::PointD> other = {Offset(6000, 60'000), Offset(4000, 40'000), Offset(6000, 20'000)};
  auto const user = Offset(1000, 40'300);
  // Nearer the followed line: on along it to its end, the start being its end nearer to the user (20 km off).
  auto onFollowed = ChooseTrailEntry({ToLine(other), trail}, Offset(1000, 20'300), false);
  TEST(onFollowed.m_entersAtNearest, ());
  TEST_EQUAL(onFollowed.m_track.back().GetPoint(), points.back(), ());
  // The same with the line the other way in the data.
  std::vector<m2::PointD> reversed(points.rbegin(), points.rend());
  onFollowed = ChooseTrailEntry({ToLine(reversed), ToLine(other)}, Offset(1000, 20'300), false);
  TEST(onFollowed.m_entersAtNearest, ());
  TEST_EQUAL(onFollowed.m_track.back().GetPoint(), points.back(), ());

  // Marienpilgerweg's case: the other line nearer than the followed one, entered there the way with more ahead (back
  // to its first point, 40 km, rather than 11 km on).
  other = {Offset(6000, 80'000), Offset(1100, 40'300), Offset(6000, 30'000)};
  auto const onOther = ChooseTrailEntry({trail, ToLine(other)}, user, false);
  TEST(onOther.m_entersAtNearest, ());
  TEST_LESS(mercator::DistanceOnEarth(onOther.m_track.front().GetPoint(), other[1]), 1.0, ());
  TEST_EQUAL(onOther.m_track.back().GetPoint(), other.front(), ());
  TEST(!ChooseTrailEntry({trail, ToLine(other)}, user, true).m_entersAtNearest, ("From the start"));
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
// Run G7: on the approach "left" and "time left" (m_leftMeters, m_leftSeconds) are the way to the start only, the
// arrival the whole way; m_onApproach, which both watches publish, says which, so the tiles can say "to the start".
// On the route all three are the route's.
UNIT_TEST(GuidanceSimulation_ApproachNumbersAreToTheStart)
{
  auto const route = MakeWalk();
  auto const approach = MakeTrack({Offset(-300, -200), Offset(-300, 0), kWalkStart});
  double const approachTotal = approach->GetTotalDistanceMeters();
  double const routeTotal = route->GetTotalDistanceMeters();
  Guidance guidance(route, VehicleType::Pedestrian, approach);
  GpsSimulation simulation;
  auto fixes = Simulate(*approach, simulation);
  auto const along = Simulate(*route, simulation);
  fixes.insert(fixes.end(), along.begin(), along.end());
  bool wasOnApproach = false, wasOnRoute = false;
  for (auto const & fix : fixes)
  {
    auto const state = guidance.Update(fix);
    if (state.m_finished)
      break;
    if (state.m_onApproach)
    {
      wasOnApproach = true;
      TEST_LESS_OR_EQUAL(state.m_leftMeters, approachTotal + 1, ());
      // The arrival takes in the route after the start, 2.3 km on foot: well over "time left".
      TEST_GREATER(state.m_arrivalSeconds, state.m_leftSeconds + 1000, ());
      continue;
    }
    wasOnRoute = true;
    TEST_LESS_OR_EQUAL(state.m_leftMeters, routeTotal + 1, ());
    TEST_ALMOST_EQUAL_ABS(state.m_arrivalSeconds, state.m_leftSeconds, 1e-6, ("no rests asked"));
  }
  TEST(wasOnApproach && wasOnRoute, ());
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
// Review 9 P0-1: a line that ends at its start is never cut to its rest. A 30 km loop whose start is 7 km away (the
// review's 10 km can't be: its point at 90 % is at most 3 km from the start), passing 1 km from the user at 70 % of
// its length: before, a 9 km route; now the whole loop from there, in its own direction, back to the entry. Its
// length is the route's, told in the overview with "From the nearest point".
UNIT_TEST(GuidanceSimulation_RoundLinesGoTheWholeWayRound)
{
  std::vector<m2::PointD> const corners = {Offset(0, 0), Offset(0, 14'000), Offset(1000, 14'000), Offset(1000, 0),
                                           Offset(0, 0)};
  auto const loop = ToLine(corners);
  auto const user = Offset(2000, 7000);
  auto const entry = Offset(1000, 7000);
  for (auto const & entered : {ChooseTrailEntry({loop}, user, false), ChooseTrackEntry(loop, user, false)})
  {
    TEST(entered.m_entersAtNearest, ());
    TEST_LESS(mercator::DistanceOnEarth(entered.m_track.front().GetPoint(), entry), 1.0, ());
    TEST_LESS(mercator::DistanceOnEarth(entered.m_track.back().GetPoint(), entry), 1.0, ("back where it was entered"));
    TEST_EQUAL(entered.m_track[1].GetPoint(), corners[3], ("its own direction"));
    TEST_ALMOST_EQUAL_ABS(LengthOf(entered.m_track), LengthOf(loop), 1.0, ("the whole loop"));
    TEST_EQUAL(entered.m_track.size(), 6, ());
  }
  // The same loop the other way in the data: the other way round.
  std::vector<m2::PointD> const backwards(corners.rbegin(), corners.rend());
  auto const other = ChooseTrailEntry({ToLine(backwards)}, user, false);
  TEST_EQUAL(other.m_track[1].GetPoint(), corners[2], ());
  TEST_ALMOST_EQUAL_ABS(LengthOf(other.m_track), LengthOf(loop), 1.0, ());
  // From the start: the loop as it is.
  TEST_EQUAL(ChooseTrailEntry({loop}, user, true).m_track, loop, ());

  // A 20 km out-and-back track: 10 km north, back 10 m east of the way out. The user, 1 km east of its 5th km, is
  // 10 m nearer the way back: before, entered there with 5 km left; now on the way out, the whole way round.
  std::vector<m2::PointD> const outAndBack = {Offset(0, 0), Offset(0, 10'000), Offset(10, 10'000), Offset(10, 0)};
  auto const track = ToLine(outAndBack);
  auto const entered = ChooseTrackEntry(track, Offset(1000, 5000), false);
  TEST(entered.m_entersAtNearest, ());
  TEST_LESS(mercator::DistanceOnEarth(entered.m_track.front().GetPoint(), Offset(0, 5000)), 1.0, ("on the way out"));
  TEST_EQUAL(entered.m_track[1].GetPoint(), outAndBack[1], ());
  TEST_ALMOST_EQUAL_ABS(LengthOf(entered.m_track),
                        LengthOf(track) + mercator::DistanceOnEarth(outAndBack[3], outAndBack[0]), 1.0,
                        ("the whole way and the 10 m between its ends"));
  TEST_LESS(mercator::DistanceOnEarth(entered.m_track.back().GetPoint(), Offset(0, 5000)), 1.0, ());
  // A route built along it is that long.
  auto const route = MakeTrack([&]
  {
    std::vector<m2::PointD> points;
    for (auto const & point : entered.m_track)
      points.push_back(point.GetPoint());
    return points;
  }());
  TEST_ALMOST_EQUAL_ABS(route->GetTotalDistanceMeters(), LengthOf(entered.m_track), 1.0, ());

  // An open line coming back near its start but short of a round (its ends 2 km apart): cut as an open line.
  auto const hook = ToLine({Offset(0, 0), Offset(0, 10'000), Offset(2000, 10'000), Offset(2000, 2000)});
  auto const hooked = ChooseTrackEntry(hook, Offset(1000, 6000), false);
  TEST(hooked.m_entersAtNearest, ());
  TEST_EQUAL(hooked.m_track.back().GetPoint(), Offset(2000, 2000), ());
}

// Review 9: Reverse of a trail followed with no tapped point went the same way again. Now the other way: from its
// other end when it is near enough, a round the other way round, back along the line from its nearest point.
UNIT_TEST(GuidanceSimulation_TrailReversed)
{
  std::vector<m2::PointD> const points = {Offset(0, 0), Offset(0, 1500), Offset(0, 3000)};
  auto const user = Offset(100, 0);
  TEST_EQUAL(ChooseTrailEntry({ToLine(points)}, user, false).m_track.front().GetPoint(), points.front(), ());
  auto const reversed = ChooseTrailEntry({ToLine(points)}, user, true, true /* isReversed */);
  TEST_EQUAL(reversed.m_track.front().GetPoint(), points.back(), ());
  TEST_EQUAL(reversed.m_track.back().GetPoint(), points.front(), ());

  auto const far = ToLine({Offset(0, 0), Offset(0, 60'000)});
  auto const there = ChooseTrailEntry({far}, Offset(1000, 20'000), false);
  auto const back = ChooseTrailEntry({far}, Offset(1000, 20'000), false, true /* isReversed */);
  TEST(there.m_entersAtNearest && back.m_entersAtNearest, ());
  TEST_EQUAL(there.m_track.back().GetPoint(), Offset(0, 60'000), ());
  TEST_EQUAL(back.m_track.back().GetPoint(), Offset(0, 0), ());

  auto const loop = ToLine({Offset(0, 0), Offset(0, 14'000), Offset(1000, 14'000), Offset(1000, 0), Offset(0, 0)});
  auto const round = ChooseTrailEntry({loop}, Offset(2000, 7000), false, true /* isReversed */);
  TEST_EQUAL(round.m_track[1].GetPoint(), Offset(1000, 14'000), ());
  TEST_ALMOST_EQUAL_ABS(LengthOf(round.m_track), LengthOf(loop), 1.0, ());
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
// Along a track as the watches build it from the user (no maps here: no approach is found, the route starts at the
// user), walked to its end: how much of it was left at "Arrived"; all of it when never told.
double LeftAtTheArrival(kml::TrackGeometry const & track, m2::PointD const & user, bool hasApproach)
{
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<Route> route, approach;
  TEST_EQUAL(hasApproach ? builder.BuildTrackWithApproach(VehicleType::Pedestrian, user, track, route, approach)
                         : builder.BuildTrack(VehicleType::Pedestrian, user, track, route),
             RouterResultCode::NoError, ());
  TEST(!approach, ());
  double const total = route->GetTotalDistanceMeters();
  Guidance guidance(route, VehicleType::Pedestrian);
  std::vector<m2::PointD> way = {user};
  for (auto const & point : track)
    way.push_back(point.GetPoint());
  double walked = 0;
  std::optional<m2::PointD> last;
  for (auto const & fix : Simulate(way, 1.4, GpsSimulation()))
  {
    auto const position = mercator::FromLatLon(fix.m_latitude, fix.m_longitude);
    walked += last ? mercator::DistanceOnEarth(*last, position) : 0;
    last = position;
    if (guidance.Update(fix).m_finished)
      return total - walked;
  }
  return total;
}

// Review 9 P1-A: "Arrived" is told at the end of a round, not where the route first passes it, wherever it starts.
UNIT_TEST(GuidanceSimulation_ArrivesAfterTheWholeRound)
{
  // A round of 3.8 km entered at its first point: the approach from 1 km away not found; the user 55 m from it, too
  // near for one.
  auto const round = ToLine({Offset(0, 0), Offset(0, 1500), Offset(400, 1500), Offset(400, 0), Offset(0, 0)});
  for (double const away : {1000.0, 55.0, 10.0})
    TEST_LESS(std::abs(LeftAtTheArrival(round, Offset(-away, 0), true)), 80, (away));

  // An out-and-back entered at its 2.5th km, killed 500 m farther on the way out and recovered: it passes the entry on
  // its way back, and ends there only after the start.
  auto const entered = ChooseTrackEntry(ToLine({Offset(0, 0), Offset(0, 4000), Offset(10, 4000), Offset(10, 0)}),
                                        Offset(200, 2500), false);
  TEST(entered.m_entersAtNearest, ());
  std::vector<ms::LatLon> line;
  for (auto const & point : entered.m_track)
    line.push_back(mercator::ToLatLon(point.GetPoint()));
  auto const user = Offset(3, 3000);
  auto const course =
      GetResumeCourse(line, false /* byRoads */, false /* waitsForRoute */, 500, mercator::ToLatLon(user));
  TEST(!course.m_hasApproach, ());
  std::vector<m2::PointD> rest;
  for (auto const & point : course.m_line)
    rest.push_back(mercator::FromLatLon(point));
  TEST_LESS(std::abs(LeftAtTheArrival(ToLine(rest), user, false)), 80, ());

  // A last switchback, 120 m long and 15 m from the end at its beginning: stepping across, the user is there.
  auto const switchback = ToLine({Offset(0, 0), Offset(0, 1000), Offset(60, 1008), Offset(0, 1015)});
  double const left = LeftAtTheArrival(switchback, Offset(0, 0), false);
  TEST_GREATER(left, 100, ());
  TEST_LESS(left, 160, ());
}

// The same of a route by the roads back to its start, made in the route's overview (route_ends.hpp): through a stop, by
// the way it came, from the start itself and from a little after it. Meters left are of the way walked.
UNIT_TEST(GuidanceSimulation_RoundRouteRealMap)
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
  auto const start = mercator::FromLatLon(46.6320, 14.2890);
  auto const stop = mercator::FromLatLon(46.6345, 14.2800);
  auto const other = mercator::FromLatLon(46.6313, 14.2860);
  for (auto const & points : {std::vector{start, stop, start}, std::vector{start, stop, other, start}})
  {
    std::shared_ptr<Route> route;
    TEST_EQUAL(builder.Build(VehicleType::Pedestrian, points, route), RouterResultCode::NoError, ());
    double const total = route->GetTotalDistanceMeters();
    TEST_GREATER(total, 1500, ());
    auto const & line = route->GetPoly().GetPoints();
    for (size_t const first : {size_t{0}, size_t{2}})
    {
      std::vector<m2::PointD> const way(line.begin() + static_cast<ptrdiff_t>(first), line.end());
      double length = 0;
      for (size_t i = 1; i < way.size(); ++i)
        length += mercator::DistanceOnEarth(way[i - 1], way[i]);
      Guidance guidance(route, VehicleType::Pedestrian);
      double walked = 0;
      std::optional<m2::PointD> last;
      std::optional<double> finishedAt;
      for (auto const & fix : Simulate(way, 1.4, GpsSimulation()))
      {
        auto const position = mercator::FromLatLon(fix.m_latitude, fix.m_longitude);
        walked += last ? mercator::DistanceOnEarth(*last, position) : 0;
        last = position;
        if (guidance.Update(fix).m_finished)
        {
          finishedAt = walked;
          break;
        }
      }
      TEST(finishedAt, (points.size(), first));
      TEST_LESS(std::abs(length - *finishedAt), 80, (points.size(), first, total));
    }
  }
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
struct TurnBackCase
{
  double m_speed = 0;
  bool m_hasSpeed = false;
  // Meters between the fixes and their error to the sides.
  double m_step = 0;
  double m_noise = 0;
  double m_accuracy = 5;
  bool m_hasApproach = false;
  VehicleType m_type = VehicleType::Pedestrian;
};

void CheckTurnsBack(std::vector<m2::PointD> const & track, TurnBackCase const & c)
{
  std::vector<double> const where = {static_cast<double>(track.size()),
                                     track.front().y,
                                     c.m_speed,
                                     c.m_hasSpeed ? 1.0 : 0.0,
                                     c.m_step,
                                     c.m_noise,
                                     c.m_accuracy,
                                     c.m_type == VehicleType::Bicycle ? 1.0 : 0.0};
  m2::PointD const user = track.front() + Offset(-300, 0) - Offset(0, 0);
  Guidance guidance(MakeTrack(track), c.m_type, c.m_hasApproach ? MakeTrack({user, track.front()}) : nullptr);
  double const total = guidance.GetRoute().GetTotalDistanceMeters();
  std::vector<m2::PointD> way = track;
  if (c.m_hasApproach)
    way.insert(way.begin(), user);
  double const before = c.m_hasApproach ? mercator::DistanceOnEarth(user, track.front()) : 0;
  GpsSimulation simulation;
  simulation.m_stepMeters = c.m_step;
  simulation.m_noiseMeters = c.m_noise;
  simulation.m_accuracyMeters = c.m_accuracy;
  double finished = 0;
  auto const fixes = Simulate(way, c.m_speed, simulation);
  for (size_t i = 0; i < fixes.size() && finished == 0; ++i)
  {
    auto fix = fixes[i];
    if (!c.m_hasSpeed)
      fix.m_speed = fix.m_bearing = -1;
    double const along = i * c.m_step - before;
    auto const state = guidance.Update(fix);
    TEST_NOT_EQUAL(state.m_notice, RouteFollower::Notice::TurnAround, (where, along));
    TEST(!state.m_offRoute, (where, along));
    if (along < 50 || state.m_onApproach)
      continue;
    // At a turn two courses tell the way back, each after 10 m where the positions tell none.
    TEST_LESS(std::abs(total - state.m_leftMeters - along), 4 * std::max(c.m_step, 15.0) + 20, (where, along));
    if (state.m_finished)
      finished = along;
  }
  TEST_GREATER(finished, total - 60, (where));
}

// Watchos run 2, N1: a track that turns back on itself, walked or ridden with no position just at the turn, is
// followed on its way back: at a walk and by bicycle, with the precise GPS, the saving one, and positions that tell no
// speed. Before, "turn around" was told and the distance left grew all the way back.
UNIT_TEST(GuidanceSimulation_TurnsBackWithTheTrack)
{
  double const far = 2000;
  // From its start; entered 1400 m and 200 m before the far end, as in the run; the way back 10 m beside the way out.
  std::vector<std::vector<m2::PointD>> const tracks = {
      {Offset(0, 0), Offset(0, far), Offset(0, 0)},
      {Offset(0, far - 1400), Offset(0, far), Offset(0, 0), Offset(0, far - 1400)},
      {Offset(0, far - 200), Offset(0, far), Offset(0, 0), Offset(0, far - 200)},
      {Offset(0, 0), Offset(0, far), Offset(10, far), Offset(10, 0)}};
  for (auto const & track : tracks)
    for (auto const [speed, step] : {std::pair{1.4, 5.0}, {2.0, 6.0}, {1.4, 20.0}, {5.0, 20.0}, {22.0, 22.0}})
      for (bool const isExact : {true, false})
        CheckTurnsBack(track, {.m_speed = speed,
                               .m_hasSpeed = isExact,
                               .m_step = step,
                               .m_noise = isExact ? 0.0 : 5.0,
                               .m_hasApproach = isExact});
}

// Wear OS run 2, P1-1: a line recorded there and back, 3 km each way, a point each 25 m; from its start and entered
// 300 m before its south end, both turns passed. A position a second telling no speed at 1.5, 5 and 20 m/s, on foot
// and by bicycle, with the accuracy of a good and of a poor GPS.
UNIT_TEST(GuidanceSimulation_TurnsBackWithARecordedTrack)
{
  auto const line = [](double from, std::vector<double> const & turns)
  {
    std::vector<m2::PointD> points = {Offset(0, from)};
    for (double at = from; double const to : turns)
      while (at != to)
      {
        at = to > at ? std::min(at + 25, to) : std::max(at - 25, to);
        points.push_back(Offset(0, at));
      }
    return points;
  };
  for (auto const & track : {line(0, {3000, 0}), line(300, {0, 3000, 300}), line(2700, {3000, 0, 2700})})
    for (double const speed : {1.5, 5.0, 20.0})
      for (double const accuracy : {1.0, 15.0})
        CheckTurnsBack(track, {.m_speed = speed,
                               .m_step = speed,
                               .m_accuracy = accuracy,
                               .m_type = speed > 2 ? VehicleType::Bicycle : VehicleType::Pedestrian});
}

// A user who goes back before the turn is told so where the track's other leg is beside the path, not under it: a
// hairpin with 25 m between its legs, left 30 m before its bend.
UNIT_TEST(GuidanceSimulation_BackBeforeAHairpinIsWrongWay)
{
  Guidance guidance(MakeTrack({Offset(0, 0), Offset(0, 500), Offset(25, 500), Offset(25, 0)}), VehicleType::Pedestrian);
  size_t told = 0;
  RouteFollower::State state;
  for (auto const & fix : Simulate(std::vector<m2::PointD>{Offset(0, 0), Offset(0, 470), Offset(0, 300)}, 1.4, {}))
  {
    state = guidance.Update(fix);
    told += state.m_notice == RouteFollower::Notice::TurnAround;
  }
  TEST_EQUAL(told, 1, ());
  TEST(state.m_wrongWay, ());
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
// Watchos run 2, N6: the way to a place ahead on a track (no heights here), the approach included while on it, as the
// "left" and the arrival beside it.
UNIT_TEST(GuidanceSimulation_WayToAPlaceAhead)
{
  auto const route = MakeTrack({Offset(0, 0), Offset(0, 1000)});
  auto const approach = MakeTrack({Offset(-300, 0), Offset(0, 0)});
  double const total = route->GetTotalDistanceMeters(), before = approach->GetTotalDistanceMeters();
  Guidance guidance(route, VehicleType::Pedestrian, approach);
  guidance.SetRestRatio(0.2);
  double const place = 600;
  // Not moved yet: the whole approach and the route to it.
  TEST_ALMOST_EQUAL_ABS(guidance.GetWayTo(place).m_meters, before + place, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(guidance.GetWayTo(total).m_seconds, guidance.GetPlannedArrivalSeconds(), 1e-6, ());

  auto state = guidance.Update(FixAt(Offset(-200, 0), 60));
  TEST(state.m_onApproach, ());
  TEST_ALMOST_EQUAL_ABS(guidance.GetWayTo(place).m_meters, state.m_leftMeters + place, 1e-6, ());
  // The finish is where the arrival tells.
  TEST_ALMOST_EQUAL_ABS(guidance.GetWayTo(total).m_seconds, state.m_arrivalSeconds, 1e-6, ());

  double t = 200;
  for (double north = 0; north <= 400; north += 10, t += 7)
    state = guidance.Update(FixAt(Offset(0, north), t));
  TEST(!state.m_onApproach, ());
  TEST_ALMOST_EQUAL_ABS(guidance.GetWayTo(place).m_meters, place - (total - state.m_leftMeters), 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(guidance.GetWayTo(place).m_meters, 200.0, 10.0, ());
  TEST_ALMOST_EQUAL_ABS(guidance.GetWayTo(total).m_meters, state.m_leftMeters, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(guidance.GetWayTo(total).m_seconds, state.m_arrivalSeconds, 1e-6, ());
  TEST_EQUAL(guidance.GetWayTo(100).m_meters, 0, ("passed"));
  TEST_EQUAL(guidance.GetWayTo(100).m_seconds, 0, ("passed"));
}
}  // namespace guidance_simulation_tests
namespace guidance_simulation_tests
{
// Wear OS run 3, note A: the recorded 3 km there and back. At its far end the sign is the U-turn, on foot as by
// bicycle, not "right"; 5 s after it is passed the next one is shown, the finish. A position a second, no speed told.
UNIT_TEST(GuidanceSimulation_UTurnAtTheFarEnd)
{
  std::vector<m2::PointD> line;
  for (int north = 0; north <= 3000; north += 25)
    line.push_back(Offset(0, north));
  for (int north = 2975; north >= 0; north -= 25)
    line.push_back(Offset(0, north));
  size_t const farIndex = 3000 / 25 + 1;  // after the route's first point, the user's
  for (auto const type : {VehicleType::Pedestrian, VehicleType::Bicycle})
    for (double const speed : {1.5, 5.0})
      for (double const noise : {0.0, 3.0})
      {
        Guidance guidance(MakeTrack(line), type);
        auto const & points = guidance.GetRoute().GetPoly().GetPoints();
        TEST_LESS(mercator::DistanceOnEarth(points[farIndex], Offset(0, 3000)), 1.0, ());
        double const far = guidance.GetRoute().GetTotalDistanceMeters() / 2;
        GpsSimulation simulation;
        simulation.m_stepMeters = speed;
        simulation.m_noiseMeters = noise;
        auto const fixes = Simulate(line, speed, simulation);
        size_t turnNotices = 0;
        for (size_t i = 0; i < fixes.size(); ++i)
        {
          auto fix = fixes[i];
          fix.m_speed = fix.m_bearing = -1;
          double const past = i * speed - far;
          auto const state = guidance.Update(fix);
          auto const where = std::vector<double>{speed, noise, past, type == VehicleType::Bicycle ? 1.0 : 0.0};
          turnNotices += state.m_notice == RouteFollower::Notice::Turn && past < 100;
          TEST_NOT_EQUAL(state.m_notice, RouteFollower::Notice::TurnAround, (where));
          bool const isUTurn =
              state.m_turn == turns::CarDirection::UTurnLeft || state.m_turn == turns::CarDirection::UTurnRight;
          if (past < -1)
          {
            TEST(isUTurn && state.m_pedestrianTurn == turns::PedestrianDirection::None, (where));
            TEST_EQUAL(state.m_turnIndex, farIndex, (where));
          }
          else if (past >= 5 * speed)
          {
            TEST(!isUTurn, (where));
            TEST_GREATER(state.m_turnIndex, farIndex, (where));
          }
        }
        TEST_EQUAL(turnNotices, 1, ("told once", speed, noise));
      }

  // Ordinary turns stay a walker's right and left; a sharp one of 135 degrees too.
  for (auto const & next : {Offset(300, 500), Offset(300, 200)})
  {
    Guidance guidance(MakeTrack({Offset(0, 0), Offset(0, 500), next}), VehicleType::Pedestrian);
    auto const state = guidance.Update(FixAt(Offset(0, 300), 0));
    TEST_EQUAL(state.m_pedestrianTurn, turns::PedestrianDirection::TurnRight, ());
    TEST_EQUAL(state.m_turn, turns::CarDirection::None, ());
  }
}

// A walker who stops short of the far end, goes back a few steps and on to it is not taken for one on the way back.
UNIT_TEST(GuidanceSimulation_StepsBackBeforeTheFarEnd)
{
  Guidance guidance(MakeTrack({Offset(0, 0), Offset(0, 500), Offset(0, 0)}), VehicleType::Pedestrian);
  double const total = guidance.GetRoute().GetTotalDistanceMeters();
  auto const way =
      std::vector<m2::PointD>{Offset(0, 0), Offset(0, 470), Offset(0, 460), Offset(0, 500), Offset(0, 300)};
  GpsSimulation simulation;
  simulation.m_stepMeters = 1.5;
  RouteFollower::State state;
  for (auto const & fix : Simulate(way, 1.5, simulation))
  {
    state = guidance.Update(fix);
    TEST_NOT_EQUAL(state.m_notice, RouteFollower::Notice::TurnAround, ());
  }
  TEST_LESS(std::abs(total - state.m_leftMeters - total * 0.7), 10, ());
}
// What the receiver tells of its own beside the positions.
enum class Receiver
{
  SpeedAndCourse,
  Speed,
  Nothing,
};

// A user along the route's first stretch (north) whose GPS wanders to the east and comes back, or who leaves it for
// good: a position each second, as the receiver has it, given on by the distance filter as the watches give it. The
// speed and the course are the user's own: the receiver takes them from the Doppler shift, not from the positions.
struct Outing
{
  VehicleType m_type = VehicleType::Pedestrian;
  double m_speedMps = 1.4;
  double m_filterMeters = 5;
  double m_accuracyMeters = 10;
  // The wander: how far, how long, with its way there and back, in some seconds or evenly all the time.
  double m_wanderMeters = 0;
  double m_wanderSeconds = 0;
  bool m_isSlow = false;
  // Leaving for good, by this angle from the route, this far from it, then along it.
  double m_leaveDegrees = 0;
  double m_leaveMeters = 0;
  // As fast as before when not set.
  std::optional<double> m_leaveSpeedMps;
  uint32_t m_seed = 1;
  Receiver m_receiver = Receiver::SpeedAndCourse;
};

struct OutingResult
{
  // Seconds from the start of the wander, or of leaving; from the wander's end to being back.
  std::optional<double> m_offSeconds;
  std::optional<double> m_backSeconds;
  int m_notices = 0;
  int m_builds = 0;
  // Positions with "off the route" shown, the first of them.
  int m_shown = 0;
  std::optional<double> m_shownSeconds;
};

OutingResult GoOut(Outing const & outing)
{
  double constexpr kEventTime = 60;
  double constexpr kRampSeconds = 6;
  double const start = 1'800'000'000;
  auto const route = MakeRoadRoute({kWalkStart, Offset(0, 5000)}, outing.m_type);
  Guidance guidance(route, outing.m_type);
  RouteRebuild rebuild;
  std::mt19937 random(outing.m_seed);
  std::normal_distribution<double> noise(0, 1);
  OutingResult result;
  double east = 0, north = 100, driftEast = 0, driftNorth = 0;
  std::optional<m2::PointD> last;
  bool isOff = false;
  for (int t = 0; t < 300; ++t)
  {
    double const since = t - kEventTime;
    double course = 0;
    if (since >= 0 && east < outing.m_leaveMeters)
      course = outing.m_leaveDegrees;
    double const ownSpeed = since >= 0 ? outing.m_leaveSpeedMps.value_or(outing.m_speedMps) : outing.m_speedMps;
    east += ownSpeed * std::sin(course * M_PI / 180);
    north += ownSpeed * std::cos(course * M_PI / 180);
    // The usual error of some 2 m, slowly drifting.
    driftEast = 0.9 * driftEast + 0.9 * noise(random);
    driftNorth = 0.9 * driftNorth + 0.9 * noise(random);
    double const left = outing.m_wanderSeconds - since;
    double share = std::clamp(std::min(since, left) / kRampSeconds, 0.0, 1.0);
    if (outing.m_isSlow && share > 0)
      share = std::sin(M_PI * since / outing.m_wanderSeconds);
    auto const position = Offset(east + driftEast + share * outing.m_wanderMeters, north + driftNorth);
    if (last && mercator::DistanceOnEarth(*last, position) < outing.m_filterMeters)
      continue;
    last = position;
    auto fix = FixAt(position, start + t);
    fix.m_horizontalAccuracy = outing.m_accuracyMeters;
    double const speed = std::max(ownSpeed + 0.1 * noise(random), 0.0);
    double const bearing = std::fmod(360 + course + 8 * noise(random), 360);
    if (outing.m_receiver != Receiver::Nothing)
      fix.m_speed = speed;
    if (outing.m_receiver == Receiver::SpeedAndCourse && ownSpeed > 0)
      fix.m_bearing = bearing;
    auto const state = guidance.Update(fix);
    result.m_notices += state.m_notice == RouteFollower::Notice::OffRoute ? 1 : 0;
    if (state.m_metersToRouteShown)
    {
      ++result.m_shown;
      if (!result.m_shownSeconds)
        result.m_shownSeconds = since;
    }
    if (state.m_offRoute && !result.m_offSeconds)
      result.m_offSeconds = since;
    if (isOff && !state.m_offRoute)
      result.m_backSeconds = since - outing.m_wanderSeconds;
    isOff = state.m_offRoute;
    auto const latLon = ms::LatLon(fix.m_latitude, fix.m_longitude);
    if (rebuild.OnPosition(t, latLon, state.m_rebuilds) == RouteRebuild::Action::Build)
    {
      ++result.m_builds;
      rebuild.OnBuilt(t, true);
    }
  }
  return result;
}

// In a forest or between buildings the GPS wanders 15-40 m away for 20-60 s and comes back: not off the route, no new
// route. Without the receiver's speed and course it was told in 14-27 s, a new route built each 10 s.
UNIT_TEST(GuidanceSimulation_GpsWanderIsNotLeaving)
{
  size_t walks = 0, told = 0, shown = 0;
  for (auto const type : {VehicleType::Pedestrian, VehicleType::Bicycle})
    for (double const speed : {0.0, type == VehicleType::Bicycle ? 5.0 : 1.4})
      for (double const filter : {5.0, 10.0})
        for (double const accuracy : {5.0, 25.0})
          for (double const meters : {15.0, 25.0, 40.0})
            for (double const seconds : {20.0, 40.0, 60.0})
              for (uint32_t seed = 1; seed <= 5; ++seed)
              {
                Outing outing;
                outing.m_type = type;
                outing.m_speedMps = speed;
                outing.m_filterMeters = filter;
                outing.m_accuracyMeters = accuracy;
                outing.m_wanderMeters = meters;
                outing.m_wanderSeconds = seconds;
                outing.m_seed = seed;
                auto const result = GoOut(outing);
                ++walks;
                shown += result.m_shown > 0 ? 1 : 0;
                if (speed == 0)
                  TEST_EQUAL(result.m_shown, 0, (type, filter, accuracy, meters, seconds, seed));
                if (!result.m_offSeconds)
                {
                  TEST_EQUAL(result.m_builds, 0, ());
                  continue;
                }
                ++told;
                // Never standing; back at once when the positions are.
                TEST_GREATER(speed, 0, (type, filter, accuracy, meters, seconds, seed));
                TEST(result.m_backSeconds, ());
                TEST_LESS(*result.m_backSeconds, 3.0, (type, filter, accuracy, meters, seconds, seed));
              }
  LOG(LINFO, ("Told off the route", told, "shown", shown, "of", walks));
  TEST_LESS_OR_EQUAL(told, walks / 100, ());
  TEST_LESS_OR_EQUAL(shown, walks / 100, ());
}

// By the positions alone the user going on by the pace before, a wander that takes them aside faster than that is not
// leaving. A slower one looks as leaving: of these 131 of 270 were told before, of the slow ones all.
UNIT_TEST(GuidanceSimulation_WanderWithoutACourse)
{
  for (auto const receiver : {Receiver::Speed, Receiver::Nothing})
  {
    size_t walks = 0, told = 0, slowWalks = 0, slowTold = 0;
    for (double const filter : {0.0, 5.0, 10.0})
      for (uint32_t seed = 1; seed <= 5; ++seed)
      {
        Outing outing;
        outing.m_filterMeters = filter;
        outing.m_seed = seed;
        outing.m_receiver = receiver;
        for (double const accuracy : {5.0, 25.0})
          for (double const meters : {15.0, 25.0, 40.0})
            for (double const seconds : {20.0, 40.0, 60.0})
            {
              outing.m_accuracyMeters = accuracy;
              outing.m_wanderMeters = meters;
              outing.m_wanderSeconds = seconds;
              ++walks;
              told += GoOut(outing).m_offSeconds ? 1 : 0;
            }
        // The final run's: 38 m aside and back.
        outing.m_accuracyMeters = 5;
        outing.m_wanderMeters = 38;
        outing.m_wanderSeconds = 34;
        outing.m_isSlow = true;
        ++slowWalks;
        slowTold += GoOut(outing).m_offSeconds ? 1 : 0;
      }
    LOG(LINFO, ("Told off the route", told, "of", walks, "slow", slowTold, "of", slowWalks));
    TEST_LESS_OR_EQUAL(told, walks / 15, ());
    TEST_LESS_OR_EQUAL(slowTold, slowWalks / 3, ());
  }
}

// Leaving it 40 m aside for good is told as soon without the receiver's speed and course, and without its course.
UNIT_TEST(GuidanceSimulation_LeavingIsToldAsSoon)
{
  for (auto const type : {VehicleType::Pedestrian, VehicleType::Bicycle})
    for (double const speed : {0.6, 1.4, 5.0})
      for (double const degrees : {30.0, 45.0, 90.0, 150.0})
        for (double const filter : {5.0, 10.0})
          for (uint32_t seed = 1; seed <= 5; ++seed)
          {
            Outing outing;
            outing.m_type = type;
            outing.m_speedMps = speed;
            outing.m_filterMeters = filter;
            outing.m_leaveDegrees = degrees;
            outing.m_leaveMeters = 40;
            outing.m_seed = seed;
            auto const result = GoOut(outing);
            TEST(result.m_offSeconds, (type, speed, degrees, filter, seed));
            for (auto const receiver : {Receiver::Speed, Receiver::Nothing})
            {
              outing.m_receiver = receiver;
              auto const other = GoOut(outing);
              TEST(result.m_offSeconds == other.m_offSeconds, (type, speed, degrees, filter, seed));
              TEST(result.m_shownSeconds == other.m_shownSeconds, (type, speed, degrees, filter, seed));
            }
          }
}

// So it is for one who leaves it faster than they went before, or from a stop.
UNIT_TEST(GuidanceSimulation_LeavingFasterWithoutACourse)
{
  for (auto const & [type, speed, leaveSpeed] :
       {std::tuple(VehicleType::Pedestrian, 1.4, 2.1), std::tuple(VehicleType::Pedestrian, 0.0, 1.4),
        std::tuple(VehicleType::Pedestrian, 0.0, 2.0), std::tuple(VehicleType::Bicycle, 5.0, 7.5),
        std::tuple(VehicleType::Bicycle, 0.0, 5.0)})
    for (double const degrees : {30.0, 45.0, 90.0, 150.0})
      for (double const filter : {0.0, 5.0, 10.0})
        for (uint32_t seed = 1; seed <= 5; ++seed)
        {
          Outing outing;
          outing.m_type = type;
          outing.m_speedMps = speed;
          outing.m_leaveSpeedMps = leaveSpeed;
          outing.m_filterMeters = filter;
          outing.m_leaveDegrees = degrees;
          outing.m_leaveMeters = 60;
          outing.m_seed = seed;
          auto const result = GoOut(outing);
          TEST(result.m_offSeconds, ());
          for (auto const receiver : {Receiver::Speed, Receiver::Nothing})
          {
            outing.m_receiver = receiver;
            TEST(GoOut(outing).m_offSeconds == result.m_offSeconds, (type, speed, leaveSpeed, degrees, filter, seed));
          }
        }
}

// A receiver that tells the speed wrongly, or a wander that does not end, holds the alert for 75 s, not for good.
UNIT_TEST(GuidanceSimulation_WanderIsNotForGood)
{
  Outing outing;
  outing.m_speedMps = 1.4;
  outing.m_wanderMeters = 40;
  outing.m_wanderSeconds = 200;
  auto const result = GoOut(outing);
  TEST(result.m_offSeconds, ());
  TEST_GREATER(*result.m_offSeconds, 60, ());
  TEST_LESS(*result.m_offSeconds, 90, ());
}

// The course off the route, for the way built anew: none on it.
UNIT_TEST(GuidanceSimulation_OffRouteCourse)
{
  Guidance guidance(MakeRoadRoute({kWalkStart, Offset(0, 1000)}), VehicleType::Pedestrian);
  RouteFollower::State state;
  for (int i = 0; i < 20; ++i)
    state = guidance.Update(FixAt(Offset(0, 7 * i), 5 * i));
  TEST(!guidance.GetOffRouteCourse(), ());
  TEST(guidance.GetLastCourse(), ("For a stop skipped on the route too"));
  TEST_ALMOST_EQUAL_ABS(std::remainder(*guidance.GetLastCourse(), 360), 0.0, 2.0, ());
  // East, by the positions alone.
  for (int i = 20; i < 40; ++i)
    state = guidance.Update(FixAt(Offset(7 * (i - 19), 133), 5 * i));
  TEST(state.m_offRoute, ());
  TEST(guidance.GetOffRouteCourse(), ());
  TEST_ALMOST_EQUAL_ABS(*guidance.GetOffRouteCourse(), 90.0, 2.0, ());
  TEST_EQUAL(guidance.GetLastCourse(), guidance.GetOffRouteCourse(), ());
}

// A user along a straight stretch to a turn (north) who turns around, or whose GPS wanders along the line.
struct Stretch
{
  VehicleType m_type = VehicleType::Pedestrian;
  double m_speedMps = 1.4;
  double m_filterMeters = 5;
  // Between the receiver's positions.
  int m_stepSeconds = 1;
  double m_accuracyMeters = 5;
  Receiver m_receiver = Receiver::SpeedAndCourse;
  bool m_isTrack = false;
  // After 60 s: turned around, going on, else standing.
  bool m_turnsBack = false;
  bool m_goesOn = false;
  // The wander: by this course, how far, how long.
  double m_wanderDegrees = 0;
  double m_wanderMeters = 0;
  double m_wanderSeconds = 0;
  uint32_t m_seed = 1;
};

struct StretchResult
{
  // Seconds from the turning around, or from the wander's start: the old turn gone from the panel for good, both panels
  // telling to turn around, the notice of it.
  std::optional<double> m_turnGoneSeconds;
  std::optional<double> m_wrongWaySeconds;
  std::optional<double> m_noticeSeconds;
};

StretchResult WalkStretch(Stretch const & stretch)
{
  double constexpr kEventTime = 60;
  double constexpr kRampSeconds = 6;
  double const start = 1'800'000'000;
  double const turnAt = 200 + stretch.m_speedMps * (stretch.m_goesOn ? 200 : kEventTime) + 12;
  std::vector<m2::PointD> const line = {kWalkStart, Offset(0, turnAt), Offset(500, turnAt)};
  Guidance guidance(stretch.m_isTrack ? MakeTrack(line) : MakeRoadRoute(line, stretch.m_type), stretch.m_type);
  std::mt19937 random(stretch.m_seed);
  std::normal_distribution<double> noise(0, 1);
  StretchResult result;
  double north = 200, driftEast = 0, driftNorth = 0;
  std::optional<m2::PointD> last;
  for (int t = 0; t < 150; ++t)
  {
    double const since = t - kEventTime;
    bool const isBack = stretch.m_turnsBack && since >= 0;
    double const speed = since < 0 || isBack || stretch.m_goesOn ? stretch.m_speedMps : 0;
    north += isBack ? -speed : speed;
    driftEast = 0.9 * driftEast + 0.9 * noise(random);
    driftNorth = 0.9 * driftNorth + 0.9 * noise(random);
    double const share =
        std::clamp(std::min(since, stretch.m_wanderSeconds - since) / kRampSeconds, 0.0, 1.0) * stretch.m_wanderMeters;
    double const speedNoise = 0.1 * noise(random);
    double const courseNoise = 8 * noise(random);
    double const wander = stretch.m_wanderDegrees * M_PI / 180;
    auto const position = Offset(driftEast + share * std::sin(wander), north + driftNorth + share * std::cos(wander));
    if (t % stretch.m_stepSeconds != 0)
      continue;
    if (last && mercator::DistanceOnEarth(*last, position) < stretch.m_filterMeters)
      continue;
    last = position;
    auto fix = FixAt(position, start + t);
    fix.m_horizontalAccuracy = stretch.m_accuracyMeters;
    if (stretch.m_receiver != Receiver::Nothing)
      fix.m_speed = std::max(speed + speedNoise, 0.0);
    if (stretch.m_receiver == Receiver::SpeedAndCourse && speed > 0)
      fix.m_bearing = std::fmod(360 + (isBack ? 180 : 0) + courseNoise, 360);
    auto const state = guidance.Update(fix);

    screen::SidePanelInput input;
    input.m_route.emplace();
    if (state.m_onRoute || state.m_isWander)
      input.m_route->m_metersToTurn = state.m_distanceToTurnMeters;
    input.m_route->m_isTurnDue = state.m_isTurnPanelDue;
    input.m_route->m_isOffRoute = state.m_isOffRouteShown;
    input.m_route->m_metersToRoute = state.m_metersToRouteShown;
    input.m_route->m_isWrongWay = state.m_wrongWay;
    bool const isTurnShown = screen::GetSidePanel(input).m_turn.has_value();
    auto const minimal = screen::GetMinimalPanel(input, false /* isRerouting */);
    // Both agree.
    TEST(isTurnShown || !minimal.m_turn, ());
    if (since < 0)
      continue;
    if (isTurnShown)
      result.m_turnGoneSeconds.reset();
    else if (!result.m_turnGoneSeconds)
      result.m_turnGoneSeconds = since;
    if (minimal.m_state == screen::MinimalState::WrongWay && !result.m_wrongWaySeconds)
      result.m_wrongWaySeconds = since;
    if (state.m_notice == RouteFollower::Notice::TurnAround && !result.m_noticeSeconds)
      result.m_noticeSeconds = since;
  }
  return result;
}

// The old turn, its distance growing, stood in the panel until "turn around" was sure: on foot 16-36 s. By the
// receiver's own course it goes with the position 8 m back, without one by an even way back at the user's pace some
// meters later, both panels tell to turn around; the notice as before.
UNIT_TEST(GuidanceSimulation_TurnedBackTheOldTurnGoes)
{
  for (bool const isTrack : {false, true})
    for (auto const type : {VehicleType::Pedestrian, VehicleType::Bicycle})
      for (auto const receiver : {Receiver::SpeedAndCourse, Receiver::Speed, Receiver::Nothing})
        for (double const filter : {5.0, 10.0})
          for (int const step : {1, 4})
            for (uint32_t seed = 1; seed <= 5; ++seed)
            {
              Stretch stretch;
              stretch.m_type = type;
              stretch.m_speedMps = type == VehicleType::Bicycle ? 5 : 1.4;
              stretch.m_isTrack = isTrack;
              stretch.m_receiver = receiver;
              stretch.m_filterMeters = filter;
              stretch.m_stepSeconds = step;
              stretch.m_turnsBack = true;
              stretch.m_seed = seed;
              auto const result = WalkStretch(stretch);
              bool const hasCourse = receiver == Receiver::SpeedAndCourse;
              TEST(result.m_turnGoneSeconds && result.m_noticeSeconds, (isTrack, type, hasCourse, filter, step, seed));
              TEST(result.m_wrongWaySeconds == result.m_turnGoneSeconds, (isTrack, type, filter, step, seed));
              TEST_LESS_OR_EQUAL(*result.m_turnGoneSeconds,
                                 ((hasCourse ? 10 : 14) + 2 * filter) / stretch.m_speedMps + 2 * step,
                                 (isTrack, type, hasCourse, filter, step, seed));
            }
}

// A wander of the GPS along the route or across it, the user standing or going on, is not turning back.
UNIT_TEST(GuidanceSimulation_WanderIsNotTurningBack)
{
  for (bool const isMoving : {false, true})
    for (auto const type : {VehicleType::Pedestrian, VehicleType::Bicycle})
      for (double const filter : {5.0, 10.0})
        for (double const accuracy : {5.0, 25.0})
          for (double const degrees : {0.0, 90.0, 180.0})
            for (double const meters : {0.0, 15.0, 25.0, 40.0})
              for (double const seconds : {20.0, 40.0, 60.0})
                for (uint32_t seed = 1; seed <= 5; ++seed)
                {
                  Stretch stretch;
                  stretch.m_type = type;
                  stretch.m_speedMps = type == VehicleType::Bicycle ? 5 : 1.4;
                  stretch.m_filterMeters = filter;
                  stretch.m_accuracyMeters = accuracy;
                  stretch.m_goesOn = isMoving;
                  stretch.m_wanderDegrees = degrees;
                  stretch.m_wanderMeters = meters;
                  stretch.m_wanderSeconds = seconds;
                  stretch.m_seed = seed;
                  auto const result = WalkStretch(stretch);
                  TEST(!result.m_wrongWaySeconds && !result.m_noticeSeconds,
                       (isMoving, type, filter, accuracy, degrees, meters, seconds, seed));
                }
}

// By the positions alone a jump of theirs along the route is not turning back, shown for few. A slip back as slow as a
// walk looks the same and is not simulated here.
UNIT_TEST(GuidanceSimulation_JumpBackWithoutACourse)
{
  size_t walks = 0, shown = 0;
  for (auto const receiver : {Receiver::Speed, Receiver::Nothing})
    for (double const filter : {0.0, 5.0, 10.0})
      for (double const degrees : {0.0, 90.0, 180.0})
        for (double const meters : {0.0, 15.0, 25.0, 40.0})
          for (double const seconds : {20.0, 40.0, 60.0})
            for (uint32_t seed = 1; seed <= 5; ++seed)
            {
              Stretch stretch;
              stretch.m_receiver = receiver;
              stretch.m_filterMeters = filter;
              stretch.m_goesOn = true;
              stretch.m_wanderDegrees = degrees;
              stretch.m_wanderMeters = meters;
              stretch.m_wanderSeconds = seconds;
              stretch.m_seed = seed;
              ++walks;
              shown += WalkStretch(stretch).m_wrongWaySeconds ? 1 : 0;
            }
  LOG(LINFO, ("Told to turn around", shown, "of", walks));
  TEST_LESS_OR_EQUAL(shown, walks / 20, ());
}

// Turned back some meters before the far end of an out-and-back: that is its way back, not against it.
UNIT_TEST(GuidanceSimulation_BackBeforeTheFarEndIsNotAgainst)
{
  for (bool const hasCourse : {true, false})
    for (double const before : {5.0, 15.0, 30.0})
    {
      Guidance guidance(MakeTrack({kWalkStart, Offset(0, 300), kWalkStart}), VehicleType::Pedestrian);
      double north = 100;
      bool isBack = false;
      for (int t = 0; t < 300 && north > 50; ++t)
      {
        isBack |= north > 300 - before;
        north += isBack ? -1.4 : 1.4;
        auto fix = FixAt(Offset(0, north), 1'800'000'000 + t);
        if (hasCourse)
        {
          fix.m_speed = 1.4;
          fix.m_bearing = isBack ? 180 : 0;
        }
        TEST(!guidance.Update(fix).m_wrongWay, (hasCourse, before, t, north));
      }
    }
}
}  // namespace guidance_simulation_tests
