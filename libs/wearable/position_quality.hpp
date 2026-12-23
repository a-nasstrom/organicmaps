#pragma once

#include "wearable/workout_events.hpp"

#include "routing/vehicle_mask.hpp"

#include "geometry/point2d.hpp"

#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace wearable
{
// What the positions tell of the user now, from their times, speeds and the way counted with them only, so that a
// workout replayed from its journal tells the same (docs/wearables_review/11_opus_specs.md §2):
// - the current speed (V-12): the GPS's Doppler speed smoothed by time, v += (1 - exp(-dt / tau)) * (v_fix - v),
//   tau 5 s on foot and 3 s on wheels, when its accuracy is known and within 1 m/s; otherwise the way of the last
//   half minute, or since the last pause or dropped gap, as its time or its way is no part of the workout: none for the
//   first 10 s after one, nor while stopped. None once no position came for max(3 s, 2 * filter / v): the next one was
//   due;
// - the speed of a stop (V-05, V-10): the Doppler speed, or the way of the last 20 s, never the step between two
//   positions, which is the GPS's jitter standing;
// - stopped and moving again (workout_events::AutoPause), whether the workout pauses by it or not;
// - the position lost (V-17): none for twice the time that makes a stop of the silence (GetSilentSeconds), at
//   least 30 s (60 s when the motion tells it, with a filter: its "still" comes late), while the user is probably still
//   moving: the motion coprocessor says moving; without motion data, the last position had a trusted Doppler speed of a
//   vehicle or a fast bike. Otherwise the silence is a stop: with the distance filter a user standing gets no positions
//   either. Without a filter (the maximum GPS) positions come standing too: there any such silence is a loss, at a
//   stop as well. With one, never after a stop told by slow positions, until one moves it again. Never while the app
//   rests the precise GPS itself: the wait counts from the end of the rest.
// Times are a workout's seconds.
class PositionQuality
{
public:
  PositionQuality(routing::VehicleType vehicle, double distanceFilterMeters);

  // The GPS's speed when its accuracy is known and within 1 m/s; none otherwise.
  static std::optional<double> GetTrustedSpeed(std::optional<double> speed, std::optional<double> speedAccuracy);

  void SetPlan(double distanceFilterMeters, bool isResting, double seconds);
  // The motion coprocessor: the user is still, or walks, runs, rides or drives; none when not known (no sensor, no
  // access, its updates stopped).
  void SetMotion(std::optional<bool> isStill) { m_isStill = isStill; }
  // A position in mercator at the time with its accuracy (negative when unknown), the GPS's speed and its accuracy
  // when it has them, and the way counted so far with it: a stop or moving off when it tells one.
  workout_events::AutoPause::Result OnFix(m2::PointD const & point, double seconds, double accuracy,
                                          std::optional<double> speed, std::optional<double> speedAccuracy,
                                          double wayMeters);
  // The time now without a position: a stop by the silence when it is due.
  workout_events::AutoPause::Result Tick(double seconds);
  // Going on after the user's pause: a new speed and stop, the wait for a position counted from here.
  void Restart(double seconds);
  // As Restart, the user last seen at the point: no position from there is a stop too.
  void RestartFrom(m2::PointD const & point, double accuracy, double seconds);
  // The time or the way before the next position is no part of the current speed: a pause, a gap of the GPS dropped.
  void RestartSpeed() { m_speedSince.reset(); }
  // The way so far was partly a vehicle's and is counted up to here only: the way speed goes on from it.
  void TakeBackWay(double wayMeters);

  // When Tick tells a stop by the silence; none when stopped or before the first position.
  std::optional<double> GetSilentDeadline() const { return m_stop.GetSilentDeadline(); }
  bool IsStopped() const { return m_stop.IsPaused(); }
  // Moved since the start or the last stop, not stopped since (by the silence due either) and not lost.
  bool IsMoving(double seconds) const;

  // m/s at the time; none when not known.
  std::optional<double> GetCurrentSpeed(double seconds, double wayMeters) const;
  // At the last position, for a stop and moving off; negative when not known.
  double GetMotionSpeed() const { return m_motionSpeed; }
  // The GPS's own speed of the last position when it is trusted; negative otherwise.
  double GetTrustedDoppler() const { return m_lastFixHasDoppler ? m_lastDoppler : -1; }
  bool IsLost(double seconds) const;
  double GetLostSeconds() const;
  // The next time, after `seconds`, when the current speed goes or the position is lost without a new position.
  std::optional<double> GetNextChange(double seconds) const;

private:
  // m/s along the way over the window up to the time, from the way at its start, interpolated.
  std::optional<double> GetWaySpeed(double seconds, double windowSeconds, double wayMeters) const;
  // The way's speed for the stop; -1 for not known.
  double GetMotionWaySpeed(double seconds, double wayMeters) const;
  std::optional<double> GetStaleAt() const;

  bool const m_bicycle;
  double const m_tau;
  workout_events::AutoPause m_stop;
  // Moved faster than a stop since the start or the last stop.
  bool m_hasMoved = false;
  // Stopped by slow positions, not by the silence.
  bool m_isSlowStop = false;
  std::optional<bool> m_isStill;
  double m_distanceFilterMeters;
  bool m_isResting = false;
  // The last position, or the start, the user's resume or the end of a rest when later.
  std::optional<double> m_lastFixSeconds;
  double m_armedAt = 0;
  // The way before is no part of the speed that tells a stop.
  double m_restartedAt = std::numeric_limits<double>::lowest();
  // The current speed by the way is of the way since this position; none before the next one.
  std::optional<double> m_speedSince = std::numeric_limits<double>::lowest();
  std::optional<double> m_dopplerSpeed;
  double m_dopplerSeconds = 0;
  bool m_lastFixHasDoppler = false;
  double m_lastDoppler = -1;
  double m_motionSpeed = -1;
  // (seconds, meters) of the last half minute and one before it.
  std::vector<std::pair<double, double>> m_way;
};
}  // namespace wearable
