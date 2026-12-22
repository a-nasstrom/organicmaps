#pragma once

#include "wearable/route_composition.hpp"

#include "geometry/point2d.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

class DataSource;

namespace wearable
{
// A point of a workout recorded every few seconds.
struct WorkoutPoint
{
  double m_time = 0;      // seconds since the start
  double m_distance = 0;  // meters since the start
  std::optional<double> m_altitude;
  std::optional<double> m_heartRate;  // beats per minute

  bool operator==(WorkoutPoint const &) const = default;
};

std::string DebugPrint(WorkoutPoint const & point);

// What a workout's summary tells beyond its totals, as the fitness apps sum it up after a walk or a ride.
namespace workout_analysis
{
// Five zones by the share of the maximum heart rate: 50–60, 60–70, 70–80, 80–90 and 90–100 %, as Sally
// Edwards' Heart Zone Training (1993) defines them and Polar and Garmin use them.
size_t constexpr kZonesCount = 5;
std::array<double, kZonesCount + 1> constexpr kZoneBounds = {0.5, 0.6, 0.7, 0.8, 0.9, 1.0};

// The age-predicted maximum heart rate of Tanaka, Monahan and Seals (2001): 208 − 0.7 × age.
double GetMaxHeartRate(double ageYears);

// Seconds spent in each zone, from the heart rate at the start of each interval between the points; below
// the first zone is not counted, above the maximum is the last zone.
std::array<double, kZonesCount> GetZoneSeconds(std::vector<WorkoutPoint> const & points, double maxHeartRate);

struct Terrain
{
  // Meters of the way going up and going down, by the heights' changes beyond the noise (kClimbThreshold);
  // the rest is flat.
  double m_uphillMeters = 0;
  double m_downhillMeters = 0;
  std::optional<double> m_minAltitude;
  std::optional<double> m_maxAltitude;
};

// Height changes under this are noise, as the phone counts the climbing.
double constexpr kClimbThreshold = 5;
// A way gentler than this between two changes beyond the noise is flat (our choice: a road's drainage slope).
double constexpr kFlatGrade = 0.02;

Terrain GetTerrain(std::vector<WorkoutPoint> const & points);

struct Split
{
  double m_meters = 0;
  double m_seconds = 0;
  // Over the split's time, when the heart rate was measured.
  std::optional<double> m_averageHeartRate;
};

// The time of each whole unit (a kilometer or a mile) and of the rest; a rest of a few steps goes to the last split, so
// that the splits add up to the way.
std::vector<Split> GetSplits(std::vector<WorkoutPoint> const & points, double unitMeters);
// The fastest whole split, as the fitness apps mark it; none without two whole splits.
std::optional<size_t> GetFastestSplit(std::vector<Split> const & splits, double unitMeters);

// The fastest speed over any half minute, meters per second: single GPS steps are noisy.
double GetMaxSpeed(std::vector<WorkoutPoint> const & points, double windowSeconds = 30);
}  // namespace workout_analysis
// The surfaces and kinds of ways of a workout's counted way, from its track broken into stretches where the way was not
// counted (TrackPoint::m_startsStretch): each stretch matched to the roads and scaled to its own length, so that they
// add up to the distance (run report W3). Mercator points.
RouteComposition GetWayComposition(std::vector<std::vector<m2::PointD>> const & stretches,
                                   DataSource const & dataSource);
}  // namespace wearable
