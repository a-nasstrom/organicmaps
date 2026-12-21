#include "wearable/guidance.hpp"

#include "wearable/route_ahead.hpp"

#include "routing/routing_settings.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include <algorithm>
#include <limits>

namespace wearable
{
namespace
{
// The approach ends this close to the route's start in a straight line, as a stop is reached
// (route_follower's arrival by distance).
double constexpr kStartReachedMeters = 25;
// The approach also ends on the route itself: positions staying within its matching corridor (the router's
// threshold for the way of travel, wider by a worse fix, as the route's own matching), the last at least this far
// along the route from the first of them (and farther than the fix's error) and going along it for most of the way
// between them. One position near the route does not do (crossing it on the way to the start, a GPS jump), nor
// standing beside it, nor going against it.
double constexpr kJoinAlongMeters = 10;
double constexpr kJoinAlongShare = 0.7;

struct Projection
{
  double m_distanceMeters = 0;
  double m_alongMeters = 0;
};

// The nearest point of the route's line and how far along it that is.
Projection Project(routing::Route const & route, m2::PointD const & point)
{
  auto const & points = route.GetPoly().GetPoints();
  Projection best{std::numeric_limits<double>::max(), 0};
  double along = 0;
  for (size_t i = 1; i < points.size(); ++i)
  {
    m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(points[i - 1], points[i]).ClosestPointTo(point);
    double const distance = mercator::DistanceOnEarth(point, closest);
    if (distance < best.m_distanceMeters)
      best = {distance, along + mercator::DistanceOnEarth(points[i - 1], closest)};
    along += mercator::DistanceOnEarth(points[i - 1], points[i]);
  }
  return best;
}
}  // namespace

Guidance::Guidance(std::shared_ptr<routing::Route> route, routing::VehicleType type,
                   std::shared_ptr<routing::Route> approach)
  : m_type(type)
  , m_route(std::move(route), type)
{
  SetApproach(std::move(approach));
}

void Guidance::SetApproach(std::shared_ptr<routing::Route> approach)
{
  m_joinCandidate.reset();
  if (approach && approach->IsValid())
    m_approach.emplace(std::move(approach), m_type);
  else
    m_approach.reset();
}

void Guidance::OnApproachBuilt(routing::RouterResultCode code, std::shared_ptr<routing::Route> approach)
{
  if (code == routing::RouterResultCode::NoError)
    SetApproach(std::move(approach));
}

uint32_t Guidance::GetOffRouteCount() const
{
  return m_approach ? m_approach->GetOffRouteCount() : m_route.GetOffRouteCount();
}

RouteFollower::State Guidance::Update(location::GpsInfo const & info)
{
  auto state = Follow(info);
  if (!m_firstTime)
    m_firstTime = info.m_timestamp;
  bool const isTurnNotice =
      state.m_notice == RouteFollower::Notice::Approaching || state.m_notice == RouteFollower::Notice::Turn;
  if (isTurnNotice && info.m_timestamp - *m_firstTime < kQuietSeconds)
  {
    if (m_quietNoticeGiven)
      state.m_notice = RouteFollower::Notice::None;
    m_quietNoticeGiven = true;
  }
  return state;
}

RouteFollower::State Guidance::Follow(location::GpsInfo const & info)
{
  if (m_approach)
  {
    auto state = m_approach->Update(info);
    m2::PointD const position = mercator::FromLatLon(info.m_latitude, info.m_longitude);
    auto const & start = GetRoute().GetPoly().GetPoints().front();
    bool const joins = JoinsRoute(info, position);
    if (!state.m_finished && !joins && mercator::DistanceOnEarth(position, start) > kStartReachedMeters)
    {
      // The approach is not the route's way: not learned from.
      if (m_pace)
        m_pace->Interrupt();
      state.m_onApproach = true;
      auto const & approach = m_approach->GetRoute();
      SetLeft(approach, [&approach](double meters)
      {
        return std::max(route_ahead::GetTimeAt(approach, approach.GetTotalDistanceMeters()) -
                            route_ahead::GetTimeAt(approach, meters),
                        0.0);
      }, state);
      // The route's progress has not begun.
      state.m_completion = 0;
      return state;
    }
    m_approach.reset();
    m_joinCandidate.reset();
    auto routeState = m_route.Update(info);
    ApplyPace(info, routeState);
    // The start told, unless a turn is due right there.
    if (routeState.m_notice != RouteFollower::Notice::Turn)
      routeState.m_notice = RouteFollower::Notice::RouteStart;
    SetLeft(GetRoute(), [this](double meters) { return GetSeconds(meters, GetRoute().GetTotalDistanceMeters()); },
            routeState);
    return routeState;
  }
  auto state = m_route.Update(info);
  ApplyPace(info, state);
  SetLeft(GetRoute(), [this](double meters) { return GetSeconds(meters, GetRoute().GetTotalDistanceMeters()); }, state);
  return state;
}

bool Guidance::JoinsRoute(location::GpsInfo const & info, m2::PointD const & position)
{
  double const threshold = routing::GetRoutingSettings(m_type).m_matchingThresholdM;
  // A fix too uncertain to tell the route from the way beside it says nothing, and keeps the last.
  if (info.m_horizontalAccuracy < 0 || info.m_horizontalAccuracy > threshold)
    return false;
  auto const projection = Project(GetRoute(), position);
  if (projection.m_distanceMeters > std::max(threshold, info.m_horizontalAccuracy))
  {
    m_joinCandidate.reset();
    return false;
  }
  if (m_joinCandidate)
  {
    double const along = projection.m_alongMeters - m_joinCandidate->m_alongMeters;
    double const moved = mercator::DistanceOnEarth(m_joinCandidate->m_position, position);
    if (along >= std::max(kJoinAlongMeters, info.m_horizontalAccuracy) && along >= kJoinAlongShare * moved)
      return true;
    // Going against the route: counted again from here.
    if (along > -kJoinAlongMeters)
      return false;
  }
  m_joinCandidate = JoinCandidate{position, projection.m_alongMeters};
  return false;
}

template <typename SecondsFrom>
void Guidance::SetLeft(routing::Route const & followed, SecondsFrom && secondsFrom, RouteFollower::State & state) const
{
  state.m_leftMeters = state.m_distanceToEndMeters;
  state.m_leftSeconds = state.m_timeToEndSeconds;
  if (!state.m_offRoute || state.m_finished)
    return;
  double const total = followed.GetTotalDistanceMeters();
  double const rejoinAt = std::clamp(state.m_rejoinRouteMeters, 0.0, total);
  // On flat ground at the user's pace; without a pace learned on the route, at the followed route's average.
  double secondsPerMeter = m_pace ? m_pace->GetFlatSecondsPerMeter() : 0;
  if (secondsPerMeter <= 0 && total > 0)
    secondsPerMeter = followed.GetTotalTimeSec() / total;
  state.m_leftMeters = state.m_rejoinDistanceMeters + (total - rejoinAt);
  state.m_leftSeconds = state.m_rejoinDistanceMeters * secondsPerMeter + secondsFrom(rejoinAt);
}

void Guidance::ApplyPace(location::GpsInfo const & info, RouteFollower::State & state)
{
  if (!m_pace || state.m_finished)
    return;
  double const total = GetRoute().GetTotalDistanceMeters();
  double const passed = std::clamp(total - state.m_distanceToEndMeters, 0.0, total);
  // Only the way along the route, moving, teaches the pace; standing, a detour, a wrong way do not.
  if (state.m_onRoute && !state.m_offRoute && !state.m_wrongWay)
  {
    bool const moving = !info.HasSpeed() || info.m_speed >= PersonalPace::kMovingSpeed;
    m_pace->Update(passed, info.m_timestamp, moving);
  }
  else
  {
    m_pace->Interrupt();
  }
  state.m_timeToEndSeconds = m_pace->GetSeconds(passed, total);
}

double Guidance::GetSeconds(double fromMeters, double toMeters) const
{
  if (m_pace)
    return m_pace->GetSeconds(fromMeters, toMeters);
  auto const & route = GetRoute();
  return std::max(route_ahead::GetTimeAt(route, toMeters) - route_ahead::GetTimeAt(route, fromMeters), 0.0);
}
}  // namespace wearable
