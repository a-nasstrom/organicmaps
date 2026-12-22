#include "wearable/route_rebuild.hpp"

#include "geometry/distance_on_sphere.hpp"

#include <algorithm>
#include <iterator>

namespace wearable
{
RouteRebuild::Action RouteRebuild::OnPosition(double monoNow, ms::LatLon const & position, bool offRoute, bool hasMap)
{
  if (!offRoute)
  {
    // Back on the route: the next time off it starts with the short pause again.
    m_failures = 0;
    m_isTold = false;
    m_isNoMapTold = false;
    m_waitsForMap = false;
    m_isRetryAsked = false;
    return Action::None;
  }
  if (m_isBuilding)
    return Action::None;
  if (!hasMap && !m_isRetryAsked)
  {
    // Nothing to build from here: told at once, once, not at each crossing of the maps' border; tried again on a map.
    m_waitsForMap = true;
    m_reason = Reason::NoMap;
    if (m_isTold || m_isNoMapTold)
      return Action::None;
    m_isTold = true;
    m_isNoMapTold = true;
    return Action::CouldNotRebuild;
  }
  if (m_waitsForMap && hasMap)
  {
    // On a map again: a try at once, as a new run.
    m_waitsForMap = false;
    m_isTold = false;
    m_failures = 0;
    m_lastEnd.reset();
    m_lastPosition.reset();
  }
  if (m_failures >= kMaxFailures && !m_isTold)
  {
    m_isTold = true;
    m_reason = Reason::NoRoute;
    return Action::CouldNotRebuild;
  }
  if (m_lastEnd)
  {
    double const pause = kPausesSeconds[std::min(m_failures, std::size(kPausesSeconds) - 1)];
    if (monoNow - *m_lastEnd <= pause)
      return Action::None;
    if (m_failures > 0 && m_lastPosition && ms::DistanceOnEarth(*m_lastPosition, position) < kRetryMeters)
      return Action::None;
  }
  m_isRetryAsked = false;
  m_isBuilding = true;
  m_buildPosition = position;
  return Action::Build;
}

void RouteRebuild::OnBuilt(double monoNow, bool success)
{
  if (!m_isBuilding)
    return;
  m_isBuilding = false;
  m_lastEnd = monoNow;
  m_lastPosition = m_buildPosition;
  m_failures = success ? 0 : m_failures + 1;
  if (success)
  {
    m_isTold = false;
    m_isNoMapTold = false;
  }
}

void RouteRebuild::Reset()
{
  *this = RouteRebuild();
}

void RouteRebuild::Retry()
{
  m_failures = 0;
  m_isTold = false;
  m_isNoMapTold = false;
  m_waitsForMap = false;
  m_isRetryAsked = true;
  m_lastEnd.reset();
  m_lastPosition.reset();
}

std::string DebugPrint(RouteRebuild::Action action)
{
  switch (action)
  {
  case RouteRebuild::Action::None: return "None";
  case RouteRebuild::Action::Build: return "Build";
  case RouteRebuild::Action::CouldNotRebuild: return "CouldNotRebuild";
  }
  return {};
}

std::string DebugPrint(RouteRebuild::Reason reason)
{
  switch (reason)
  {
  case RouteRebuild::Reason::NoRoute: return "NoRoute";
  case RouteRebuild::Reason::NoMap: return "NoMap";
  }
  return {};
}
}  // namespace wearable
