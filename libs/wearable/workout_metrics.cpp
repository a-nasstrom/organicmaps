#include "wearable/workout_metrics.hpp"

#include "base/assert.hpp"
#include "base/string_utils.hpp"

#include <algorithm>
#include <cmath>

namespace wearable
{
std::string DebugPrint(Metric metric)
{
  switch (metric)
  {
  case Metric::ElapsedTime: return "ElapsedTime";
  case Metric::Distance: return "Distance";
  case Metric::CurrentPace: return "CurrentPace";
  case Metric::AveragePace: return "AveragePace";
  case Metric::CurrentSpeed: return "CurrentSpeed";
  case Metric::AverageSpeed: return "AverageSpeed";
  case Metric::HeartRate: return "HeartRate";
  case Metric::HeartRateZone: return "HeartRateZone";
  case Metric::Ascent: return "Ascent";
  case Metric::Altitude: return "Altitude";
  case Metric::Energy: return "Energy";
  case Metric::Steps: return "Steps";
  case Metric::RemainingDistance: return "RemainingDistance";
  case Metric::RemainingTime: return "RemainingTime";
  case Metric::Arrival: return "Arrival";
  case Metric::ClockTime: return "ClockTime";
  case Metric::TimeToSunset: return "TimeToSunset";
  case Metric::Count: break;
  }
  UNREACHABLE();
}

namespace workout_metrics
{
namespace
{
bool IsRoute(Metric metric)
{
  return metric == Metric::RemainingDistance || metric == Metric::RemainingTime || metric == Metric::Arrival;
}
}  // namespace

// Our choice after the Workout app (time, distance, pace, heart rate first) and the hiking watches (ascent and
// altitude for a hike): the most looked at on the first page. Navigating, the way ahead first, as the
// navigation apps' bottom bar: the time on the way, the distance left, the arrival and how fast; then the way
// done and the heart.
MetricPages GetDefaultPages(WorkoutKind kind, bool navigating)
{
  if (navigating)
  {
    switch (kind)
    {
    case WorkoutKind::Walk:
      return {{Metric::ElapsedTime, Metric::RemainingDistance, Metric::Arrival, Metric::CurrentPace},
              {Metric::Distance, Metric::HeartRate, Metric::RemainingTime, Metric::AveragePace},
              {Metric::HeartRateZone, Metric::Steps, Metric::Energy}};
    case WorkoutKind::Hike:
      return {{Metric::ElapsedTime, Metric::RemainingDistance, Metric::Arrival, Metric::Ascent},
              {Metric::Distance, Metric::HeartRate, Metric::RemainingTime, Metric::Altitude},
              {Metric::AveragePace, Metric::HeartRateZone, Metric::Energy, Metric::TimeToSunset}};
    case WorkoutKind::Ride:
      return {{Metric::ElapsedTime, Metric::RemainingDistance, Metric::Arrival, Metric::CurrentSpeed},
              {Metric::Distance, Metric::HeartRate, Metric::RemainingTime, Metric::Ascent},
              {Metric::AverageSpeed, Metric::HeartRateZone, Metric::Energy, Metric::TimeToSunset}};
    case WorkoutKind::Drive:
      return {{Metric::ElapsedTime, Metric::RemainingDistance, Metric::Arrival, Metric::CurrentSpeed},
              {Metric::Distance, Metric::RemainingTime, Metric::AverageSpeed, Metric::ClockTime}};
    case WorkoutKind::Count: UNREACHABLE();
    }
  }
  MetricPages pages;
  switch (kind)
  {
  case WorkoutKind::Walk:
    pages = {{Metric::ElapsedTime, Metric::Distance, Metric::CurrentPace, Metric::HeartRate},
             {Metric::HeartRateZone, Metric::AveragePace, Metric::Steps, Metric::Energy}};
    break;
  case WorkoutKind::Hike:
    pages = {{Metric::ElapsedTime, Metric::Distance, Metric::Ascent, Metric::HeartRate},
             {Metric::Altitude, Metric::AveragePace, Metric::HeartRateZone, Metric::Energy}};
    break;
  case WorkoutKind::Ride:
    pages = {{Metric::ElapsedTime, Metric::Distance, Metric::CurrentSpeed, Metric::HeartRate},
             {Metric::AverageSpeed, Metric::Ascent, Metric::HeartRateZone, Metric::Energy}};
    break;
  case WorkoutKind::Drive:
    pages = {{Metric::ElapsedTime, Metric::Distance, Metric::CurrentSpeed, Metric::ClockTime}};
    break;
  case WorkoutKind::Count: UNREACHABLE();
  }
  return pages;
}

bool IsAvailable(Metric metric, WorkoutKind kind, bool navigating)
{
  bool const onFoot = kind == WorkoutKind::Walk || kind == WorkoutKind::Hike;
  switch (metric)
  {
  case Metric::CurrentPace:
  case Metric::AveragePace: return onFoot;
  case Metric::CurrentSpeed:
  case Metric::AverageSpeed: return !onFoot;
  case Metric::Steps: return onFoot;
  case Metric::RemainingDistance:
  case Metric::RemainingTime:
  case Metric::Arrival: return navigating;
  case Metric::Count: return false;
  default: return true;
  }
}

std::vector<Metric> GetChoices(WorkoutKind kind, bool navigating)
{
  std::vector<Metric> choices;
  for (uint8_t i = 0; i < static_cast<uint8_t>(Metric::Count); ++i)
    if (IsAvailable(static_cast<Metric>(i), kind, navigating))
      choices.push_back(static_cast<Metric>(i));
  return choices;
}

MetricPages ToLargeType(MetricPages const & pages)
{
  MetricPages large;
  for (auto const & page : pages)
    for (size_t i = 0; i < page.size(); i += kLargeFieldsPerPage)
      large.emplace_back(page.begin() + i, page.begin() + std::min(i + kLargeFieldsPerPage, page.size()));
  return large;
}

std::string ToString(MetricPages const & pages)
{
  std::string text;
  for (auto const & page : pages)
  {
    if (!text.empty())
      text += ';';
    for (size_t i = 0; i < page.size(); ++i)
    {
      if (i > 0)
        text += ',';
      text += std::to_string(static_cast<int>(page[i]));
    }
  }
  return text;
}

std::optional<MetricPages> FromString(std::string const & text, WorkoutKind kind, bool navigating)
{
  MetricPages pages;
  for (auto const & pageText : strings::Tokenize(text, ";"))
  {
    MetricPage page;
    for (auto const & field : strings::Tokenize(pageText, ","))
    {
      int number = 0;
      if (!strings::to_int(field, number) || number < 0 || number >= static_cast<int>(Metric::Count))
        return {};
      auto const metric = static_cast<Metric>(number);
      if (!IsAvailable(metric, kind, navigating))
        return {};
      page.push_back(metric);
    }
    if (page.empty() || page.size() > kFieldsPerPage)
      return {};
    pages.push_back(std::move(page));
  }
  // The route's page belongs to a navigation: pages kept without it are a recording's.
  bool const hasRoute = std::any_of(pages.begin(), pages.end(), [](MetricPage const & page)
  { return std::any_of(page.begin(), page.end(), IsRoute); });
  if (pages.empty() || hasRoute != navigating)
    return {};
  return pages;
}

std::optional<double> GetCurrentSpeed(std::vector<WorkoutPoint> const & points)
{
  if (points.size() < 2)
    return {};
  auto const & last = points.back();
  // The last point at least the window before the end.
  auto it = std::find_if(points.rbegin(), points.rend(),
                         [&](WorkoutPoint const & p) { return last.m_time - p.m_time >= kCurrentWindowSeconds; });
  if (it == points.rend())
    return {};
  double const seconds = last.m_time - it->m_time;
  return (last.m_distance - it->m_distance) / seconds;
}

std::optional<size_t> GetZone(double heartRate, double maxHeartRate)
{
  using workout_analysis::kZoneBounds;
  using workout_analysis::kZonesCount;
  if (maxHeartRate <= 0 || heartRate < kZoneBounds[0] * maxHeartRate)
    return {};
  for (size_t zone = kZonesCount; zone > 0; --zone)
    if (heartRate >= kZoneBounds[zone - 1] * maxHeartRate)
      return zone;
  return {};
}

void ClimbCounter::Add(double altitude)
{
  ++m_count;
  if (!m_reference)
  {
    m_reference = altitude;
    return;
  }
  if (std::abs(altitude - *m_reference) <= m_deadBand)
    return;
  if (altitude > *m_reference)
    m_climbs.m_ascent += altitude - *m_reference;
  else
    m_climbs.m_descent += *m_reference - altitude;
  m_reference = altitude;
}

std::optional<Climbs> ClimbCounter::Get() const
{
  if (m_count < 2)
    return {};
  return m_climbs;
}

std::optional<Climbs> GetClimbs(std::vector<WorkoutPoint> const & points, double deadBand)
{
  ClimbCounter counter(deadBand);
  for (auto const & point : points)
    if (point.m_altitude)
      counter.Add(*point.m_altitude);
  return counter.Get();
}
}  // namespace workout_metrics
}  // namespace wearable
