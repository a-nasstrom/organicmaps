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
    return Action::None;
  }
  if (m_isBuilding)
    return Action::None;
  if (m_failures >= kMaxFailures && !m_isTold)
  {
    m_isTold = true;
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
  if (!hasMap && m_failures > 0)
  {
    // It could not find a way here: not started, not said; a failure for the pauses.
    m_lastEnd = monoNow;
    m_lastPosition = position;
    ++m_failures;
    return Action::None;
  }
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
    m_isTold = false;
}

void RouteRebuild::Reset()
{
  *this = RouteRebuild();
}

void RouteRebuild::Retry()
{
  m_failures = 0;
  m_isTold = false;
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
}  // namespace wearable
