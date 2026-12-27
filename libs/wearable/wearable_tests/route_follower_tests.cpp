#include "testing/testing.hpp"

#include "wearable/elevation_profile.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_follower.hpp"
#include "wearable/wearable_framework.hpp"

#include "routing/routing_helpers.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace route_follower_tests
{
using namespace routing;
using namespace wearable;

// About 70 m between points; the first point repeats because the route drops the first one.
m2::PointD const kStart = mercator::FromLatLon(53.9, 27.56);
double constexpr kStep = 0.001;
std::vector<m2::PointD> const kGeometry = {kStart, kStart, kStart + m2::PointD(0, kStep),
                                           kStart + m2::PointD(kStep, kStep), kStart + m2::PointD(kStep, 2 * kStep)};

std::shared_ptr<Route> MakeRoute()
{
  std::vector<turns::TurnItem> const turns = {turns::TurnItem(1, turns::CarDirection::None),
                                              turns::TurnItem(2, turns::CarDirection::TurnRight),
                                              turns::TurnItem(3, turns::CarDirection::TurnLeft),
                                              turns::TurnItem(4, turns::CarDirection::ReachedYourDestination)};
  std::vector<RouteSegment::RoadNameInfo> const names = {{"First"}, {"Second"}, {"Third"}, {"Fourth"}};
  std::vector<RouteSegment> segments;
  for (size_t i = 0; i < turns.size(); ++i)
  {
    segments.emplace_back(Segment(0, 0, static_cast<uint32_t>(i), true), turns[i],
                          geometry::PointWithAltitude(kGeometry[i + 1], geometry::kDefaultAltitudeMeters), names[i]);
  }
  FillSegmentInfo({0, 10, 20, 30}, segments);

  auto route = std::make_shared<Route>();
  route->SetGeometry(kGeometry.begin(), kGeometry.end());
  route->SetRouteSegments(std::move(segments));
  return route;
}

location::GpsInfo Gps(m2::PointD const & p)
{
  location::GpsInfo info;
  ms::LatLon const latLon = mercator::ToLatLon(p);
  info.m_latitude = latLon.m_lat;
  info.m_longitude = latLon.m_lon;
  info.m_horizontalAccuracy = 5;
  return info;
}

UNIT_TEST(RouteFollower_Guidance)
{
  RouteFollower follower(MakeRoute(), VehicleType::Bicycle);

  // Halfway to the first turn.
  auto state = follower.Update(Gps(kStart + m2::PointD(0, kStep / 2)));
  TEST(state.m_onRoute, ());
  TEST(!state.m_finished, ());
  TEST_EQUAL(state.m_turn, turns::CarDirection::TurnRight, ());
  // The left turn comes some 10 s by the route after the right one: told with it.
  TEST_EQUAL(state.m_thenTurn, turns::CarDirection::TurnLeft, ());
  double const segment = mercator::DistanceOnEarth(kGeometry[1], kGeometry[2]);
  TEST_ALMOST_EQUAL_ABS(state.m_distanceToTurnMeters, segment / 2, 1.0, ());
  TEST_GREATER(state.m_distanceToEndMeters, state.m_distanceToTurnMeters, ());
  TEST_GREATER(state.m_timeToEndSeconds, 0, ());

  // After the first turn the next one is left.
  state = follower.Update(Gps(kStart + m2::PointD(kStep / 2, kStep)));
  TEST(state.m_onRoute, ());
  TEST_EQUAL(state.m_turn, turns::CarDirection::TurnLeft, ());

  // Far from the route, with the distance back to it.
  m2::PointD const away = kStart + m2::PointD(-0.05, 0);
  state = follower.Update(Gps(away));
  TEST(!state.m_onRoute, ());
  TEST_ALMOST_EQUAL_ABS(state.m_distanceToRouteMeters, mercator::DistanceOnEarth(away, kStart), 1.0, ());
  TEST_EQUAL(follower.GetOffRouteCount(), 1, ());

  // At the end.
  state = follower.Update(Gps(kGeometry.back()));
  TEST(state.m_onRoute, ());
  TEST_EQUAL(follower.GetOffRouteCount(), 0, ());
  TEST(state.m_finished, (state.m_distanceToEndMeters));
}

std::shared_ptr<Route> BuildTrack(VehicleType type, std::vector<m2::PointD> const & points,
                                  geometry::Altitude firstAltitude = geometry::kDefaultAltitudeMeters)
{
  kml::TrackGeometry track;
  for (size_t i = 0; i < points.size(); ++i)
    track.emplace_back(points[i], static_cast<geometry::Altitude>(firstAltitude + 10 * i));
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<Route> route;
  TEST_EQUAL(builder.BuildTrack(type, points.front(), track, route), RouterResultCode::NoError, ());
  TEST(route && route->IsValid() && route->IsTrack(), ());
  return route;
}

UNIT_TEST(RouteFollower_Track)
{
  // North, right to the east, left to the north: about 65 m each.
  std::vector<m2::PointD> const track(kGeometry.begin() + 1, kGeometry.end());
  auto const route = BuildTrack(VehicleType::Pedestrian, track, 300);
  double length = 0;
  for (size_t i = 1; i < track.size(); ++i)
    length += mercator::DistanceOnEarth(track[i - 1], track[i]);
  TEST_ALMOST_EQUAL_ABS(route->GetTotalDistanceMeters(), length, 1.0, ());
  TEST_GREATER(route->GetTotalTimeSec(), 0, ());

  // The heights of the track points: 300, 310, 320, 330.
  auto const profile = MakeElevationProfile(*route, 100);
  TEST(!profile.IsEmpty(), ());
  TEST_EQUAL(profile.m_ascentMeters, 30, ());
  TEST_EQUAL(profile.m_minAltitude, 300, ());
  TEST_EQUAL(profile.m_maxAltitude, 330, ());

  RouteFollower follower(route, VehicleType::Pedestrian);
  auto state = follower.Update(Gps(kStart + m2::PointD(0, kStep / 2)));
  TEST(state.m_onRoute, ());
  // Turn hints where the track bends, as the phone gives them.
  TEST_EQUAL(state.m_pedestrianTurn, turns::PedestrianDirection::TurnRight, ());
  // The left turn is some 45 s of walking after it: told on its own, not as "then".
  TEST_EQUAL(state.m_thenPedestrianTurn, turns::PedestrianDirection::None, ());
  TEST_GREATER(state.m_completion, 0.1, ());
  TEST_LESS(state.m_completion, 0.3, ());

  state = follower.Update(Gps(kStart + m2::PointD(kStep / 2, kStep)));
  TEST_EQUAL(state.m_pedestrianTurn, turns::PedestrianDirection::TurnLeft, ());

  // An uncertain fix does not move along a track.
  auto inaccurate = Gps(track.back());
  inaccurate.m_horizontalAccuracy = 100;
  auto const kept = follower.Update(inaccurate);
  TEST(!kept.m_finished, ());
  TEST_ALMOST_EQUAL_ABS(kept.m_distanceToEndMeters, state.m_distanceToEndMeters, 0.1, ());

  state = follower.Update(Gps(track.back()));
  TEST(state.m_finished, ());
}

UNIT_TEST(RouteFollower_Stops)
{
  // A stop at the second point: the route has two parts.
  auto route = MakeRoute();
  auto const at = [](size_t i) { return geometry::PointWithAltitude(kGeometry[i], geometry::kDefaultAltitudeMeters); };
  route->SetSubroutes(std::vector<Route::SubrouteAttrs>{{at(1), at(2), 0, 2}, {at(2), at(4), 2, 4}});
  RouteFollower follower(route, VehicleType::Pedestrian);

  auto state = follower.Update(Gps(kStart + m2::PointD(0, kStep / 2)));
  TEST(state.m_onRoute, ());
  TEST(!state.m_stopReached, ());
  // To the stop, not to the end.
  double const step = mercator::DistanceOnEarth(kGeometry[1], kGeometry[2]);
  TEST(state.m_metersToStop, ());
  TEST_ALMOST_EQUAL_ABS(*state.m_metersToStop, step / 2, 1.0, ());
  // Off the route it stays.
  auto const aside = follower.Update(Gps(kStart + m2::PointD(kStep, kStep / 2)));
  TEST(!aside.m_onRoute, ());
  TEST_EQUAL(aside.m_metersToStop, state.m_metersToStop, ());

  state = follower.Update(Gps(kGeometry[2]));
  TEST(state.m_stopReached, ());
  TEST(!state.m_finished, ());

  // The next part is followed.
  state = follower.Update(Gps(kGeometry[2] + m2::PointD(kStep / 2, 0)));
  TEST(state.m_onRoute, ());
  TEST(!state.m_stopReached, ());
  TEST_LESS(state.m_distanceToEndMeters, 120, ());
  // The finish is not a stop.
  TEST(!state.m_metersToStop, ());

  state = follower.Update(Gps(kGeometry[4]));
  TEST(state.m_finished, ());
}

// A point some meters east of another, in mercator at this latitude.
m2::PointD East(m2::PointD const & point, double meters)
{
  return point + m2::PointD(mercator::MetersToMercator(meters) / std::cos(mercator::YToLat(point.y) * M_PI / 180), 0);
}

// A point some meters north of another, in mercator at this latitude.
m2::PointD North(m2::PointD const & point, double meters)
{
  return point + m2::PointD(0, mercator::MetersToMercator(meters) / std::cos(mercator::YToLat(point.y) * M_PI / 180));
}

UNIT_TEST(RouteFollower_FinishFromAnotherSide)
{
  auto const route = MakeRoute();
  // Matched as a walk, within 20 m, as the router sets the routes it builds.
  route->SetRoutingSettings(GetRoutingSettings(VehicleType::Pedestrian));
  route->SetSubroutes(std::vector<Route::SubrouteAttrs>{
      {geometry::PointWithAltitude(kGeometry[1], 0), geometry::PointWithAltitude(kGeometry[4], 0), 0, 4}});
  RouteFollower follower(route, VehicleType::Pedestrian);
  TEST(follower.Update(Gps(kGeometry[3])).m_onRoute, ());
  // Coming to the end from the east, off the route's line, which comes from the south: 40 m from it not yet,
  // 22 m from it reached, with no reroute.
  auto const far = follower.Update(Gps(East(kGeometry[4], 40)));
  TEST(!far.m_onRoute, ());
  TEST(!far.m_finished, ());
  auto const near = follower.Update(Gps(East(kGeometry[4], 22)));
  TEST(!near.m_onRoute, ());
  TEST(near.m_finished, ());
}

UNIT_TEST(RouteFollower_LoopNotFinishedAtItsStart)
{
  // A loop of about 280 m starting and ending at one point.
  m2::PointD const s = kStart;
  auto const route = BuildTrack(VehicleType::Pedestrian, {s, s + m2::PointD(0, 0.0006), s + m2::PointD(0.0006, 0.0006),
                                                          s + m2::PointD(0.0006, 0), s + m2::PointD(0, 0.00001)});
  RouteFollower follower(route, VehicleType::Pedestrian);
  // At its start the end is near: not finished.
  TEST(!follower.Update(Gps(s)).m_finished, ());
  TEST(!follower.Update(Gps(North(s, 15))).m_finished, ());
}

UNIT_TEST(RouteFollower_StopFromAnotherSide)
{
  auto const route = MakeRoute();
  // Matched as a walk, within 20 m, as the router sets the routes it builds.
  route->SetRoutingSettings(GetRoutingSettings(VehicleType::Pedestrian));
  auto const at = [](size_t i) { return geometry::PointWithAltitude(kGeometry[i], geometry::kDefaultAltitudeMeters); };
  route->SetSubroutes(std::vector<Route::SubrouteAttrs>{{at(1), at(2), 0, 2}, {at(2), at(4), 2, 4}});
  RouteFollower follower(route, VehicleType::Pedestrian);
  TEST(follower.Update(Gps(kStart + m2::PointD(0, kStep / 4))).m_onRoute, ());
  // 22 m north of the stop, beyond the route's corner: the stop is reached, the next part followed.
  auto const state = follower.Update(Gps(North(kGeometry[2], 22)));
  TEST(state.m_stopReached, ());
  TEST(!state.m_finished, ());
  TEST_EQUAL(route->GetCurrentSubrouteIdx(), 1, ());
}

// A fix moving with a course, in degrees clockwise from the north.
location::GpsInfo Moving(m2::PointD const & p, double bearing)
{
  auto info = Gps(p);
  info.m_bearing = bearing;
  info.m_speed = 1.4;
  return info;
}

UNIT_TEST(RouteFollower_WrongWay)
{
  auto const route = MakeRoute();
  route->SetRoutingSettings(GetRoutingSettings(VehicleType::Pedestrian));
  RouteFollower follower(route, VehicleType::Pedestrian);
  // North along the first stretch, then back south: shown 8 m back from the farthest fix (the fixes are some 6.5 m
  // apart), told once, after three fixes going back and 20 m of way back (at the fifth one).
  for (double y : {0.2, 0.5, 0.8})
    TEST(!follower.Update(Moving(kStart + m2::PointD(0, kStep * y), 0)).m_wrongWay, ());
  m2::PointD const farthest = kStart + m2::PointD(0, kStep * 0.8);
  std::vector<RouteFollower::Notice> notices;
  for (double y : {0.7, 0.6, 0.5, 0.4, 0.3})
  {
    m2::PointD const point = kStart + m2::PointD(0, kStep * y);
    auto const state = follower.Update(Moving(point, 180));
    notices.push_back(state.m_notice);
    TEST_EQUAL(state.m_wrongWay, mercator::DistanceOnEarth(farthest, point) >= 8, (y));
  }
  TEST_EQUAL(std::count(notices.begin(), notices.end(), RouteFollower::Notice::TurnAround), 1, (notices));
  TEST_EQUAL(notices[4], RouteFollower::Notice::TurnAround, ());
  // Turned around: right again.
  TEST(!follower.Update(Moving(kStart + m2::PointD(0, kStep * 0.35), 0)).m_wrongWay, ());

  // Without the GPS's course, as standing or the saving GPS: from the positions some 13 m apart.
  RouteFollower still(MakeRoute(), VehicleType::Pedestrian);
  TEST(!still.Update(Gps(kStart + m2::PointD(0, kStep * 0.9))).m_wrongWay, ());
  bool wrongWay = false;
  for (double y = 0.7; y > 0.05; y -= 0.2)
    wrongWay = still.Update(Gps(kStart + m2::PointD(0, kStep * y))).m_wrongWay;
  TEST(wrongWay, ());
}

UNIT_TEST(RouteFollower_StepsBackAreNotWrongWay)
{
  // With a position each second, a few steps back (to look at something) are not a way back: 7 m.
  auto const route = MakeRoute();
  route->SetRoutingSettings(GetRoutingSettings(VehicleType::Pedestrian));
  RouteFollower follower(route, VehicleType::Pedestrian);
  for (double y : {0.2, 0.3, 0.4})
    follower.Update(Moving(kStart + m2::PointD(0, kStep * y), 0));
  double const stepY = kStep * 1.4 / mercator::DistanceOnEarth(kStart, kStart + m2::PointD(0, kStep));
  for (int i = 1; i <= 5; ++i)
  {
    auto const state = follower.Update(Moving(kStart + m2::PointD(0, kStep * 0.4 - stepY * i), 180));
    TEST(!state.m_wrongWay, (i));
    TEST_NOT_EQUAL(state.m_notice, RouteFollower::Notice::TurnAround, (i));
  }
}

UNIT_TEST(RouteFollower_SnapsWithinTheGpsError)
{
  m2::PointD const onLine = kStart + m2::PointD(0, kStep / 2);
  auto const at = [&](double meters, double accuracy, VehicleType type)
  {
    auto const route = MakeRoute();
    route->SetRoutingSettings(GetRoutingSettings(type));
    RouteFollower follower(route, type);
    // Along it before: which way is told by the way done.
    double const perMeter = kStep / 2 / mercator::DistanceOnEarth(kStart, onLine);
    RouteFollower::State state;
    for (double const before : {24, 12, 0})
    {
      auto info = Gps(East(onLine - m2::PointD(0, before * perMeter), meters));
      info.m_horizontalAccuracy = accuracy;
      state = follower.Update(info);
      if (before == 24)
        TEST_LESS(state.m_routeBearing, 0, ());
    }
    return state;
  };
  // On foot within the GPS's error, at most 10 m: shown on the route, along it.
  auto state = at(4, 5, VehicleType::Pedestrian);
  TEST(state.m_snapped, ());
  TEST_ALMOST_EQUAL_ABS(mercator::DistanceOnEarth(state.m_shownPoint, onLine), 0.0, 0.5, ());
  TEST_ALMOST_EQUAL_ABS(state.m_routeBearing, 0.0, 1.0, ());
  TEST(at(8, 10, VehicleType::Pedestrian).m_snapped, ());
  // Beyond the error, or beyond 10 m with a poor fix: a path beside the route, shown where the user is.
  TEST(!at(8, 5, VehicleType::Pedestrian).m_snapped, ());
  state = at(15, 30, VehicleType::Pedestrian);
  TEST(state.m_onRoute, ());
  TEST(!state.m_snapped, ());
  TEST_LESS(state.m_routeBearing, 0, ());
  // By bicycle within the route's matching.
  TEST(at(25, 5, VehicleType::Bicycle).m_snapped, ());
}

UNIT_TEST(RouteFollower_TurnNotices)
{
  // About 390 m north, then right to the east for 260 m.
  double constexpr kLong = 0.006;
  auto const route = BuildTrack(VehicleType::Pedestrian,
                                {kStart, kStart + m2::PointD(0, kLong), kStart + m2::PointD(kLong * 2 / 3, kLong)});
  RouteFollower follower(route, VehicleType::Pedestrian);
  m2::PointD const turn = kStart + m2::PointD(0, kLong);
  auto const at = [&](double metersBeforeTurn)
  {
    double const meters = mercator::DistanceOnEarth(kStart, turn);
    return follower.Update(Gps(turn + (kStart - turn) * (metersBeforeTurn / meters)));
  };

  auto state = at(350);
  TEST_EQUAL(state.m_pedestrianTurn, turns::PedestrianDirection::TurnRight, ());
  TEST_EQUAL(state.m_notice, RouteFollower::Notice::None, ());
  // The finish is minutes of walking after the turn: no "then".
  TEST_EQUAL(state.m_thenPedestrianTurn, turns::PedestrianDirection::None, ());
  // Walking: some 200 m before, then at least 30 m before the turn, so that a position every 20 m of the
  // saving GPS falls before it; each once.
  TEST_EQUAL(at(200).m_notice, RouteFollower::Notice::Approaching, ());
  TEST_EQUAL(at(150).m_notice, RouteFollower::Notice::None, ());
  TEST_EQUAL(at(40).m_notice, RouteFollower::Notice::None, ());
  TEST_EQUAL(at(28).m_notice, RouteFollower::Notice::Turn, ());
  TEST_EQUAL(at(10).m_notice, RouteFollower::Notice::None, ());
}

UNIT_TEST(RouteFollower_NoApproachingNoticeForCloseTurn)
{
  RouteFollower follower(MakeRoute(), VehicleType::Pedestrian);
  // The first turn is some 35 m away, within the notice at the turn: that one at once, no first one.
  TEST_EQUAL(follower.Update(Gps(kStart + m2::PointD(0, kStep / 2))).m_notice, RouteFollower::Notice::Turn, ());
  TEST_EQUAL(follower.Update(Gps(kStart + m2::PointD(0, kStep * 0.9))).m_notice, RouteFollower::Notice::None, ());
}
}  // namespace route_follower_tests
