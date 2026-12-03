#include "testing/testing.hpp"

#include "wearable/route_follower.hpp"

#include "routing/routing_helpers.hpp"

#include "geometry/mercator.hpp"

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
  RouteFollower follower(MakeRoute());

  // Halfway to the first turn.
  auto state = follower.Update(Gps(kStart + m2::PointD(0, kStep / 2)));
  TEST(state.m_onRoute, ());
  TEST(!state.m_finished, ());
  TEST_EQUAL(state.m_turn, turns::CarDirection::TurnRight, ());
  double const segment = mercator::DistanceOnEarth(kGeometry[1], kGeometry[2]);
  TEST_ALMOST_EQUAL_ABS(state.m_distanceToTurnMeters, segment / 2, 1.0, ());
  TEST_GREATER(state.m_distanceToEndMeters, state.m_distanceToTurnMeters, ());
  TEST_GREATER(state.m_timeToEndSeconds, 0, ());

  // After the first turn the next one is left.
  state = follower.Update(Gps(kStart + m2::PointD(kStep / 2, kStep)));
  TEST(state.m_onRoute, ());
  TEST_EQUAL(state.m_turn, turns::CarDirection::TurnLeft, ());

  // Far from the route.
  state = follower.Update(Gps(kStart + m2::PointD(-0.05, 0)));
  TEST(!state.m_onRoute, ());
  TEST_EQUAL(follower.GetOffRouteCount(), 1, ());

  // At the end.
  state = follower.Update(Gps(kGeometry.back()));
  TEST(state.m_onRoute, ());
  TEST_EQUAL(follower.GetOffRouteCount(), 0, ());
  TEST(state.m_finished, (state.m_distanceToEndMeters));
}

UNIT_TEST(RouteFollower_Track)
{
  std::vector<m2::PointD> const track(kGeometry.begin() + 1, kGeometry.end());
  double constexpr kSpeed = 1.25;
  auto const route = MakeTrackRoute(track, kSpeed);
  TEST(route->IsValid(), ());
  double length = 0;
  for (size_t i = 1; i < track.size(); ++i)
    length += mercator::DistanceOnEarth(track[i - 1], track[i]);
  TEST_ALMOST_EQUAL_ABS(route->GetTotalDistanceMeters(), length, 1.0, ());
  TEST_ALMOST_EQUAL_ABS(route->GetTotalTimeSec(), length / kSpeed, 1.0, ());

  RouteFollower follower(route);
  auto state = follower.Update(Gps(kStart + m2::PointD(0, kStep / 2)));
  TEST(state.m_onRoute, ());
  // No turns on a track: the next one is the finish.
  TEST_EQUAL(state.m_pedestrianTurn, turns::PedestrianDirection::ReachedYourDestination, ());
  TEST_ALMOST_EQUAL_ABS(state.m_distanceToTurnMeters, state.m_distanceToEndMeters, 1.0, ());

  state = follower.Update(Gps(track.back()));
  TEST(state.m_finished, ());
}
}  // namespace route_follower_tests
