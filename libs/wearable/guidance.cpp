#include "wearable/guidance.hpp"

#include "geometry/mercator.hpp"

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
      state.m_onApproach = true;
      state.m_toStartMeters = state.m_distanceToEndMeters;
      state.m_toStartSeconds = state.m_timeToEndSeconds;
      // The route's progress has not begun.
      state.m_completion = 0;
      return state;
    }
    m_approach.reset();
    auto routeState = m_route.Update(info);
    // The start told, unless a turn is due right there.
    if (routeState.m_notice != RouteFollower::Notice::Turn)
      routeState.m_notice = RouteFollower::Notice::RouteStart;
    return routeState;
  }
  return m_route.Update(info);
}
}  // namespace wearable
