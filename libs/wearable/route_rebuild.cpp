#include "wearable/route_rebuild.hpp"

#include "geometry/distance_on_sphere.hpp"

#include <algorithm>
#include <iterator>

namespace wearable
{
RouteRebuild::Action RouteRebuild::OnPosition(double monoNow, ms::LatLon const & position, bool offRoute)
{
  if (!offRoute)
  {
    // Back on the route: the next time off it starts with the short pause again.
    m_failures = 0;
    m_hasGivenUp = false;
    return Action::None;
  }
  if (m_isBuilding || m_hasGivenUp)
    return Action::None;
  if (m_failures >= kMaxFailures)
  {
    m_hasGivenUp = true;
    return Action::GiveUp;
  }
  if (m_lastEnd)
  {
    double const pause = kPausesSeconds[std::min(m_failures, std::size(kPausesSeconds) - 1)];
    if (monoNow - *m_lastEnd <= pause)
      return Action::None;
    if (m_failures > 0 && m_lastPosition && ms::DistanceOnEarth(*m_lastPosition, position) < kRetryMeters)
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
}

void RouteRebuild::Reset()
{
  *this = RouteRebuild();
}

std::string DebugPrint(RouteRebuild::Action action)
{
  switch (action)
  {
  case RouteRebuild::Action::None: return "None";
  case RouteRebuild::Action::Build: return "Build";
  case RouteRebuild::Action::GiveUp: return "GiveUp";
  }
  return {};
}
}  // namespace wearable
