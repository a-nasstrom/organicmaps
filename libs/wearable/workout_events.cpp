#include "wearable/workout_events.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

#include <algorithm>

namespace wearable
{
namespace workout_events
{
AutoPause::AutoPause(bool bicycle)
  : m_stopSpeed(bicycle ? 1.5 : 0.5)
  , m_stopSeconds(bicycle ? 4 : 8)
  , m_silentSeconds(bicycle ? 10 : 15)
{}

AutoPause::Event AutoPause::Tick(double nowSeconds)
{
  if (m_paused || !m_lastPoint || !m_lastTime || nowSeconds - *m_lastTime < m_silentSeconds)
    return Event::None;
  m_paused = true;
  m_anchor = *m_lastPoint;
  m_fastInARow = 0;
  m_slowSince.reset();
  return Event::Paused;
}

AutoPause::Event AutoPause::Update(m2::PointD const & point, double timestampSeconds, double speedMps,
                                   double accuracyMeters)
{
  // Without the GPS's speed, the way since the last position.
  double speed = speedMps;
  if (speed < 0 && m_lastPoint && m_lastTime && timestampSeconds > *m_lastTime)
    speed = mercator::DistanceOnEarth(*m_lastPoint, point) / (timestampSeconds - *m_lastTime);
  m_lastPoint = point;
  m_lastTime = timestampSeconds;
  if (speed < 0)
    return Event::None;

  if (!m_paused)
  {
    if (speed >= m_stopSpeed)
    {
      m_slowSince.reset();
      return Event::None;
    }
    if (!m_slowSince)
      m_slowSince = timestampSeconds;
    if (timestampSeconds - *m_slowSince < m_stopSeconds)
      return Event::None;
    m_paused = true;
    m_anchor = point;
    m_fastInARow = 0;
    m_slowSince.reset();
    return Event::Paused;
  }

  m_fastInARow = speed >= 2 * m_stopSpeed ? m_fastInARow + 1 : 0;
  double const away = mercator::DistanceOnEarth(m_anchor, point);
  if (m_fastInARow < 2 && away < std::clamp(1.5 * accuracyMeters, 15.0, 50.0))
    return Event::None;
  m_paused = false;
  m_fastInARow = 0;
  return Event::Resumed;
}

std::string DebugPrint(AutoPause::Event event)
{
  switch (event)
  {
  case AutoPause::Event::None: return "None";
  case AutoPause::Event::Paused: return "Paused";
  case AutoPause::Event::Resumed: return "Resumed";
  }
  UNREACHABLE();
}

Lap Laps::Close(double meters, double seconds)
{
  Lap const lap{++m_count, meters - m_startMeters, seconds - m_startSeconds};
  m_startMeters = meters;
  m_startSeconds = seconds;
  return lap;
}

std::optional<Lap> Laps::Update(double meters, double seconds)
{
  if (meters - m_startMeters < m_unitMeters)
    return {};
  // At the unit, the time of the part beyond it left to the next lap by the pace of this one.
  double const share = m_unitMeters / (meters - m_startMeters);
  double const lapSeconds = (seconds - m_startSeconds) * share;
  return Close(m_startMeters + m_unitMeters, m_startSeconds + lapSeconds);
}

Lap Laps::Mark(double meters, double seconds)
{
  return Close(meters, seconds);
}

bool BackAtStart::Update(m2::PointD const & point, double seconds)
{
  double const distance = mercator::DistanceOnEarth(m_start, point);
  if (distance >= kAwayMeters)
  {
    m_away = true;
    return false;
  }
  if (!m_away || seconds < kMinSeconds || distance > kNearMeters)
    return false;
  m_away = false;
  return true;
}
}  // namespace workout_events
}  // namespace wearable
