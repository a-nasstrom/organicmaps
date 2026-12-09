#pragma once

#include "routing/route.hpp"
#include "routing/turns.hpp"
#include "routing/vehicle_mask.hpp"

#include "platform/location.hpp"

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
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
    // Going along the route the wrong way ("Make a U-turn"), once each time.
    TurnAround,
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
    // On the route but going against it.
    bool m_wrongWay = false;
    // Where to show the user (mercator): on the route's line when the position is near enough that the GPS's
    // error explains the difference, the position itself otherwise.
    m2::PointD m_shownPoint;
    bool m_snapped = false;
    // The route's direction there, degrees clockwise from the north, when snapped; negative otherwise.
    double m_routeBearing = -1;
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
  // The direction the user goes, degrees clockwise from the north: the GPS's course when moving, else from
  // the last positions; negative when not known.
  double GetCourse(location::GpsInfo const & info, m2::PointD const & position);
  // To the nearest segment of the route, which `segment` gets when given.
  double GetDistanceToRoute(m2::PointD const & point, size_t * segment = nullptr) const;

  std::shared_ptr<routing::Route> m_route;
  routing::VehicleType m_type;
  double m_matchingThresholdMeters;
  uint32_t m_offRouteCount = 0;
  State m_last;

  // Positions in a row going against the route, and the last one a course was taken from.
  uint32_t m_wrongWayCount = 0;
  bool m_turnAroundGiven = false;
  std::optional<m2::PointD> m_courseAnchor;

  // The turn notices were given for.
  uint32_t m_noticeTurn = std::numeric_limits<uint32_t>::max();
  bool m_approachingGiven = false;
  bool m_turnGiven = false;
};

std::string DebugPrint(RouteFollower::Notice notice);
}  // namespace wearable
