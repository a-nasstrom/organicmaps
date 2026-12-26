#pragma once

#include "wearable/look.hpp"

#include "wearable/position_quality.hpp"
#include "wearable/workout_route.hpp"

#include <optional>
#include <string>

namespace wearable
{
// The user's position on the watch maps (docs/WEARABLES_FEATURES.md, "Compass button and map orientation"), one family
// of two marks in every view, of the look's m_position with an edge of its m_positionRim (the user's choice,
// 2026-12-23). On an outing the arrow where the user goes, moving or standing; looking at the map without one, the dot
// and the arrow's tip beside it, where the watch looks. No direction known: the dot alone; on an outing only until the
// first one of any kind (PositionMarker::Aim). The position lost, the mark dimmed.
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

// What to draw, around the position, in points: the dot, then the arrow over it, each with the edge outside its fill.
// The arrow of the size 1 pointing up: (0, -1), (0.75, 0.8), (0, 0.35), (-0.75, 0.8).
struct PositionMark
{
  // 0 for no dot.
  double m_dotRadius = 0;
  // 0 for no arrow.
  double m_arrowSize = 0;
  // From the position to the arrow's middle, along its angle: the tip stands off the dot.
  double m_arrowOffset = 0;
  // Where the arrow points, in [0, 360); negative without one.
  double m_angle = -1;
  double m_edge = 0;
  // The circle of the accuracy: always under the dot, under the arrow only of a poor one.
  bool m_hasAccuracy = true;
};

// The radius the circle of the accuracy is drawn with, the screen's sides in the same units. A larger one is cut to it:
// its edge would be off the screen, and a map all tinted tells nothing.
double GetAccuracyRadius(double radius, double width, double height);

// Which mark is shown, and its glide to the latest one: as an outing begins, the tip at the dot grows into the arrow.
class PositionMarker
{
public:
  // An outing: a route followed (the approach and the way back too) or a recording, moving, standing or paused. The
  // way's course (PositionHeading::GetWayCourse), the compass's heading and the last way known at all
  // (PositionHeading::GetLastWay), each negative when not known. The course is dropped soon after a stop: the outing's
  // last one is kept, and only its own (PositionHeading::SetOuting). Before its first one the arrow points where the
  // watch looks; so also once the course is dropped on a map turned with the user (isMapTurned), which goes by the
  // compass then (TurnMap): the arrow looks up on it always. Without a compass either, the last way: an outing has no
  // dot once any direction is known (the owner's rule, 2026-12-23).
  void Aim(bool isOuting, double wayCourse, double heading, double lastWay, bool isMapTurned);
  // The latest fix's accuracy in meters, not positive when not known; also of the fixes the distance filter
  // keeps from everything else (PowerPlan::m_followsAccuracy), so that the circle is right while the user stands. One
  // older than the last is not taken. Whether the circle changed enough to be drawn anew.
  bool SetAccuracy(double meters, double seconds);
  double GetAccuracyMeters() const { return m_accuracyMeters; }
  // One step of the glide; infinite seconds: at once.
  void Step(double seconds);
  // The latest mark is shown: no more steps are needed.
  bool IsSettled() const;
  PositionMark Get(View view) const;

private:
  bool IsArrow() const { return m_isOuting && m_target >= 0; }

  bool m_isOuting = false;
  double m_outingCourse = -1;
  double m_target = -1;
  double m_angle = -1;
  // From the dot, 0, to the arrow, 1.
  double m_growth = 0;
  // 0 when not known.
  double m_accuracyMeters = 0;
  double m_accuracySeconds = -1;
  bool m_isAccuracyPoor = false;
};
}  // namespace wearable
