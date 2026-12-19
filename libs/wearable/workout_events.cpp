#include "wearable/workout_events.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

#include <algorithm>

namespace wearable
{
namespace workout_events
{
namespace
{
// How far apart the positions come at the stop speed with the plan's distance filter, with a margin.
double constexpr kSilentFilterFactor = 1.5;

double GetSilentSeconds(double baseSeconds, double distanceFilterMeters, double stopSpeed)
{
  return std::max(baseSeconds, kSilentFilterFactor * distanceFilterMeters / stopSpeed);
}
}  // namespace

AutoPause::AutoPause(bool bicycle, double distanceFilterMeters)
  : m_stopSpeed(bicycle ? 1.5 : 0.5)
  , m_stopSeconds(bicycle ? 4 : 8)
  , m_baseSilentSeconds(bicycle ? 10 : 15)
  , m_silentSeconds(GetSilentSeconds(m_baseSilentSeconds, distanceFilterMeters, m_stopSpeed))
{}

void AutoPause::SetDistanceFilter(double meters, double nowSeconds)
{
  m_silentSeconds = GetSilentSeconds(m_baseSilentSeconds, meters, m_stopSpeed);
  m_armedAt = std::max(m_armedAt, nowSeconds);
}

std::optional<double> AutoPause::GetSilentDeadline() const
{
  if (m_paused || !m_lastTime)
    return {};
  return std::max(*m_lastTime, m_armedAt) + m_silentSeconds;
}

AutoPause::Result AutoPause::Pause(m2::PointD const & anchor, double time)
{
  m_paused = true;
  m_anchor = anchor;
  m_fastInARow = 0;
  m_slowSince.reset();
  return {Event::Paused, time, 0};
}

AutoPause::Result AutoPause::Tick(double nowSeconds)
{
  auto const deadline = GetSilentDeadline();
  if (!deadline || nowSeconds < *deadline)
    return {};
  // The user stopped about when the positions did.
  return Pause(*m_lastPoint, *m_lastTime);
}

AutoPause::Result AutoPause::Update(m2::PointD const & point, double timestampSeconds, double speedMps,
                                    double accuracyMeters)
{
  // Without the GPS's speed, the way since the last position.
  double speed = speedMps;
  if (speed < 0 && m_lastPoint && m_lastTime && timestampSeconds > *m_lastTime)
    speed = mercator::DistanceOnEarth(*m_lastPoint, point) / (timestampSeconds - *m_lastTime);
  auto const previousTime = m_lastTime;
  m_lastPoint = point;
  m_lastTime = timestampSeconds;
  m_armedAt = std::max(m_armedAt, timestampSeconds);
  if (speed < 0)
    return {};

  if (!m_paused)
  {
    if (speed >= m_stopSpeed)
    {
      m_slowSince.reset();
      return {};
    }
    if (!m_slowSince)
      m_slowSince = timestampSeconds;
    if (timestampSeconds - *m_slowSince < m_stopSeconds)
      return {};
    return Pause(point, *m_slowSince);
  }

  m_fastInARow = speed >= 2 * m_stopSpeed ? m_fastInARow + 1 : 0;
  double const away = mercator::DistanceOnEarth(m_anchor, point);
  if (m_fastInARow < 2 && away < std::clamp(1.5 * accuracyMeters, 15.0, 50.0))
    return {};
  m_paused = false;
  m_fastInARow = 0;
  // The way from the stop took time, at the speed or a brisk start; not before the position before this one.
  double time = timestampSeconds - away / std::max(speed, 2 * m_stopSpeed);
  if (previousTime)
    time = std::max(time, *previousTime);
  return {Event::Resumed, std::min(time, timestampSeconds), away};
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

std::string DebugPrint(Lap const & lap)
{
  return "Lap(" + std::to_string(lap.m_number) + ", " + std::to_string(lap.m_meters) + " m, " +
         std::to_string(lap.m_seconds) + " s)";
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
