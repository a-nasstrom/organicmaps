#include "wearable/guidance.hpp"

#include "wearable/route_ahead.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>

namespace wearable
{
namespace
{
// The approach ends this close to the route's start in a straight line, as a stop is reached
// (route_follower's arrival by distance).
double constexpr kStartReachedMeters = 25;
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
  if (m_approach)
  {
    auto state = m_approach->Update(info);
    m2::PointD const position = mercator::FromLatLon(info.m_latitude, info.m_longitude);
    auto const & start = GetRoute().GetPoly().GetPoints().front();
    if (!state.m_finished && mercator::DistanceOnEarth(position, start) > kStartReachedMeters)
    {
      // The approach is not the route's way: not learned from.
      if (m_pace)
        m_pace->Interrupt();
      state.m_onApproach = true;
      state.m_toStartMeters = state.m_distanceToEndMeters;
      state.m_toStartSeconds = state.m_timeToEndSeconds;
      // The route's progress has not begun.
      state.m_completion = 0;
      return state;
    }
    m_approach.reset();
    auto routeState = m_route.Update(info);
    ApplyPace(info, routeState);
    // The start told, unless a turn is due right there.
    if (routeState.m_notice != RouteFollower::Notice::Turn)
      routeState.m_notice = RouteFollower::Notice::RouteStart;
    return routeState;
  }
  auto state = m_route.Update(info);
  ApplyPace(info, state);
  return state;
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
