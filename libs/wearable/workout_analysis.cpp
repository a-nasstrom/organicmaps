#include "wearable/workout_analysis.hpp"

#include "wearable/map_matching.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <cmath>

namespace wearable
{
std::string DebugPrint(WorkoutPoint const & point)
{
  return "WorkoutPoint(" + std::to_string(point.m_time) + " s, " + std::to_string(point.m_distance) + " m)";
}
}  // namespace wearable

namespace wearable::workout_analysis
{
double GetMaxHeartRate(double ageYears)
{
  return 208 - 0.7 * ageYears;
}

std::array<double, kZonesCount> GetZoneSeconds(std::vector<WorkoutPoint> const & points, double maxHeartRate)
{
  std::array<double, kZonesCount> seconds{};
  if (maxHeartRate <= 0)
    return seconds;
  for (size_t i = 1; i < points.size(); ++i)
  {
    auto const & from = points[i - 1];
    if (!from.m_heartRate)
      continue;
    double const share = *from.m_heartRate / maxHeartRate;
    if (share < kZoneBounds.front())
      continue;
    size_t zone = kZonesCount - 1;
    for (size_t z = 0; z < kZonesCount; ++z)
    {
      if (share < kZoneBounds[z + 1])
      {
        zone = z;
        break;
      }
    }
    seconds[zone] += std::max(points[i].m_time - from.m_time, 0.0);
  }
  return seconds;
}

Terrain GetTerrain(std::vector<WorkoutPoint> const & points)
{
  Terrain terrain;
  std::optional<double> reference;
  // The way since the last change beyond the noise: up or down once the height leaves the threshold.
  double pending = 0;
  std::optional<double> lastDistance;
  for (auto const & point : points)
  {
    if (lastDistance)
      pending += std::max(point.m_distance - *lastDistance, 0.0);
    lastDistance = point.m_distance;
    if (!point.m_altitude)
      continue;
    double const altitude = *point.m_altitude;
    terrain.m_minAltitude = std::min(terrain.m_minAltitude.value_or(altitude), altitude);
    terrain.m_maxAltitude = std::max(terrain.m_maxAltitude.value_or(altitude), altitude);
    if (!reference)
    {
      reference = altitude;
      pending = 0;
      continue;
    }
    if (std::abs(altitude - *reference) <= kClimbThreshold)
      continue;
    if (pending > 0 && std::abs(altitude - *reference) / pending >= kFlatGrade)
      (altitude > *reference ? terrain.m_uphillMeters : terrain.m_downhillMeters) += pending;
    pending = 0;
    reference = altitude;
  }
  return terrain;
}

std::vector<Split> GetSplits(std::vector<WorkoutPoint> const & points, double unitMeters)
{
  std::vector<Split> splits;
  if (unitMeters <= 0 || points.size() < 2 || points.back().m_distance <= 0)
    return splits;

  double startTime = points.front().m_time;
  double startDistance = 0;
  double mark = unitMeters;
  double beatsTime = 0, beats = 0;
  auto const close = [&](double time, double distance)
  {
    Split split{distance - startDistance, time - startTime, {}};
    if (beatsTime > 0)
      split.m_averageHeartRate = beats / beatsTime;
    splits.push_back(split);
    startTime = time;
    startDistance = distance;
    beatsTime = beats = 0;
  };
  for (size_t i = 1; i < points.size(); ++i)
  {
    auto const & from = points[i - 1];
    auto const & to = points[i];
    double segmentStart = from.m_time;
    while (to.m_distance >= mark && to.m_distance > from.m_distance)
    {
      double const t =
          from.m_time + (to.m_time - from.m_time) * (mark - from.m_distance) / (to.m_distance - from.m_distance);
      if (from.m_heartRate)
      {
        beats += *from.m_heartRate * (t - segmentStart);
        beatsTime += t - segmentStart;
      }
      segmentStart = t;
      close(t, mark);
      mark += unitMeters;
    }
    if (from.m_heartRate)
    {
      beats += *from.m_heartRate * (to.m_time - segmentStart);
      beatsTime += to.m_time - segmentStart;
    }
  }
  // The rest: a split of its own unless it is a few steps, which go to the last split; the splits add up to the way
  // (watchos F10).
  double const rest = points.back().m_distance - startDistance;
  if (rest > unitMeters * 0.05 || (splits.empty() && rest > 0))
  {
    close(points.back().m_time, points.back().m_distance);
  }
  else if (rest > 0)
  {
    auto & last = splits.back();
    // The heart rate over the last split's time and the rest's, by their times.
    if (beatsTime > 0)
    {
      double const lastBeats = last.m_averageHeartRate.value_or(0) * last.m_seconds;
      double const lastTime = last.m_averageHeartRate ? last.m_seconds : 0;
      last.m_averageHeartRate = (lastBeats + beats) / (lastTime + beatsTime);
    }
    last.m_meters += rest;
    last.m_seconds += points.back().m_time - startTime;
  }
  return splits;
}

std::optional<size_t> GetFastestSplit(std::vector<Split> const & splits, double unitMeters)
{
  std::optional<size_t> fastest;
  size_t whole = 0;
  for (size_t i = 0; i < splits.size(); ++i)
  {
    if (splits[i].m_meters < unitMeters * 0.999 || splits[i].m_seconds <= 0)
      continue;
    ++whole;
    if (!fastest || splits[i].m_seconds < splits[*fastest].m_seconds)
      fastest = i;
  }
  return whole > 1 ? fastest : std::nullopt;
}

double GetMaxSpeed(std::vector<WorkoutPoint> const & points, double windowSeconds)
{
  double maxSpeed = 0;
  size_t from = 0;
  for (size_t i = 1; i < points.size(); ++i)
  {
    while (from < i && points[i].m_time - points[from].m_time > windowSeconds)
      ++from;
    // A window of the full length only: shorter ones at the start are single noisy steps.
    size_t const start = from > 0 ? from - 1 : 0;
    double const time = points[i].m_time - points[start].m_time;
    if (time < windowSeconds)
      continue;
    maxSpeed = std::max(maxSpeed, (points[i].m_distance - points[start].m_distance) / time);
  }
  return maxSpeed;
}
}  // namespace wearable::workout_analysis

namespace wearable
{
RouteComposition GetWayComposition(std::vector<std::vector<m2::PointD>> const & stretches,
                                   DataSource const & dataSource)
{
  RouteComposition composition;
  for (auto const & stretch : stretches)
  {
    double length = 0;
    for (size_t i = 1; i < stretch.size(); ++i)
      length += mercator::DistanceOnEarth(stretch[i - 1], stretch[i]);
    auto const part = GetTrackComposition(stretch, dataSource);
    double const total = part.GetTotalMeters();
    if (total <= 0)
      continue;
    // The roads' own lengths between the positions' places differ from the way between them: the way counts.
    double const scale = length / total;
    for (size_t i = 0; i < part.m_surfaceMeters.size(); ++i)
      composition.m_surfaceMeters[i] += part.m_surfaceMeters[i] * scale;
    for (size_t i = 0; i < part.m_wayMeters.size(); ++i)
      composition.m_wayMeters[i] += part.m_wayMeters[i] * scale;
  }
  return composition;
}
}  // namespace wearable
