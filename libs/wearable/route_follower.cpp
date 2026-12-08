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
// As the phone's turns::NotificationManager: the turn after the next one is told when it is this close
// to the next one.
double constexpr kThenTurnMeters = 400;
// The first notice is given from 30 s before the turn, within these distances, plus the lead.
double constexpr kApproachingSeconds = 30;
double constexpr kApproachingMinMeters = 200;
double constexpr kApproachingMaxMeters = 2000;
// No first notice for a turn this close when it becomes the next one: the second one comes soon.
double constexpr kApproachingSkipMeters = 170;
// The second notice is given 8 s before the turn, within these distances.
double constexpr kTurnLeadSeconds = 8;
double constexpr kTurnLeadPedestrian[] = {15, 25};
double constexpr kTurnLeadVehicle[] = {35, 150};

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
  // Public transport is guided on foot between its stops.
  bool const onFoot = m_type == routing::VehicleType::Pedestrian || m_type == routing::VehicleType::Transit;
  auto const & lead = onFoot ? kTurnLeadPedestrian : kTurnLeadVehicle;
  double const leadMeters = std::clamp(kTurnLeadSeconds * speedMps, lead[0], lead[1]);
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
  state.m_onRoute = m_route->MoveIterator(info);
  m_offRouteCount = state.m_onRoute ? 0 : m_offRouteCount + 1;
  // As RoutingSession::PassCheckpoints: the position is matched within the part up to the next stop.
  while (state.m_onRoute && m_route->GetCurrentSubrouteIdx() + 1 < m_route->GetSubrouteCount() &&
         m_route->IsSubroutePassed(m_route->GetCurrentSubrouteIdx()))
  {
    m_route->PassNextSubroute();
    state.m_stopReached = true;
  }

  state.m_distanceToEndMeters = m_route->GetCurrentDistanceToEndMeters();
  state.m_timeToEndSeconds = m_route->GetCurrentTimeToEndSec();
  state.m_finished = state.m_onRoute && state.m_distanceToEndMeters < kFinishMeters;
  double const total = m_route->GetTotalDistanceMeters();
  state.m_completion = total > 0 ? std::clamp(1 - state.m_distanceToEndMeters / total, 0.0, 1.0) : 0;

  std::vector<routing::turns::TurnItemDist> turns;
  m_route->GetNextTurns(turns);
  ASSERT(!turns.empty(), ());
  TurnItem const & turn = turns.front().m_turnItem;
  state.m_distanceToTurnMeters = turns.front().m_distMeters;
  state.m_turn = turn.m_turn;
  state.m_pedestrianTurn = turn.m_pedestrianTurn;
  state.m_exitNum = turn.m_exitNum;
  if (turns.size() > 1 && turns[1].m_distMeters - state.m_distanceToTurnMeters < kThenTurnMeters)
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
    state.m_notice = GetNotice(turn, state.m_distanceToTurnMeters, std::max(info.m_speed, 0.0));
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
