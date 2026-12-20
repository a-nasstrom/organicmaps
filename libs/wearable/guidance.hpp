#pragma once

#include "wearable/personal_pace.hpp"
#include "wearable/route_follower.hpp"

#include "routing/routing_callbacks.hpp"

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
  // The result of RouteBuilder::BuildApproach from where the user is: a failed build keeps the last approach,
  // still the way to the start, rather than taking the user straight to the finish.
  void OnApproachBuilt(routing::RouterResultCode code, std::shared_ptr<routing::Route> approach);
  bool IsOnApproach() const { return m_approach.has_value(); }
  routing::Route const * GetApproach() const { return m_approach ? &m_approach->GetRoute() : nullptr; }
  routing::Route const & GetRoute() const { return m_route.GetRoute(); }
  // Of the route, or of the approach while on it.
  uint32_t GetOffRouteCount() const;

  // The user's pace on the route's grades: the route's time to its end is the user's, learned on the way.
  void SetPace(PersonalPace && pace) { m_pace = std::move(pace); }
  PersonalPace const * GetPace() const { return m_pace ? &*m_pace : nullptr; }
  // The user's seconds between two distances along the route; the router's without a pace.
  double GetSeconds(double fromMeters, double toMeters) const;

private:
  routing::VehicleType m_type;
  RouteFollower m_route;
  std::optional<RouteFollower> m_approach;
  std::optional<PersonalPace> m_pace;

  // Learns the pace from a position on the route and tells the time to its end at it.
  void ApplyPace(location::GpsInfo const & info, RouteFollower::State & state);
};
}  // namespace wearable
