#pragma once

#include "geometry/point2d.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>

namespace wearable
{
// What a workout notices on its own, as the sports watches do: a stop (auto-pause), a lap, a way back at its
// start; and how short a workout is not worth keeping.
namespace workout_events
{
// The plan's "about 400 m": a workout this short is offered to be discarded (our choice of the length, a lap
// of a track; the Workout app keeps every workout).
double constexpr kShortWorkoutMeters = 400;

// The speed below which the user stands: 0.5 m/s on foot, 1.5 m/s by bicycle.
double GetStopSpeed(bool bicycle);
// The GPS silent this long is a stop: 15 s on foot, 10 s by bicycle, longer when the distance filter makes positions
// rarer at the stop speed, max(base, 1.5 * filter / stop speed) (V-05).
double GetSilentSeconds(bool bicycle, double distanceFilterMeters);

// Stopped and moving again: a workout's time stops while the user stands, as Apple's and Garmin's auto-pause.
// Our choices: on foot slower than 0.5 m/s for 8 s, by bicycle slower than 1.5 m/s for 4 s (a traffic light);
// moving again by the GPS's own speed faster than twice that for 2 positions in a row, or by 2 positions in a row
// going away from where it stopped (the mean of the slow positions before the stop and of those since, weighted by
// their accuracy), both beyond 15 m, 1.5 times the accuracy (up to 50 m) and 1.5 times the distance filter: with a
// filter of 20 m the GPS gives only its jitter's outliers while the user stands, each some 20 m from the last one, so
// a single one must not resume it. The watches' GPS gives no position while the user stands (a distance filter of
// 5 m, then 20 m): no position for GetSilentSeconds is a stop as well.
class AutoPause
{
public:
  enum class Event : uint8_t
  {
    None,
    Paused,
    Resumed,
  };

  struct Result
  {
    Event m_event = Event::None;
    // When it happened, not when it was noticed: the start of the slow stretch, the last position before the
    // silence, the time the user left the stop by the way done since.
    double m_time = 0;
    // On a resume: meters from where it stopped, to be added to the way.
    double m_awayMeters = 0;
  };

  explicit AutoPause(bool bicycle, double distanceFilterMeters = 0);

  // A position in mercator at a time; accuracy in meters. The speed in m/s, negative when unknown: the GPS's own,
  // or the way of the last seconds, not the step from the last position, which is the GPS's jitter standing. The
  // GPS's own speed alone, when it is trusted, for moving off; negative otherwise.
  Result Update(m2::PointD const & point, double timestampSeconds, double speedMps, double dopplerMps,
                double accuracyMeters);
  // The time now without a new position: a stop when there has been none for a while.
  Result Tick(double nowSeconds);
  // Going on from here at the time without a position yet: the wait for one counts from then.
  void WaitFrom(m2::PointD const & point, double seconds, double accuracyMeters);
  // The power plan changed the GPS's distance filter: the wait for a position starts anew.
  void SetDistanceFilter(double meters, double nowSeconds);
  // When Tick would tell a stop; none while paused or before the first position.
  std::optional<double> GetSilentDeadline() const;
  bool IsPaused() const { return m_paused; }

private:
  Result Pause(double time);
  void ResetAnchor();
  void AddToAnchor(m2::PointD const & point, double accuracy);
  m2::PointD GetAnchor() const { return m_anchorSum / m_anchorWeight; }

  bool m_bicycle;
  double m_stopSpeed;
  double m_stopSeconds;
  double m_distanceFilterMeters;
  double m_silentSeconds;
  bool m_paused = false;
  std::optional<double> m_slowSince;
  std::optional<m2::PointD> m_lastPoint;
  double m_lastAccuracy = -1;
  std::optional<double> m_lastTime;
  // The wait for a position counts from here: the last position or the last change of the plan.
  double m_armedAt = 0;
  // The mean of the positions slow or paused, each weighted by 1 / accuracy^2.
  m2::PointD m_anchorSum;
  double m_anchorWeight = 0;
  int m_fastInARow = 0;
  // Paused: how far the last position went beyond the radius of the stop, none inside it; when the last one well
  // inside it came (in half the radius), the earliest the user left.
  std::optional<double> m_beyondMeters;
  double m_insideTime = 0;
};

std::string DebugPrint(AutoPause::Event event);

// Laps of a distance (a kilometer or a mile, as the splits) and by hand: each with its number, length and
// moving time.
struct Lap
{
  int m_number = 0;
  double m_meters = 0;
  double m_seconds = 0;

  bool operator==(Lap const &) const = default;
};

std::string DebugPrint(Lap const & lap);

class Laps
{
public:
  explicit Laps(double unitMeters) : m_unitMeters(unitMeters) {}

  // The distance and the moving time so far: a lap when a unit is passed.
  std::optional<Lap> Update(double meters, double seconds);
  // A lap by hand, ending here; the next unit counts from it.
  Lap Mark(double meters, double seconds);
  int GetCount() const { return m_count; }
  // The way and the moving time went back to these (a gap or a held stretch became a pause after a lap was taken in
  // it): the next lap counts from here, not later.
  void Rewind(double meters, double seconds)
  {
    m_startMeters = std::min(m_startMeters, meters);
    m_startSeconds = std::min(m_startSeconds, seconds);
  }

private:
  Lap Close(double meters, double seconds);

  double m_unitMeters;
  int m_count = 0;
  double m_startMeters = 0;
  double m_startSeconds = 0;
};

// Back at the start of a free workout, as the watches offer to end a loop there (our choices: after 300 m away
// from it and 5 min, within 30 m of it again); told once, and again only after going away once more.
class BackAtStart
{
public:
  static double constexpr kAwayMeters = 300;
  static double constexpr kMinSeconds = 5 * 60;
  static double constexpr kNearMeters = 30;

  explicit BackAtStart(m2::PointD const & start) : m_start(start) {}

  // A position in mercator at the seconds since the start: true when it is back at the start.
  bool Update(m2::PointD const & point, double seconds);

private:
  m2::PointD m_start;
  bool m_away = false;
};
}  // namespace workout_events
}  // namespace wearable
