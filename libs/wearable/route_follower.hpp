#pragma once

#include "routing/route.hpp"
#include "routing/turns.hpp"

#include "platform/location.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wearable
{
// A route along a track, for following it: no turns but the finish, times from a constant speed.
std::shared_ptr<routing::Route> MakeTrackRoute(std::vector<m2::PointD> const & points, double speedMetersPerSecond);

// Guidance along a route built on the watch: the next turn and what is left, from GPS positions.
class RouteFollower
{
public:
  struct State
  {
    // The position matches the route; when it does not for a while, the route should be rebuilt.
    bool m_onRoute = false;
    bool m_finished = false;
    routing::turns::CarDirection m_turn = routing::turns::CarDirection::None;
    routing::turns::PedestrianDirection m_pedestrianTurn = routing::turns::PedestrianDirection::None;
    uint32_t m_exitNum = 0;
    double m_distanceToTurnMeters = 0;
    std::string m_nextStreet;
    double m_distanceToEndMeters = 0;
    double m_timeToEndSeconds = 0;
  };

  explicit RouteFollower(std::shared_ptr<routing::Route> route);

  State Update(location::GpsInfo const & info);
  routing::Route const & GetRoute() const { return *m_route; }
  // Consecutive positions that did not match the route.
  uint32_t GetOffRouteCount() const { return m_offRouteCount; }

private:
  std::shared_ptr<routing::Route> m_route;
  uint32_t m_offRouteCount = 0;
};
}  // namespace wearable
