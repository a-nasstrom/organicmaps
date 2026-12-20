#pragma once

#include "wearable/position_quality.hpp"
#include "wearable/workout_route.hpp"

#include <optional>

namespace wearable
{
// The user's position on the watch maps (docs/WEARABLES_PLAN.md, step 19), as Google Maps shows it. Off navigation,
// standing or moving, the dot in its white rim and the beam where the watch looks, from the compass only.
// Navigating while moving, the phone's arrow where the user goes in place of the dot, from the GPS course; stopped,
// the dot again: the two modes look apart at a glance (the user's choice, 2026-12-19). The position lost, the dot
// dimmed and no arrow.
//
// Angles are in degrees clockwise from the north, negative when not known.

// Moving and lost for the mark by the same stop and the same lost GPS as a workout's auto-pause and "Waiting for GPS"
// (PositionQuality, review 2 P1-10): one stop speed per way of travel, one silence by the distance filter, the motion
// coprocessor. Fed the map's own positions, also without a workout (on the way to a route's start). Times in seconds
// of one monotonic clock.
class PositionTracker
{
public:
  explicit PositionTracker(bool bicycle = false);

  // By bicycle the stop is faster than on foot: told anew.
  void SetBicycle(bool bicycle);
  void SetPlan(double distanceFilterMeters, bool isResting, double seconds);
  // None once the motion's updates stop: a stale "moving" would make the next silent stop a loss.
  void SetMotion(std::optional<bool> isStill);
  // Accuracy in meters, negative when unknown; the GPS's speed and its accuracy when it has them.
  void OnFix(double lat, double lon, double seconds, double accuracy, std::optional<double> speed,
             std::optional<double> speedAccuracy);
  // The time now without a position: a stop by the silence when due.
  void Tick(double seconds);

  bool IsMoving(double seconds) const { return m_quality->IsMoving(seconds); }
  bool IsLost(double seconds) const { return m_quality->IsLost(seconds); }
  // When IsMoving or IsLost change next without a position, after the time; none when nothing changes.
  std::optional<double> GetNextChange(double seconds) const { return m_quality->GetNextChange(seconds); }

private:
  void Reset();

  bool m_bicycle;
  double m_distanceFilterMeters = 0;
  bool m_isResting = false;
  std::optional<bool> m_isStill;
  std::optional<WorkoutRouteFilter> m_route;
  std::optional<PositionQuality> m_quality;
};

// Whether the arrow of the way shows in place of the dot: only navigating and moving.
bool ShowsWayArrow(bool isMoving, bool isNavigating);

// Where the user goes: on the route along it, as the phone's arrow, so that the course's noise does not turn it; not
// when going across or against it (within a quarter turn). Negative without a course.
double GetWayCourse(double course, double routeCourse);
}  // namespace wearable
