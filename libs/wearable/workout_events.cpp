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
// The weight in the mean of a stop's positions of one without an accuracy.
double constexpr kUnknownAccuracyMeters = 50;
// Moving off is beyond this from the stop: its accuracy's share in between these, and the filter's share.
double constexpr kResumeAccuracyFactor = 1.5;
double constexpr kMinResumeMeters = 15;
double constexpr kMaxResumeMeters = 50;
double constexpr kResumeFilterFactor = 1.5;
}  // namespace

double GetStopSpeed(bool bicycle)
{
  return bicycle ? 1.5 : 0.5;
}

double GetSilentSeconds(bool bicycle, double distanceFilterMeters)
{
  return std::max(bicycle ? 10.0 : 15.0, kSilentFilterFactor * distanceFilterMeters / GetStopSpeed(bicycle));
}

AutoPause::AutoPause(bool bicycle, double distanceFilterMeters)
  : m_bicycle(bicycle)
  , m_stopSpeed(GetStopSpeed(bicycle))
  , m_stopSeconds(bicycle ? 4 : 8)
  , m_distanceFilterMeters(distanceFilterMeters)
  , m_silentSeconds(GetSilentSeconds(bicycle, distanceFilterMeters))
{}

void AutoPause::SetDistanceFilter(double meters, double nowSeconds)
{
  m_distanceFilterMeters = meters;
  m_silentSeconds = GetSilentSeconds(m_bicycle, meters);
  m_armedAt = std::max(m_armedAt, nowSeconds);
}

void AutoPause::WaitFrom(m2::PointD const & point, double seconds, double accuracyMeters)
{
  m_lastPoint = point;
  m_lastAccuracy = accuracyMeters;
  m_lastTime = seconds;
}

std::optional<double> AutoPause::GetSilentDeadline() const
{
  if (m_paused || !m_lastTime)
    return {};
  return std::max(*m_lastTime, m_armedAt) + m_silentSeconds;
}

void AutoPause::AddToAnchor(m2::PointD const & point, double accuracy)
{
  // An accuracy not known counts as a coarse one.
  double const meters = accuracy < 0 ? kUnknownAccuracyMeters : std::max(accuracy, 1.0);
  double const weight = 1 / (meters * meters);
  m_anchorSum += point * weight;
  m_anchorWeight += weight;
}

void AutoPause::ResetAnchor()
{
  m_anchorSum = m2::PointD::Zero();
  m_anchorWeight = 0;
}

AutoPause::Result AutoPause::Pause(double time)
{
  m_paused = true;
  m_fastInARow = 0;
  m_beyondMeters.reset();
  m_insideTime = time;
  m_slowSince.reset();
  return {Event::Paused, time, 0};
}

AutoPause::Result AutoPause::Tick(double nowSeconds)
{
  auto const deadline = GetSilentDeadline();
  if (!deadline || nowSeconds < *deadline)
    return {};
  // The user stopped about when the positions did, where the last one was.
  ResetAnchor();
  AddToAnchor(*m_lastPoint, m_lastAccuracy);
  return Pause(*m_lastTime);
}

AutoPause::Result AutoPause::Update(m2::PointD const & point, double timestampSeconds, double speedMps,
                                    double dopplerMps, double accuracyMeters)
{
  double const speed = speedMps;
  m_lastPoint = point;
  m_lastAccuracy = accuracyMeters;
  m_lastTime = timestampSeconds;
  m_armedAt = std::max(m_armedAt, timestampSeconds);

  if (!m_paused)
  {
    if (speed < 0)
      return {};
    if (speed >= m_stopSpeed)
    {
      m_slowSince.reset();
      return {};
    }
    if (!m_slowSince)
    {
      m_slowSince = timestampSeconds;
      ResetAnchor();
    }
    // The slow positions are where the user stands.
    AddToAnchor(point, accuracyMeters);
    if (timestampSeconds - *m_slowSince < m_stopSeconds)
      return {};
    return Pause(*m_slowSince);
  }

  m_fastInARow = dopplerMps >= 2 * m_stopSpeed ? m_fastInARow + 1 : 0;
  double const away = mercator::DistanceOnEarth(GetAnchor(), point);
  double const radius = std::max(std::clamp(kResumeAccuracyFactor * accuracyMeters, kMinResumeMeters, kMaxResumeMeters),
                                 kResumeFilterFactor * m_distanceFilterMeters);
  bool const goesAway = away >= radius && m_beyondMeters && away > *m_beyondMeters;
  if (m_fastInARow < 2 && !goesAway)
  {
    if (away >= radius)
    {
      m_beyondMeters = away;
    }
    else
    {
      m_beyondMeters.reset();
      // Still at the stop: the user left after this. Farther it may be the way off already.
      if (away < radius / 2)
        m_insideTime = timestampSeconds;
      AddToAnchor(point, accuracyMeters);
    }
    return {};
  }
  m_paused = false;
  m_fastInARow = 0;
  m_beyondMeters.reset();
  // The way from the stop took time, at the speed or a brisk start; not before the last position at the stop.
  double const time = std::max(timestampSeconds - away / std::max(speed, 2 * m_stopSpeed), m_insideTime);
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
