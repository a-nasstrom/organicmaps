#pragma once

#include "geometry/latlon.hpp"

#include <cstddef>
#include <optional>
#include <string>

namespace wearable
{
// When a route followed by roads (or the approach to a route's start) is built anew from where the user is, as the
// phone rebuilds it: off it for sure (RouteFollower's rule), one build at a time, and after a build that found no
// route only after a pause that grows with the failures in a row (10, 30, 60, 120 s, as Ferrostar backs off: where
// there is no road, the battery is not spent on tries of up to 30 s each) and some way moved on (50 m). After
// kMaxFailures failures in a row it gives up until the user is back on the route or a new route is followed. Fed
// with the monotonic time in seconds and the positions; both watches act only on its answers.
class RouteRebuild
{
public:
  static double constexpr kPausesSeconds[] = {10, 30, 60, 120};
  static double constexpr kRetryMeters = 50;
  static size_t constexpr kMaxFailures = 6;

  enum class Action
  {
    None,
    // Build from this position now; OnBuilt tells how it ended.
    Build,
    // No more tries: told once.
    GiveUp,
  };

  // A position while guided; `offRoute`: off the followed route (or the approach) for sure.
  Action OnPosition(double monoNow, ms::LatLon const & position, bool offRoute);
  void OnBuilt(double monoNow, bool success);
  // A new route followed: as before any build.
  void Reset();

  bool IsBuilding() const { return m_isBuilding; }
  bool HasGivenUp() const { return m_hasGivenUp; }

private:
  bool m_isBuilding = false;
  bool m_hasGivenUp = false;
  size_t m_failures = 0;
  std::optional<double> m_lastEnd;
  std::optional<ms::LatLon> m_lastPosition;
  ms::LatLon m_buildPosition;
};

std::string DebugPrint(RouteRebuild::Action action);
}  // namespace wearable
