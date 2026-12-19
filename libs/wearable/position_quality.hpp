#pragma once

#include "routing/vehicle_mask.hpp"

#include <optional>
#include <utility>
#include <vector>

namespace wearable
{
// What the positions tell of the user now, from their times, speeds and the way counted with them only, so that a
// workout replayed from its journal tells the same (docs/wearables_review/11_opus_specs.md §2):
// - the current speed (V-12): the GPS's Doppler speed smoothed by time, v += (1 - exp(-dt / tau)) * (v_fix - v),
//   tau 5 s on foot and 3 s on wheels, when its accuracy is known and within 1 m/s; otherwise the way of the last
//   half minute. None once no position came for max(3 s, 2 * filter / v): the next one was due;
// - the speed of a stop (V-05, V-10): the Doppler speed, or the way of the last 20 s, never the step between two
//   positions, which is the GPS's jitter standing;
// - the position lost (V-17): none for twice the time that makes a stop of the silence (GetSilentSeconds), at
//   least 30 s: with the distance filter a user standing gets no positions either, and is told a stop first. Never
//   while the app rests the precise GPS itself (the user stands still): the wait counts from the end of the rest.
// Times are a workout's seconds.
class PositionQuality
{
public:
  PositionQuality(routing::VehicleType vehicle, double distanceFilterMeters);

  void SetPlan(double distanceFilterMeters, bool isResting, double seconds);
  // A position at the time with the GPS's speed and its accuracy, when it has them; the way counted so far with it.
  void OnFix(double seconds, std::optional<double> speed, std::optional<double> speedAccuracy, double wayMeters);
  // Going on after the user's pause: a new speed, the wait for a position counted from here.
  void Restart(double seconds);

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
  std::optional<double> GetStaleAt() const;

  bool const m_bicycle;
  double const m_tau;
  double m_distanceFilterMeters;
  bool m_isResting = false;
  // The last position, or the start, the user's resume or the end of a rest when later.
  std::optional<double> m_lastFixSeconds;
  double m_armedAt = 0;
  std::optional<double> m_dopplerSpeed;
  double m_dopplerSeconds = 0;
  bool m_lastFixHasDoppler = false;
  double m_lastDoppler = -1;
  double m_motionSpeed = -1;
  // (seconds, meters) of the last half minute and one before it.
  std::vector<std::pair<double, double>> m_way;
};
}  // namespace wearable
