#pragma once

#include "wearable/route_follower.hpp"

#include <memory>
#include <optional>

namespace wearable
{
// Guidance along a route with the approach to its start (RouteBuilder::BuildApproach): the approach first,
// as a route of its own, then the route from its start. The approach is not part of the route: the route's
// length, time, heights and progress are its own. It ends at the route's start (within 25 m of it), with
// Notice::RouteStart; a user who reaches the start another way ends it as well.
class Guidance
{
public:
  Guidance(std::shared_ptr<routing::Route> route, routing::VehicleType type,
           std::shared_ptr<routing::Route> approach = nullptr);

  RouteFollower::State Update(location::GpsInfo const & info);

  // A new approach from where the user is, after leaving the last one; null: the route starts here.
  void SetApproach(std::shared_ptr<routing::Route> approach);
  bool IsOnApproach() const { return m_approach.has_value(); }
  routing::Route const * GetApproach() const { return m_approach ? &m_approach->GetRoute() : nullptr; }
  routing::Route const & GetRoute() const { return m_route.GetRoute(); }
  // Of the route, or of the approach while on it.
  uint32_t GetOffRouteCount() const;

private:
  routing::VehicleType m_type;
  RouteFollower m_route;
  std::optional<RouteFollower> m_approach;
};
}  // namespace wearable
