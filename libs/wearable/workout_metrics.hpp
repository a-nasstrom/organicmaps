#pragma once

#include "wearable/workout_analysis.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace wearable
{
// What the pages of a workout show, as the Workout app's metrics and the sports watches' data fields.
enum class Metric : uint8_t
{
  ElapsedTime,
  Distance,
  CurrentPace,
  AveragePace,
  CurrentSpeed,
  AverageSpeed,
  HeartRate,
  HeartRateZone,
  Ascent,
  Altitude,
  Energy,
  Steps,
  RemainingDistance,
  RemainingTime,
  Arrival,
  ClockTime,
  // Time to the sunset where the user is (daylight::GetSecondsToSunset).
  TimeToSunset,
  // The climb left on the route: of the side panel, no field of the pages yet.
  RemainingAscent,
  Count
};

std::string DebugPrint(Metric metric);

// The kinds of workout, a walk or a ride (the owner, 2026-12-21: no other): the pages and the Health kind follow it
// (workout_session::GetKind). Kept as numbers in journals: 1 was the hike, retired and never reused; a journal
// written with it reads as a walk.
enum class WorkoutKind : uint8_t
{
  Walk = 0,
  Ride = 2,
  Count
};

std::string DebugPrint(WorkoutKind kind);

using MetricPage = std::vector<Metric>;
using MetricPages = std::vector<MetricPage>;

namespace workout_metrics
{
// As the Workout app's metrics: four to a page, the first the largest; two in large type.
size_t constexpr kFieldsPerPage = 4;
size_t constexpr kLargeFieldsPerPage = 2;
// Without the GPS's speed, the current speed is the way over this last stretch of time (our choice).
double constexpr kCurrentWindowSeconds = 30;

// The pages a kind of workout starts with; navigating, the way ahead first (the distance left, the arrival).
MetricPages GetDefaultPages(WorkoutKind kind, bool navigating);
// Whether the metric tells something for the kind: pace on foot, speed on wheels, the route's only while
// navigating, steps on foot.
bool IsAvailable(Metric metric, WorkoutKind kind, bool navigating);
// What a field may become, in the catalog's order.
std::vector<Metric> GetChoices(WorkoutKind kind, bool navigating);
// The same fields, fewer to a page.
MetricPages ToLargeType(MetricPages const & pages);
// The pages the user set, kept as text ("0,1,2,3;8,9"); none for broken text or a metric not available.
std::string ToString(MetricPages const & pages);
std::optional<MetricPages> FromString(std::string const & text, WorkoutKind kind, bool navigating);

// Slower than this the pace is not shown: minutes per kilometer grow without bound (V-12).
double constexpr kMinPaceSpeed = 0.3;

// The zone of the heart rate, 1 to 5 (workout_analysis::kZoneBounds); none below the first.
std::optional<size_t> GetZone(double heartRate, double maxHeartRate);

struct Climbs
{
  double m_ascent = 0;
  double m_descent = 0;
};

// The climbing and descending of the heights as they come, changes under the dead band being noise, as the phone
// counts them: 5 m (workout_analysis::kClimbThreshold) for heights of the GPS or the map.
class ClimbCounter
{
public:
  explicit ClimbCounter(double deadBand = workout_analysis::kClimbThreshold) : m_deadBand(deadBand) {}

  void Add(double altitude);
  // A height that does not count: the next change is from it (standing, the weather moves the barometer's).
  void Rebase(double altitude);
  // Where the counting stands at a height: gone back to when what came since carried the user (a lift in a pause, a
  // vehicle), the climb begun before it kept.
  struct Mark
  {
    Climbs m_climbs;
    // Of the height over the reference.
    double m_above = 0;
  };
  Mark GetMark(std::optional<double> altitude) const;
  void GoBack(Mark const & mark, std::optional<double> altitude);
  // The height the next change is counted from; none before the first.
  std::optional<double> GetReference() const { return m_reference; }
  // None without two heights.
  std::optional<Climbs> Get() const;

private:
  double m_deadBand;
  std::optional<double> m_reference;
  size_t m_count = 0;
  Climbs m_climbs;
};

std::optional<Climbs> GetClimbs(std::vector<WorkoutPoint> const & points,
                                double deadBand = workout_analysis::kClimbThreshold);
}  // namespace workout_metrics
}  // namespace wearable
