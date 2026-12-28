#include "wearable/missed_stop.hpp"

#include "geometry/distance_on_sphere.hpp"

#include <algorithm>
#include <utility>

namespace wearable
{
namespace
{
// A position less certain than this tells nothing, as about being off the route.
double constexpr kMaxStopAccuracyMeters = 50;
}  // namespace

bool MissedStop::OnPosition(Position const & position)
{
  if (!position.m_stop)
  {
    Reset();
    return false;
  }
  if (!position.m_metersToStop || position.m_accuracyMeters < 0 || position.m_accuracyMeters > kMaxStopAccuracyMeters)
    return false;
  double const meters = ms::DistanceOnEarth(position.m_latLon, *position.m_stop);
  double const along = *position.m_metersToStop;
  if (m_stop != position.m_stop)
  {
    Reset();
    m_stop = position.m_stop;
    m_nearestMeters = meters;
    m_leastAlongMeters = along;
  }

  bool const isNearer = meters < m_farthestMeters - std::max(kReturnedMeters, kReturnedShare * m_farthestMeters);
  bool const isOnWayAgain = along < m_mostAlongMeters - kReturnedMeters && (!m_isAsked || isNearer);
  bool const isProgress = !position.m_offRoute && (along <= m_leastAlongMeters || isOnWayAgain);
  if (isProgress)
    m_leastAlongMeters = along;
  m_nearestMeters = isProgress ? meters : std::min(m_nearestMeters, meters);
  if (!position.m_offRoute && along <= m_leastAlongMeters + kLongerMeters)
  {
    m_mostAlongMeters = along;
    m_farthestMeters = meters;
    m_awayPositions = 0;
    m_isAsked = false;
    return false;
  }

  if (along > m_mostAlongMeters)
  {
    m_mostAlongMeters = along;
    m_farthestMeters = meters;
  }
  m_farthestMeters = std::max(m_farthestMeters, meters);
  double const away = std::max({kAwayMeters, kAwayShare * m_nearestMeters, 2 * position.m_accuracyMeters});
  m_awayPositions = meters - m_nearestMeters > away ? m_awayPositions + 1 : 0;
  if (m_isAsked || m_isClosed || m_awayPositions < kPositions)
    return false;
  m_isAsked = true;
  return true;
}

void MissedStop::Close()
{
  m_isAsked = false;
  m_isClosed = true;
}

bool MissedStop::Mutes(RouteFollower::Notice notice)
{
  using enum RouteFollower::Notice;
  if (notice == OffRoute)
    m_isOffRouteMuted = m_isAsked;
  bool const isUntold = notice == BackOnRoute && std::exchange(m_isOffRouteMuted, false);
  return isUntold || (m_isAsked && (notice == TurnAround || notice == OffRoute || notice == BackOnRoute));
}
}  // namespace wearable
