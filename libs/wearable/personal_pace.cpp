#include "wearable/personal_pace.hpp"

#include "wearable/workout_session.hpp"

#include "base/assert.hpp"
#include "base/string_utils.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace wearable
{
size_t PersonalPace::GetBand(double grade)
{
  return static_cast<size_t>(std::upper_bound(kBandBounds.begin(), kBandBounds.end(), grade) - kBandBounds.begin());
}

void PersonalPace::SetRoute(std::vector<double> const & distances, std::vector<double> const & altitudes,
                            std::vector<double> const & routeSeconds)
{
  ASSERT_EQUAL(distances.size(), altitudes.size(), ());
  ASSERT_EQUAL(distances.size(), routeSeconds.size(), ());
  m_stretches.clear();
  m_last.reset();
  size_t const count = std::min({distances.size(), altitudes.size(), routeSeconds.size()});
  auto const altitudeAt = [&](double meters)
  {
    auto const it = std::lower_bound(distances.begin(), distances.begin() + count, meters);
    if (it == distances.begin())
      return altitudes.front();
    if (it == distances.begin() + count)
      return altitudes[count - 1];
    size_t const i = static_cast<size_t>(it - distances.begin());
    double const share = (meters - distances[i - 1]) / std::max(distances[i] - distances[i - 1], 1e-9);
    return altitudes[i - 1] + (altitudes[i] - altitudes[i - 1]) * share;
  };
  for (size_t i = 1; i < count; ++i)
  {
    double const from = distances[i - 1];
    double const to = distances[i];
    if (to <= from)
      continue;
    double const middle = (from + to) / 2;
    double const low = std::max(middle - kGradeMeters / 2, distances.front());
    double const high = std::min(middle + kGradeMeters / 2, distances[count - 1]);
    double const grade = high > low ? (altitudeAt(high) - altitudeAt(low)) / (high - low) : 0;
    m_stretches.push_back({from, to, std::max(routeSeconds[i] - routeSeconds[i - 1], 0.0), GetBand(grade)});
  }
}

double PersonalPace::GetOverallFactor() const
{
  double route = 0, user = 0;
  for (auto const & band : m_bands)
  {
    route += band.m_routeSeconds;
    user += band.m_seconds;
  }
  return std::clamp((user + kPriorSeconds) / (route + kPriorSeconds), kMinFactor, kMaxFactor);
}

double PersonalPace::GetFactor(size_t band) const
{
  CHECK_LESS(band, kBandCount, ());
  Band const & b = m_bands[band];
  return std::clamp((b.m_seconds + kBandPriorSeconds * GetOverallFactor()) / (b.m_routeSeconds + kBandPriorSeconds),
                    kMinFactor, kMaxFactor);
}

std::array<double, PersonalPace::kBandCount> PersonalPace::GetRouteSeconds(double fromMeters, double toMeters) const
{
  std::array<double, kBandCount> seconds{};
  for (auto const & stretch : m_stretches)
  {
    double const from = std::max(fromMeters, stretch.m_from);
    double const to = std::min(toMeters, stretch.m_to);
    if (to > from)
      seconds[stretch.m_band] += stretch.m_routeSeconds * (to - from) / (stretch.m_to - stretch.m_from);
  }
  return seconds;
}

double PersonalPace::GetSeconds(double fromMeters, double toMeters) const
{
  if (toMeters <= fromMeters)
    return 0;
  auto const seconds = GetRouteSeconds(fromMeters, toMeters);
  double total = 0;
  for (size_t band = 0; band < kBandCount; ++band)
    if (seconds[band] > 0)
      total += seconds[band] * GetFactor(band);
  return total;
}

double PersonalPace::GetFlatSecondsPerMeter() const
{
  size_t const flat = GetBand(0);
  double flatMeters = 0, flatSeconds = 0, meters = 0, seconds = 0;
  for (auto const & stretch : m_stretches)
  {
    double const length = stretch.m_to - stretch.m_from;
    meters += length;
    seconds += stretch.m_routeSeconds;
    if (stretch.m_band == flat)
    {
      flatMeters += length;
      flatSeconds += stretch.m_routeSeconds;
    }
  }
  if (flatMeters > 0)
    return flatSeconds / flatMeters * GetFactor(flat);
  return meters > 0 ? seconds / meters * GetOverallFactor() : 0;
}

void PersonalPace::Update(double routeMeters, double timestampSeconds, bool moving)
{
  if (!moving)
  {
    // Standing: the time does not count, the next move starts from here.
    m_last.reset();
    return;
  }
  Position const position{routeMeters, timestampSeconds};
  auto const last = m_last;
  m_last = position;
  if (!last)
    return;
  double const meters = routeMeters - last->m_meters;
  double const seconds = timestampSeconds - last->m_timestamp;
  if (meters <= 0 || seconds <= 0 || seconds > kMaxGapSeconds || meters / seconds > kMaxSpeed)
    return;
  auto const routeSeconds = GetRouteSeconds(last->m_meters, routeMeters);
  double route = 0;
  for (double const s : routeSeconds)
    route += s;
  if (route <= 0 || seconds / route < kMinRatio || seconds / route > kMaxRatio)
    return;
  for (size_t band = 0; band < kBandCount; ++band)
  {
    m_bands[band].m_routeSeconds += routeSeconds[band];
    m_bands[band].m_seconds += seconds * routeSeconds[band] / route;
  }
  // The recent way counts as much as the old.
  double kept = 0;
  for (auto const & band : m_bands)
    kept += band.m_routeSeconds;
  if (kept > kMaxSeconds)
  {
    for (auto & band : m_bands)
    {
      band.m_routeSeconds *= kMaxSeconds / kept;
      band.m_seconds *= kMaxSeconds / kept;
    }
  }
}

std::string PersonalPace::ToString(Bands const & bands)
{
  std::ostringstream out;
  out << std::fixed << std::setprecision(1);
  for (size_t i = 0; i < kBandCount; ++i)
    out << (i > 0 ? ";" : "") << bands[i].m_routeSeconds << "," << bands[i].m_seconds;
  return out.str();
}

std::optional<PersonalPace::Bands> PersonalPace::FromString(std::string_view text)
{
  Bands bands;
  size_t i = 0;
  for (auto const band : strings::Tokenize(text, ";"))
  {
    auto const values = strings::Tokenize(band, ",");
    if (i >= kBandCount || values.size() != 2 || !strings::to_double(values[0], bands[i].m_routeSeconds) ||
        !strings::to_double(values[1], bands[i].m_seconds) || bands[i].m_routeSeconds < 0 || bands[i].m_seconds < 0)
    {
      return {};
    }
    ++i;
  }
  if (i != kBandCount)
    return {};
  return bands;
}

std::string DebugPrint(PersonalPace::Band const & band)
{
  std::ostringstream out;
  out << "Band [" << band.m_routeSeconds << " s by the router, " << band.m_seconds << " s by the user]";
  return out.str();
}

double RestRatio::GetRestSeconds(std::vector<std::pair<double, double>> const & pauses)
{
  double rest = 0;
  for (auto const & [from, to] : pauses)
    rest += std::clamp(to - from, 0.0, kMaxRestSeconds);
  return rest;
}

RestRatio::Outing RestRatio::GetOuting(WorkoutSession const & session, double monoNow)
{
  Outing outing;
  outing.m_id = session.GetHeader().m_wallStartMs;
  auto const snapshot = session.GetSnapshot(monoNow, false /* isNow */);
  outing.m_movingSeconds = snapshot.m_movingSeconds;
  outing.m_restSeconds = GetRestSeconds(session.GetPauses());
  outing.m_doneMeters = session.GetDoneBeforeMeters();
  // To the snapshot's time, as the moving time.
  if (auto const start = session.GetPauseStartSeconds(); start && !session.IsPauseProvisional())
    outing.m_restSeconds += std::clamp(snapshot.m_totalSeconds - *start, 0.0, kMaxRestSeconds);
  return outing;
}

void RestRatio::SetOuting(Outing const & outing)
{
  if (m_outing && m_outing->m_id != outing.m_id)
    Keep(*m_outing);
  m_outing = outing;
  m_isCurrent = true;
}

void RestRatio::Keep(Outing const & outing)
{
  if (outing.m_movingSeconds < kMinOutingSeconds || outing.m_restSeconds > kMaxRatio * outing.m_movingSeconds)
    return;
  m_kept.m_movingSeconds += outing.m_movingSeconds;
  m_kept.m_restSeconds += outing.m_restSeconds;
  if (m_kept.m_movingSeconds > kMaxKeptSeconds)
  {
    double const scale = kMaxKeptSeconds / m_kept.m_movingSeconds;
    m_kept.m_movingSeconds *= scale;
    m_kept.m_restSeconds *= scale;
  }
}

double RestRatio::GetPrior() const
{
  RestRatio kept = *this;
  if (m_outing && !m_isCurrent)
    kept.Keep(*m_outing);
  return std::min((kPrior * kPriorSeconds + kept.m_kept.m_restSeconds) / (kPriorSeconds + kept.m_kept.m_movingSeconds),
                  kMaxRatio);
}

double RestRatio::Get() const
{
  double const prior = GetPrior();
  if (!m_isCurrent)
    return prior;
  // A prior learned from outings weighs more than the first one's: one stop early in an outing moves it less.
  double const weight = std::min(kPriorSeconds + m_kept.m_movingSeconds, kMaxPriorWeightSeconds);
  return std::min((prior * weight + m_outing->m_restSeconds) / (weight + m_outing->m_movingSeconds), kMaxRatio);
}

std::string RestRatio::ToString() const
{
  std::ostringstream out;
  out << std::fixed << std::setprecision(1) << m_kept.m_movingSeconds << "," << m_kept.m_restSeconds;
  if (m_outing)
    out << ";" << m_outing->m_id << "," << m_outing->m_movingSeconds << "," << m_outing->m_restSeconds;
  return out.str();
}

std::optional<RestRatio> RestRatio::FromString(std::string_view text)
{
  auto const parts = strings::Tokenize(text, ";");
  if (parts.empty() || parts.size() > 2)
    return {};
  RestRatio rests;
  auto const kept = strings::Tokenize(parts[0], ",");
  if (kept.size() != 2 || !strings::to_double(kept[0], rests.m_kept.m_movingSeconds) ||
      !strings::to_double(kept[1], rests.m_kept.m_restSeconds) || rests.m_kept.m_movingSeconds < 0 ||
      rests.m_kept.m_restSeconds < 0)
  {
    return {};
  }
  if (parts.size() == 2)
  {
    auto const last = strings::Tokenize(parts[1], ",");
    Outing outing;
    if (last.size() != 3 || !strings::to_int(last[0], outing.m_id) ||
        !strings::to_double(last[1], outing.m_movingSeconds) || !strings::to_double(last[2], outing.m_restSeconds) ||
        outing.m_movingSeconds < 0 || outing.m_restSeconds < 0)
    {
      return {};
    }
    rests.m_outing = outing;
  }
  // Kept values no outings give: a broken text, not to be learned from.
  if (rests.m_kept.m_restSeconds > kMaxRatio * rests.m_kept.m_movingSeconds ||
      rests.m_kept.m_movingSeconds > kMaxKeptSeconds + 1)
  {
    return {};
  }
  // The last outing over the bound is dropped, as Keep would not keep it; one under way gets its own again.
  if (rests.m_outing && rests.m_outing->m_restSeconds > kMaxRatio * rests.m_outing->m_movingSeconds)
    rests.m_outing.reset();
  return rests;
}

std::string ToKeptText(PersonalPace::Bands const & bands, RestRatio const & rests)
{
  return PersonalPace::ToString(bands) + "|" + rests.ToString();
}

std::optional<std::pair<PersonalPace::Bands, RestRatio>> FromKeptText(std::string_view text)
{
  auto const bar = text.find('|');
  auto const bands = PersonalPace::FromString(text.substr(0, bar));
  if (!bands)
    return {};
  std::optional<RestRatio> rests;
  if (bar != std::string_view::npos)
    rests = RestRatio::FromString(text.substr(bar + 1));
  return std::make_pair(*bands, rests.value_or(RestRatio()));
}

std::string DebugPrint(RestRatio::Outing const & outing)
{
  std::ostringstream out;
  out << "Outing [" << outing.m_id << ", " << outing.m_movingSeconds << " s moving, " << outing.m_restSeconds
      << " s of rests]";
  return out.str();
}
}  // namespace wearable
