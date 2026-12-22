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
// kMaxFailures failures in a row it tells once that it could not rebuild, for the watch to show it and offer to try
// again, and goes on trying at the longest pause after some way moved, as the phone never stops. Where the watch has
// no map there is nothing to build from (the router finds no start there): no try, and it is told at once and once
// (Reason::NoMap); on a map again a try starts at once (run G1). Back on the route, a new route followed or a retry
// asked by the user start anew. Fed with the monotonic time in seconds and the
// positions; both watches act only on its answers.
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
    // kMaxFailures failures in a row, or no map here: told once (GetReason); the tries go on.
    CouldNotRebuild,
  };

  enum class Reason
  {
    // No way found from here, kMaxFailures times.
    NoRoute,
    // No map at the position: "No map here: the route cannot be rebuilt".
    NoMap,
  };

  // A position while guided; `offRoute`: off the followed route (or the approach) for sure.
  // `hasMap`: the watch has the map at the position. Without it no try is started (nothing to build from, and no
  // "Recalculating" said); it is told at once and once (watchos F14, run G1).
  Action OnPosition(double monoNow, ms::LatLon const & position, bool offRoute, bool hasMap = true);
  void OnBuilt(double monoNow, bool success);
  // A new route followed: as before any build.
  void Reset();
  // The user asks to try again: a build at the next position off the route, also without a map, the failures counted
  // anew.
  void Retry();

  bool IsBuilding() const { return m_isBuilding; }
  // Since it was told, until a route is found, the user is back on the route or retries.
  bool CouldNotRebuild() const { return m_isTold; }
  // Why it was told.
  Reason GetReason() const { return m_reason; }

private:
  bool m_isBuilding = false;
  bool m_isTold = false;
  Reason m_reason = Reason::NoRoute;
  // "No map" was told since the user left the route.
  bool m_isNoMapTold = false;
  // Off the route outside the maps: on a map again a try starts at once.
  bool m_waitsForMap = false;
  // Asked by the user: the next try is started without a map too.
  bool m_isRetryAsked = false;
  size_t m_failures = 0;
  std::optional<double> m_lastEnd;
  std::optional<ms::LatLon> m_lastPosition;
  ms::LatLon m_buildPosition;
};

std::string DebugPrint(RouteRebuild::Action action);
std::string DebugPrint(RouteRebuild::Reason reason);
}  // namespace wearable
