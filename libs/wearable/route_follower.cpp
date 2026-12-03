#include "wearable/route_follower.hpp"

#include "routing/routing_helpers.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

namespace wearable
{
namespace
{
// The destination counts as reached this close.
double constexpr kFinishMeters = 20;
}  // namespace

std::shared_ptr<routing::Route> MakeTrackRoute(std::vector<m2::PointD> const & points, double speedMetersPerSecond)
{
  using namespace routing;
  ASSERT_GREATER(points.size(), 1, ());
  ASSERT_GREATER(speedMetersPerSecond, 0, ());

  // The route drops the information of its first point.
  std::vector<m2::PointD> geometry;
  geometry.reserve(points.size() + 1);
  geometry.push_back(points.front());
  geometry.insert(geometry.end(), points.begin(), points.end());

  std::vector<RouteSegment> segments;
  std::vector<double> times;
  segments.reserve(geometry.size() - 1);
  times.reserve(geometry.size() - 1);
  double time = 0;
  for (size_t i = 1; i < geometry.size(); ++i)
  {
    time += mercator::DistanceOnEarth(geometry[i - 1], geometry[i]) / speedMetersPerSecond;
    times.push_back(time);
    auto const index = static_cast<uint32_t>(i);
    turns::TurnItem const turn = i + 1 == geometry.size()
                                   ? turns::TurnItem(index, turns::PedestrianDirection::ReachedYourDestination)
                                   : turns::TurnItem(index, turns::PedestrianDirection::None);
    segments.emplace_back(Segment(kFakeNumMwmId, 0, index - 1, true), turn,
                          geometry::PointWithAltitude(geometry[i], geometry::kDefaultAltitudeMeters),
                          RouteSegment::RoadNameInfo());
  }
  FillSegmentInfo(times, segments);

  auto route = std::make_shared<Route>();
  route->SetGeometry(geometry.begin(), geometry.end());
  route->SetRouteSegments(std::move(segments));
  return route;
}

RouteFollower::RouteFollower(std::shared_ptr<routing::Route> route) : m_route(std::move(route))
{
  ASSERT(m_route && m_route->IsValid(), ());
}

RouteFollower::State RouteFollower::Update(location::GpsInfo const & info)
{
  State state;
  state.m_onRoute = m_route->MoveIterator(info);
  m_offRouteCount = state.m_onRoute ? 0 : m_offRouteCount + 1;

  state.m_distanceToEndMeters = m_route->GetCurrentDistanceToEndMeters();
  state.m_timeToEndSeconds = m_route->GetCurrentTimeToEndSec();
  state.m_finished = state.m_onRoute && state.m_distanceToEndMeters < kFinishMeters;

  routing::turns::TurnItem turn;
  m_route->GetNearestTurn(state.m_distanceToTurnMeters, turn);
  state.m_turn = turn.m_turn;
  state.m_pedestrianTurn = turn.m_pedestrianTurn;
  state.m_exitNum = turn.m_exitNum;
  routing::RouteSegment::RoadNameInfo street;
  m_route->GetNextTurnStreetName(street);
  state.m_nextStreet = street.m_name.empty() ? street.m_ref : street.m_name;
  return state;
}
}  // namespace wearable
