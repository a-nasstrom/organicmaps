#include "wearable/barometer.hpp"

#include <algorithm>
#include <cmath>

namespace wearable
{
namespace
{
double constexpr kKelvinAtZeroCelsius = 273.15;
// The standard atmosphere's lapse rate holds up to the tropopause.
double constexpr kMinStandardAltitude = -500;
double constexpr kMaxStandardAltitude = 11'000;

double Median(std::vector<double> values)
{
  std::sort(values.begin(), values.end());
  size_t const half = values.size() / 2;
  return values.size() % 2 == 1 ? values[half] : (values[half - 1] + values[half]) / 2;
}
}  // namespace

void Barometer::AddPressure(double seconds, double pascals, std::optional<double> celsius, bool counts)
{
  // After a gap the samples before it are another place's: the change across it is taken whole, but not climbed: the
  // GPS's and the map's heights counted meanwhile (WorkoutSession).
  bool const isGap = !IsLive(seconds);
  if (isGap)
    m_window.clear();
  m_window.push_back(pascals);
  if (m_window.size() > kMedianSamples)
    m_window.pop_front();
  double const median = Median({m_window.begin(), m_window.end()});
  // Step by step, so that a change of the temperature scales only the changes after it.
  if (m_median)
    m_relative += kMetersPerKelvin * GetKelvin(celsius) * std::log(*m_median / median);
  m_median = median;
  m_lastPressureSeconds = seconds;
  double const height = *GetClimbHeight();
  if (isGap)
  {
    m_climbs.Rebase(height);
    m_holdSince.reset();
  }
  else if (counts && !m_holdSince)
  {
    m_climbs.Add(height);
  }
  else
  {
    // Standing, or moving again after it: the change since the hold began is the user's once the weather cannot make
    // it, counted then (a slow steep climb the stop detector calls stopped), and the hold goes on from there.
    if (!m_holdSince)
    {
      m_holdSince = m_lastClimbSeconds;
      m_holdHeight = m_lastClimbHeight;
    }
    double const change = height - m_holdHeight;
    if (std::abs(change) > kWeatherMetersPerHour * (seconds - *m_holdSince) / 3600)
    {
      auto const reference = m_climbs.GetReference();
      m_climbs.Add(height);
      if (m_climbs.GetReference() != reference)
      {
        m_holdSince = seconds;
        m_holdHeight = height;
      }
    }
    else if (counts)
    {
      // Moving again: the weather's change while standing is no climb, the change before it still counts.
      m_climbs.Rebase(m_climbs.GetReference().value_or(height) + change);
    }
    if (counts)
      m_holdSince.reset();
  }
  if (!m_holdSince)
  {
    m_lastClimbSeconds = seconds;
    m_lastClimbHeight = height;
  }
}

void Barometer::AddReference(double seconds, std::optional<double> terrain, std::optional<double> horizontalAccuracy,
                             std::optional<double> gps, std::optional<double> verticalAccuracy)
{
  // Stopped, the barometer's height does not follow the user: the offset would take the change.
  if (!IsLive(seconds))
    return;
  std::optional<double> height;
  double sigma = 0;
  if (terrain && horizontalAccuracy && *horizontalAccuracy <= kMaxTerrainAccuracy)
  {
    height = terrain;
    sigma = std::hypot(kTerrainSigmaMeters, kSlope * *horizontalAccuracy);
    m_lastTerrainSeconds = seconds;
  }
  else if (gps && verticalAccuracy && *verticalAccuracy <= kMaxVerticalAccuracy &&
           !(m_lastTerrainSeconds && seconds - *m_lastTerrainSeconds < kTerrainHoldSeconds))
  {
    height = gps;
    sigma = std::max(*verticalAccuracy, kTerrainSigmaMeters);
  }
  if (!height)
    return;

  double const offset = *height - m_relative;
  if (!m_startSeconds)
    m_startSeconds = seconds;
  if (seconds - *m_startSeconds <= kStartSeconds)
  {
    m_startOffsets.push_back(offset);
    m_offset = Median(m_startOffsets);
  }
  else
  {
    // Weighted by the reference's error against the terrain's best: a coarse one corrects as slowly as its square.
    double const weight = kTerrainSigmaMeters * kTerrainSigmaMeters / (sigma * sigma);
    double const gain = 1 - std::exp(-(seconds - *m_lastReferenceSeconds) * weight / kOffsetTauSeconds);
    *m_offset += gain * (offset - *m_offset);
  }
  m_lastReferenceSeconds = seconds;
}

bool Barometer::IsLive(double seconds) const
{
  return m_lastPressureSeconds && seconds - *m_lastPressureSeconds <= kStaleSeconds;
}

std::optional<double> Barometer::GetAltitude() const
{
  if (!m_median || !m_offset)
    return {};
  return m_relative + *m_offset;
}

std::optional<double> Barometer::GetClimbHeight() const
{
  if (!m_median)
    return {};
  return m_relative;
}

double Barometer::GetKelvin(std::optional<double> celsius) const
{
  if (celsius)
    return *celsius + kKelvinAtZeroCelsius;
  double const altitude = std::clamp(GetAltitude().value_or(0), kMinStandardAltitude, kMaxStandardAltitude);
  return kSeaLevelKelvin - kLapseKelvinPerMeter * altitude;
}
}  // namespace wearable
