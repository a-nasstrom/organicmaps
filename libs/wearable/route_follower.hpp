#pragma once

#include "routing/route.hpp"
#include "routing/turns.hpp"
#include "routing/vehicle_mask.hpp"

#include "platform/location.hpp"

#include <cstdint>
#include <limits>
#include <memory>
#include <string>

namespace wearable
{
// Guidance along a route built on the watch: the next turn and what is left, from GPS positions.
class RouteFollower
{
public:
  // When to tell about the next turn (by a tap on the wrist), at the distances of the phone's voice.
  enum class Notice
  {
    None,
    // Some hundreds of meters before the turn ("In 300 meters turn right").
    Approaching,
    // At the turn ("Turn right").
    Turn,
  };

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
    // The turn after the next one when it follows soon, as the phone's "Then…".
    routing::turns::CarDirection m_thenTurn = routing::turns::CarDirection::None;
    routing::turns::PedestrianDirection m_thenPedestrianTurn = routing::turns::PedestrianDirection::None;
    double m_distanceToEndMeters = 0;
    double m_timeToEndSeconds = 0;
    // Of the route passed, from 0 to 1.
    double m_completion = 0;
    // Off the route: how far it is, to get back to it.
    double m_distanceToRouteMeters = 0;
    Notice m_notice = Notice::None;
    // A stop of the route was just passed: the guidance goes on to the next one.
    bool m_stopReached = false;
  };

  RouteFollower(std::shared_ptr<routing::Route> route, routing::VehicleType type);

  State Update(location::GpsInfo const & info);
  routing::Route const & GetRoute() const { return *m_route; }
  // Consecutive positions that did not match the route.
  uint32_t GetOffRouteCount() const { return m_offRouteCount; }

private:
  Notice GetNotice(routing::turns::TurnItem const & turn, double distanceMeters, double speedMps);
  // Before the turn where its notice is given, for the speed.
  double GetLeadMeters(double speedMps) const;
  double GetDistanceToRoute(m2::PointD const & point) const;

  std::shared_ptr<routing::Route> m_route;
  routing::VehicleType m_type;
  double m_matchingThresholdMeters;
  uint32_t m_offRouteCount = 0;
  State m_last;

  // The turn notices were given for.
  uint32_t m_noticeTurn = std::numeric_limits<uint32_t>::max();
  bool m_approachingGiven = false;
  bool m_turnGiven = false;
};

std::string DebugPrint(RouteFollower::Notice notice);
}  // namespace wearable
