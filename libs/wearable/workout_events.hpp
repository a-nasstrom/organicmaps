#pragma once

#include "geometry/point2d.hpp"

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

// Stopped and moving again: a workout's time stops while the user stands, as Apple's and Garmin's auto-pause.
// Our choices: on foot slower than 0.5 m/s for 8 s, by bicycle slower than 1.5 m/s for 4 s (a traffic light);
// moving again faster than twice that for 2 positions in a row, or 15 m (or 1.5 times the accuracy, up to 50 m)
// away from where it stopped, so that the drift of the GPS standing does not resume it. The watches' GPS gives no
// position while the user stands (a distance filter of 5 m, then 20 m): no position for 15 s on foot, 10 s by
// bicycle, is a stop as well.
class AutoPause
{
public:
  enum class Event : uint8_t
  {
    None,
    Paused,
    Resumed,
  };

  explicit AutoPause(bool bicycle);

  // A position in mercator at a time; speed in m/s, negative when unknown; accuracy in meters.
  Event Update(m2::PointD const & point, double timestampSeconds, double speedMps, double accuracyMeters);
  // The time now without a new position: a stop when there has been none for a while.
  Event Tick(double nowSeconds);
  bool IsPaused() const { return m_paused; }

private:
  double const m_stopSpeed;
  double const m_stopSeconds;
  double const m_silentSeconds;
  bool m_paused = false;
  std::optional<double> m_slowSince;
  std::optional<m2::PointD> m_lastPoint;
  std::optional<double> m_lastTime;
  m2::PointD m_anchor;
  int m_fastInARow = 0;
};

std::string DebugPrint(AutoPause::Event event);

// Laps of a distance (a kilometer or a mile, as the splits) and by hand: each with its number, length and
// moving time.
struct Lap
{
  int m_number = 0;
  double m_meters = 0;
  double m_seconds = 0;
};

class Laps
{
public:
  explicit Laps(double unitMeters) : m_unitMeters(unitMeters) {}

  // The distance and the moving time so far: a lap when a unit is passed.
  std::optional<Lap> Update(double meters, double seconds);
  // A lap by hand, ending here; the next unit counts from it.
  Lap Mark(double meters, double seconds);
  int GetCount() const { return m_count; }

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
