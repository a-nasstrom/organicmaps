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
// Notice::RouteStart; a user who reaches the start another way ends it as well, and so does one who joins the
// route anywhere along it (two positions in a row within its matching corridor, going along it): the route then
// goes on from there (C0-1).
//
// What is left (State::m_leftMeters, m_leftSeconds), shown with the arrival, counts the way the user has to go:
// off the route (or the approach) for sure, the way back to the point to rejoin it in a straight line, at the
// user's pace on flat ground, plus the rest from that point, until a route rebuilt from where the user is
// replaces it. Before that is sure, a position or two of drift, the user may still be on it: the route's own.
class Guidance
{
public:
  Guidance(std::shared_ptr<routing::Route> route, routing::VehicleType type,
           std::shared_ptr<routing::Route> approach = nullptr);

  // In the first kQuietSeconds of a guidance, a route just built or rebuilt, only one turn notice is given: the way
  // back to a route often turns several times within a few meters, which made a burst of prompts after a reroute
  // (wearos-2 N3: four in 6 s). The next turn's notices come as usual after it.
  static double constexpr kQuietSeconds = 10;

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
  // On the approach, the last position within the route's corridor and how far along the route it was.
  struct JoinCandidate
  {
    m2::PointD m_position;
    double m_alongMeters = 0;
  };
  std::optional<JoinCandidate> m_joinCandidate;

  // Whether this position, with the last one, joins the route itself while on the approach.
  bool JoinsRoute(location::GpsInfo const & info, m2::PointD const & position);
  std::optional<PersonalPace> m_pace;

  std::optional<double> m_firstTime;
  bool m_quietNoticeGiven = false;

  RouteFollower::State Follow(location::GpsInfo const & info);
  // Learns the pace from a position on the route and tells the time to its end at it.
  void ApplyPace(location::GpsInfo const & info, RouteFollower::State & state);
  // What is left of the followed route (the approach or the route), with the way back when off it; the seconds
  // from a distance along it to its end.
  template <typename SecondsFrom>
  void SetLeft(routing::Route const & followed, SecondsFrom && secondsFrom, RouteFollower::State & state) const;
};
}  // namespace wearable
