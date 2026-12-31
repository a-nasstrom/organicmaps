#include "wearable/barometer.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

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

void Barometer::AddPressure(double seconds, double pascals, std::optional<double> celsius, Moves moves)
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
  m_heights.emplace_back(seconds, height);
  while (m_heights.front().first < seconds - kKeptSeconds)
    m_heights.pop_front();
  if (isGap)
    m_recent.clear();
  m_recent.emplace_back(seconds, height);
  while (m_recent.size() > 2 && m_recent[1].first <= seconds - kClimbSpeedSeconds)
    m_recent.pop_front();
  if (isGap)
  {
    m_climbs.Rebase(height);
    EndHold();
  }
  else if (moves == Moves::Carried)
  {
    // The reference goes along: a climb begun before is kept, a stop's drift until here is the weather's.
    double const from = m_holdSince ? m_holdHeight : m_lastClimbHeight;
    m_climbs.Rebase(m_climbs.GetReference().value_or(from) + height - from);
    EndHold();
  }
  else if (IsTooFast())
  {
    // A lift's height is no climb: counted from its top, a hold too.
    m_climbs.Rebase(height);
    if (m_holdSince)
      BeginHold(seconds, height);
  }
  else if (moves == Moves::ByUser && !m_holdSince)
  {
    m_climbs.Add(height);
  }
  else
  {
    // Standing, or moving again after it: the change since the hold began is the user's once the weather cannot make
    // it, counted then (a slow steep climb the stop detector calls stopped), and the hold goes on from there.
    if (!m_holdSince)
      BeginHold(m_lastClimbSeconds, m_lastClimbHeight);
    m_held.emplace_back(seconds, height);
    // The window slides: the drift before it is the weather's, moved into the reference.
    while (m_held.size() > 1 && m_held.front().first < seconds - kHoldWindowSeconds)
      m_held.pop_front();
    if (m_held.front().first != *m_holdSince)
    {
      if (auto const reference = m_climbs.GetReference())
        m_climbs.Rebase(*reference + m_held.front().second - m_holdHeight);
      m_holdSince = m_held.front().first;
      m_holdHeight = m_held.front().second;
    }
    double const change = height - m_holdHeight;
    if (std::abs(change) > kWeatherMetersPerHour * (seconds - *m_holdSince) / 3600)
    {
      auto const reference = m_climbs.GetReference();
      m_climbs.Add(height);
      if (m_climbs.GetReference() != reference)
        BeginHold(seconds, height);
    }
    else if (moves == Moves::ByUser)
    {
      // Moving again: the weather's change while standing is no climb, the change before it still counts.
      m_climbs.Rebase(m_climbs.GetReference().value_or(height) + change);
    }
    if (moves == Moves::ByUser)
      EndHold();
  }
  if (!m_holdSince)
  {
    m_lastClimbSeconds = seconds;
    m_lastClimbHeight = height;
  }
}

void Barometer::AddTerrain(double seconds, double meters, double horizontalAccuracy)
{
  if (horizontalAccuracy < 0 || horizontalAccuracy > kMaxTerrainAccuracy || !IsLive(seconds))
    return;
  m_lastTerrainSeconds = seconds;
  AddReference(seconds, meters, std::hypot(kTerrainSigmaMeters, kSlope * horizontalAccuracy), horizontalAccuracy);
}

void Barometer::AddGps(double seconds, std::optional<double> gps, std::optional<double> verticalAccuracy)
{
  if (!gps || !verticalAccuracy || *verticalAccuracy > kMaxVerticalAccuracy || !IsLive(seconds) ||
      (m_lastTerrainSeconds && seconds - *m_lastTerrainSeconds < kTerrainHoldSeconds))
  {
    return;
  }
  AddReference(seconds, *gps, std::max(*verticalAccuracy, kTerrainSigmaMeters), *verticalAccuracy);
}

void Barometer::AddReference(double seconds, double height, double sigma, double accuracy)
{
  double const offset = height - *GetClimbHeight(seconds);
  if (!m_startSeconds)
  {
    if (accuracy > kMaxStartAccuracy)
      return;
    m_startSeconds = seconds;
  }
  if (seconds - *m_startSeconds <= kStartSeconds)
  {
    if (accuracy > kMaxStartAccuracy)
      return;
    m_startOffsets.push_back(offset);
    m_offset = Median(m_startOffsets);
    m_lastReferenceSeconds = seconds;
    return;
  }
  if (std::abs(offset - *m_offset) > std::max(kOutlierSigmas * sigma, kOutlierMeters))
  {
    if (!m_outliersSince)
      m_outliersSince = seconds;
    if (seconds - *m_outliersSince < kOutlierSeconds)
      return;
  }
  else
  {
    m_outliersSince.reset();
  }
  // Weighted by the reference's error against the terrain's best: a coarse one corrects as slowly as its square.
  double const weight = kTerrainSigmaMeters * kTerrainSigmaMeters / (sigma * sigma);
  double const elapsed = std::min(seconds - *m_lastReferenceSeconds, kMaxReferenceSeconds);
  *m_offset += (1 - std::exp(-elapsed * weight / kOffsetTauSeconds)) * (offset - *m_offset);
  m_lastReferenceSeconds = seconds;
}

void Barometer::BeginHold(double seconds, double height)
{
  m_holdSince = seconds;
  m_holdHeight = height;
  m_held.assign(1, {seconds, height});
}

void Barometer::EndHold()
{
  m_holdSince.reset();
  m_held.clear();
}

void Barometer::GoBackClimb(workout_metrics::ClimbCounter::Mark const & mark)
{
  m_climbs.GoBack(mark, GetClimbHeight());
  EndHold();
  m_lastClimbSeconds = m_lastPressureSeconds.value_or(0);
  m_lastClimbHeight = m_relative;
}

bool Barometer::IsTooFast() const
{
  // Over less than half the span (after a gap, at the start) not judged.
  double const span = m_recent.back().first - m_recent.front().first;
  if (span < kClimbSpeedSeconds / 2)
    return false;
  double const speed = (m_recent.back().second - m_recent.front().second) / span;
  return speed > kMaxClimbSpeed || -speed > (m_isBicycle ? kMaxDescentSpeedByBicycle : kMaxDescentSpeedOnFoot);
}

std::optional<double> Barometer::GetAltitude() const
{
  if (!m_median || !m_offset)
    return {};
  return m_relative + *m_offset;
}

std::optional<double> Barometer::GetAltitude(double seconds) const
{
  auto const height = GetClimbHeight(seconds);
  if (!height || !m_offset)
    return {};
  return *height + *m_offset;
}

std::optional<double> Barometer::GetClimbHeight() const
{
  if (!m_median)
    return {};
  return m_relative;
}

std::optional<double> Barometer::GetClimbHeight(double seconds) const
{
  auto const next = std::upper_bound(m_heights.begin(), m_heights.end(), seconds,
                                     [](double time, auto const & height) { return time < height.first; });
  if (next == m_heights.begin())
    return {};
  auto const & [time, height] = *std::prev(next);
  if (seconds - time > kStaleSeconds)
    return {};
  return height;
}

double Barometer::GetKelvin(std::optional<double> celsius) const
{
  if (celsius)
    return *celsius + kKelvinAtZeroCelsius;
  double const altitude = std::clamp(GetAltitude().value_or(0), kMinStandardAltitude, kMaxStandardAltitude);
  return kSeaLevelKelvin - kLapseKelvinPerMeter * altitude;
}
}  // namespace wearable
