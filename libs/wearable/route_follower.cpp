#include "wearable/route_follower.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <limits>
#include <vector>

namespace wearable
{
namespace
{
using routing::turns::TurnItem;

// The destination counts as reached this close.
double constexpr kFinishMeters = 20;
// A stop or the destination is reached this close to it in a straight line, also from another side than the
// route's, as Ferrostar's arrival (our choice of the distance: the GPS's error plus a few steps).
double constexpr kReachedMeters = 25;
// Of a route whose start is this near its end, as a loop, the end counts by the straight line only after
// half the route: not at its start.
double constexpr kLoopMeters = 2 * kReachedMeters;
double constexpr kLoopCompletion = 0.5;
// The turn after the next one is told with it when it comes this soon after it, as Valhalla joins two
// maneuvers (13 s), or within the next one's notice.
double constexpr kThenTurnSeconds = 13;
// The first notice is given 35 s before the turn, as Valhalla's early pre-transition, within these
// distances, plus the lead.
double constexpr kApproachingSeconds = 35;
double constexpr kApproachingMinMeters = 200;
double constexpr kApproachingMaxMeters = 2000;
// No first notice for a turn this close when it becomes the next one: the second one comes soon.
double constexpr kApproachingSkipMeters = 170;
// The second notice is given 10 s before the turn, as Valhalla's final one, within these distances. On foot
// at least 30 m (our choice): with the saving GPS a position comes every 20 m, one must fall before the turn.
// In a vehicle at least Valhalla's 40 m.
double constexpr kTurnLeadSeconds = 10;
double constexpr kTurnLeadPedestrian[] = {30, 50};
double constexpr kTurnLeadVehicle[] = {40, 250};
// Below this the route's time to the turn tells no speed.
double constexpr kMinTimeToTurnSeconds = 1;

bool IsNoticeable(TurnItem const & turn)
{
  return !turn.IsTurnNone() && !turn.IsTurnReachedYourDestination();
}
}  // namespace

RouteFollower::RouteFollower(std::shared_ptr<routing::Route> route, routing::VehicleType type)
  : m_route(std::move(route))
  , m_type(type)
  , m_matchingThresholdMeters(routing::GetRoutingSettings(type).m_matchingThresholdM)
{
  ASSERT(m_route && m_route->IsValid(), ());
}

double RouteFollower::GetLeadMeters(double speedMps) const
{
  // Public transport is guided on foot between its stops.
  bool const onFoot = m_type == routing::VehicleType::Pedestrian || m_type == routing::VehicleType::Transit;
  auto const & lead = onFoot ? kTurnLeadPedestrian : kTurnLeadVehicle;
  return std::clamp(kTurnLeadSeconds * speedMps, lead[0], lead[1]);
}

RouteFollower::Notice RouteFollower::GetNotice(TurnItem const & turn, double distanceMeters, double speedMps)
{
  if (!IsNoticeable(turn))
    return Notice::None;
  if (turn.m_index != m_noticeTurn)
  {
    m_noticeTurn = turn.m_index;
    m_approachingGiven = distanceMeters <= kApproachingSkipMeters;
    m_turnGiven = false;
  }
  double const leadMeters = GetLeadMeters(speedMps);
  if (!m_turnGiven && distanceMeters <= leadMeters)
  {
    m_approachingGiven = m_turnGiven = true;
    return Notice::Turn;
  }
  double const approachingMeters =
      std::clamp(kApproachingSeconds * speedMps, kApproachingMinMeters, kApproachingMaxMeters) + leadMeters;
  if (!m_approachingGiven && distanceMeters <= approachingMeters)
  {
    m_approachingGiven = true;
    return Notice::Approaching;
  }
  return Notice::None;
}

double RouteFollower::GetDistanceToRoute(m2::PointD const & point) const
{
  auto const & points = m_route->GetPoly().GetPoints();
  double nearest = std::numeric_limits<double>::max();
  for (size_t i = 1; i < points.size(); ++i)
  {
    m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(points[i - 1], points[i]).ClosestPointTo(point);
    nearest = std::min(nearest, mercator::DistanceOnEarth(point, closest));
  }
  return nearest;
}

RouteFollower::State RouteFollower::Update(location::GpsInfo const & info)
{
  // As RoutingSession: an uncertain fix must not move along a track, whose matching relies on order.
  if (m_route->IsTrack() && info.m_horizontalAccuracy > m_matchingThresholdMeters)
  {
    State state = m_last;
    state.m_notice = Notice::None;
    return state;
  }

  State state;
  m2::PointD const position = mercator::FromLatLon(info.m_latitude, info.m_longitude);
  state.m_onRoute = m_route->MoveIterator(info);
  // As RoutingSession::PassCheckpoints: the position is matched within the part up to the next stop; the
  // stop is reached also when the user comes to it from another side.
  while (m_route->GetCurrentSubrouteIdx() + 1 < m_route->GetSubrouteCount())
  {
    auto const & stop = m_route->GetSubrouteAttrs(m_route->GetCurrentSubrouteIdx()).GetFinish().GetPoint();
    bool const passed = state.m_onRoute && m_route->IsSubroutePassed(m_route->GetCurrentSubrouteIdx());
    if (!passed && mercator::DistanceOnEarth(position, stop) > kReachedMeters)
      break;
    m_route->PassNextSubroute();
    state.m_stopReached = true;
    // The next part is matched from the stop.
    if (!passed)
      state.m_onRoute = m_route->MoveIterator(info);
  }
  m_offRouteCount = state.m_onRoute ? 0 : m_offRouteCount + 1;

  state.m_distanceToEndMeters = m_route->GetCurrentDistanceToEndMeters();
  state.m_timeToEndSeconds = m_route->GetCurrentTimeToEndSec();
  double const total = m_route->GetTotalDistanceMeters();
  state.m_completion = total > 0 ? std::clamp(1 - state.m_distanceToEndMeters / total, 0.0, 1.0) : 0;
  state.m_finished = state.m_onRoute && state.m_distanceToEndMeters < kFinishMeters;
  if (!state.m_finished && m_route->GetCurrentSubrouteIdx() + 1 == m_route->GetSubrouteCount())
  {
    auto const & points = m_route->GetPoly().GetPoints();
    bool const isLoop = mercator::DistanceOnEarth(points.front(), points.back()) < kLoopMeters;
    state.m_finished = mercator::DistanceOnEarth(position, points.back()) <= kReachedMeters &&
                       (!isLoop || state.m_completion >= kLoopCompletion);
  }

  std::vector<routing::turns::TurnItemDist> turns;
  m_route->GetNextTurns(turns);
  ASSERT(!turns.empty(), ());
  TurnItem const & turn = turns.front().m_turnItem;
  state.m_distanceToTurnMeters = turns.front().m_distMeters;
  state.m_turn = turn.m_turn;
  state.m_pedestrianTurn = turn.m_pedestrianTurn;
  state.m_exitNum = turn.m_exitNum;
  // The speed the route plans to the turn, as Valhalla times its notices by the route: the GPS speed is 0
  // at a stop and jumps after it. Without the route's time, the GPS's.
  double const timeToTurn = m_route->GetCurrentTimeToNearestTurnSec();
  double const speedMps =
      timeToTurn >= kMinTimeToTurnSeconds ? state.m_distanceToTurnMeters / timeToTurn : std::max(info.m_speed, 0.0);
  double const thenMeters = std::max(kThenTurnSeconds * speedMps, GetLeadMeters(speedMps));
  if (turns.size() > 1 && turns[1].m_distMeters - state.m_distanceToTurnMeters < thenMeters)
  {
    state.m_thenTurn = turns[1].m_turnItem.m_turn;
    state.m_thenPedestrianTurn = turns[1].m_turnItem.m_pedestrianTurn;
  }
  routing::RouteSegment::RoadNameInfo street;
  m_route->GetNextTurnStreetName(street);
  state.m_nextStreet = street.m_name.empty() ? street.m_ref : street.m_name;

  if (!state.m_onRoute)
    state.m_distanceToRouteMeters = GetDistanceToRoute(mercator::FromLatLon(info.m_latitude, info.m_longitude));

  // Off the route the next turn is one the user is not heading to.
  if (state.m_onRoute)
    state.m_notice = GetNotice(turn, state.m_distanceToTurnMeters, speedMps);
  m_last = state;
  return state;
}

std::string DebugPrint(RouteFollower::Notice notice)
{
  switch (notice)
  {
  case RouteFollower::Notice::None: return "None";
  case RouteFollower::Notice::Approaching: return "Approaching";
  case RouteFollower::Notice::Turn: return "Turn";
  }
  UNREACHABLE();
}
}  // namespace wearable
