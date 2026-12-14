#include "wearable/workout_route.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>

namespace wearable
{
namespace
{
// Less accurate positions add their jitter to the distance and zigzags to the way (our choice; Apple's
// sample of a workout route keeps up to 50 m).
double constexpr kMaxAccuracyMeters = 30;
// Faster than these is a position fixed anew, not a way done (our choice: above a sprinter's 12 m/s on
// foot, a descent's 30 m/s by bike, a highway's 70 m/s by car).
double constexpr kMaxSpeedOnFootMps = 12;
double constexpr kMaxSpeedCyclingMps = 30;
double constexpr kMaxSpeedDrivingMps = 70;
// Positions in a row after a jump that agree with each other: the user is there, the earlier ones were off.
uint32_t constexpr kJumpConfirmations = 3;
// Positions closer in time count as a second apart, as fixes come once a second at most.
double constexpr kMinIntervalSeconds = 1;

double GetMaxSpeed(routing::VehicleType type)
{
  switch (type)
  {
  case routing::VehicleType::Bicycle: return kMaxSpeedCyclingMps;
  case routing::VehicleType::Car: return kMaxSpeedDrivingMps;
  case routing::VehicleType::Pedestrian:
  case routing::VehicleType::Transit:
  case routing::VehicleType::Count: return kMaxSpeedOnFootMps;
  }
  return kMaxSpeedOnFootMps;
}
}  // namespace

WorkoutRouteFilter::WorkoutRouteFilter(routing::VehicleType type) : m_maxSpeedMps(GetMaxSpeed(type)) {}

bool WorkoutRouteFilter::IsReachable(Fix const & from, Fix const & to) const
{
  double const seconds = std::max(to.m_time - from.m_time, kMinIntervalSeconds);
  return mercator::DistanceOnEarth(from.m_point, to.m_point) <= m_maxSpeedMps * seconds;
}

bool WorkoutRouteFilter::Add(location::GpsInfo const & info)
{
  m_lastAddedMeters = 0;
  if (info.m_horizontalAccuracy < 0 || info.m_horizontalAccuracy > kMaxAccuracyMeters)
    return false;
  Fix const fix{mercator::FromLatLon(info.m_latitude, info.m_longitude), info.m_timestamp};
  if (!m_last)
  {
    m_last = fix;
    return true;
  }
  // A repeated or late position.
  if (fix.m_time <= m_last->m_time)
    return false;
  if (IsReachable(*m_last, fix))
  {
    m_lastAddedMeters = mercator::DistanceOnEarth(m_last->m_point, fix.m_point);
    m_distanceMeters += m_lastAddedMeters;
    m_last = fix;
    m_jump.reset();
    m_jumpCount = 0;
    return true;
  }
  // A jump: kept only once the next positions agree with it.
  m_jumpCount = m_jump && IsReachable(*m_jump, fix) ? m_jumpCount + 1 : 1;
  m_jump = fix;
  if (m_jumpCount < kJumpConfirmations)
    return false;
  m_last = fix;
  m_jump.reset();
  m_jumpCount = 0;
  return true;
}
}  // namespace wearable
