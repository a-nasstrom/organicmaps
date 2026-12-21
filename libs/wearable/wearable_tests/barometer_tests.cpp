#include "testing/testing.hpp"

#include "wearable/barometer.hpp"

#include "base/logging.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <random>

namespace barometer_tests
{
using wearable::Barometer;

// The ICAO standard atmosphere: the pressure at a height, Pa, with the sea's pressure p0 and the air `warmer` than the
// standard's by kelvins (its lapse rate kept).
double Pascals(double height, double p0 = 101'325, double warmer = 0)
{
  double constexpr kExponent = 9.80665 / (287.05 * Barometer::kLapseKelvinPerMeter);
  double const t0 = Barometer::kSeaLevelKelvin + warmer;
  return p0 * std::pow(1 - Barometer::kLapseKelvinPerMeter * height / t0, kExponent);
}

// An outing each second: the true height and whether the user moves; pressure with the sensor's noise, a reference
// each 4 s from the terrain with its own error (smooth and in steps of its grid, rounded to the meter as journaled).
struct Outing
{
  std::function<double(double t)> m_height;
  std::function<bool(double t)> m_moves = [](double) { return true; };
  // The sea's pressure over time: the weather.
  std::function<double(double t)> m_seaPascals = [](double) { return 101'325.0; };
  double m_warmer = 0;
  std::optional<double> m_celsius;
  double m_noisePascals = 3;
  bool m_terrain = true;
  // The GPS's height and its error, when there is no terrain.
  bool m_gps = false;
  double m_seconds = 3600;
};

struct Result
{
  double m_ascent = 0;
  double m_descent = 0;
  // Of the shown height against the true one, after the first minute.
  double m_maxError = 0;
  double m_lastError = 0;
  // The shown height's largest change in a second while standing.
  double m_maxStandingStep = 0;
  bool m_hasAltitude = false;
};

// Of the terrain where the user has walked so long: a smooth error of 4 m over a kilometer and steps of 3 m as the walk
// crosses the grid's cells each 90 s.
double TerrainError(double walked)
{
  return 4 * std::sin(walked / 170) + 3 * (static_cast<int>(walked / 90) % 2);
}

Result Run(Outing const & outing)
{
  Barometer barometer;
  std::mt19937 random(7);
  std::normal_distribution<double> noise(0, outing.m_noisePascals);
  Result result;
  std::optional<double> previous;
  // Seconds walked: the terrain's error is the place's.
  double place = 0;
  for (double t = 0; t <= outing.m_seconds; t += 1)
  {
    if (outing.m_moves(t))
      place += 1;
    double const height = outing.m_height(t);
    double const pascals = Pascals(height, outing.m_seaPascals(t), outing.m_warmer) + noise(random);
    barometer.AddPressure(t, pascals, outing.m_celsius, outing.m_moves(t));
    if (static_cast<int>(t) % 4 == 0)
    {
      if (outing.m_terrain)
        barometer.AddReference(t, std::round(height + TerrainError(place)), 5, {}, {});
      else if (outing.m_gps)
        barometer.AddReference(t, {}, 5, height + 6 * std::sin(t / 200) + 3 * std::sin(t / 7), 8);
    }
    auto const altitude = barometer.GetAltitude();
    if (!altitude)
      continue;
    result.m_hasAltitude = true;
    double const error = std::abs(*altitude - height);
    if (t >= 60)
      result.m_maxError = std::max(result.m_maxError, error);
    result.m_lastError = error;
    if (previous && !outing.m_moves(t))
      result.m_maxStandingStep = std::max(result.m_maxStandingStep, std::abs(*altitude - *previous));
    previous = altitude;
  }
  if (auto const climbs = barometer.GetClimbs())
  {
    result.m_ascent = climbs->m_ascent;
    result.m_descent = climbs->m_descent;
  }
  LOG(LINFO, ("ascent", result.m_ascent, "descent", result.m_descent, "max error", result.m_maxError, "last error",
              result.m_lastError, "standing step", result.m_maxStandingStep));
  return result;
}

// A flat walk of an hour: the sensor's noise and the terrain's errors add no climb.
UNIT_TEST(Barometer_FlatWalkAddsNoClimb)
{
  Outing outing;
  outing.m_height = [](double) { return 450.0; };
  // A noisy sensor: 6 Pa, half a meter.
  outing.m_noisePascals = 6;
  auto const r = Run(outing);
  TEST_LESS_OR_EQUAL(r.m_ascent, 2, ());
  TEST_LESS_OR_EQUAL(r.m_descent, 2, ());
  TEST_LESS(r.m_maxError, 4, ());
}

// Up 600 m in an hour and down again: the climb and the descent within 1%, the height within the terrain's error.
UNIT_TEST(Barometer_SteadyClimbAndDescent)
{
  Outing outing;
  outing.m_seconds = 7200;
  outing.m_height = [](double t) { return 800 + 600 * (t <= 3600 ? t / 3600 : (7200 - t) / 3600); };
  auto const r = Run(outing);
  TEST_LESS(std::abs(r.m_ascent - 600), 6, ());
  TEST_LESS(std::abs(r.m_descent - 600), 6, ());
  TEST_LESS(r.m_maxError, 8, ());
  TEST_LESS(r.m_lastError, 5, ());
}

// A front while standing: 2 hPa less in an hour is 17 m on the barometer; no climb, and the height held by the
// terrain: the terrain's height there (its error 5.6 m) within the offset's lag (8.5 m).
UNIT_TEST(Barometer_WeatherFrontWhileStanding)
{
  Outing outing;
  outing.m_height = [](double) { return 620.0; };
  outing.m_moves = [](double t) { return t < 120; };
  outing.m_seaPascals = [](double t) { return 101'325 - 200 * std::clamp((t - 120) / 3600, 0.0, 1.0); };
  outing.m_seconds = 3720;
  // Without the sensor's noise: the height's steps a second are the offset's alone.
  outing.m_noisePascals = 0;
  auto const r = Run(outing);
  TEST_EQUAL(r.m_ascent, 0, ());
  TEST_EQUAL(r.m_descent, 0, ());
  TEST_LESS(r.m_maxError, 5.6 + 8.5, ());
  TEST_LESS(r.m_maxStandingStep, 0.05, ());
}

// The same front while walking on the flat: the offset takes the drift off the climb after its lag.
UNIT_TEST(Barometer_WeatherFrontWhileWalking)
{
  Outing outing;
  outing.m_height = [](double) { return 620.0; };
  outing.m_seaPascals = [](double t) { return 101'325 - 200 * std::min(t / 3600, 1.0); };
  outing.m_seconds = 5400;
  auto const r = Run(outing);
  // Without the terrain's correction it would be 17 m.
  TEST_LESS(r.m_ascent, 10, ());
  TEST_LESS(r.m_descent, 5, ());
  TEST_LESS(r.m_maxError, 10, ());
  TEST_LESS(r.m_lastError, 5, ());
}

// A cable car: 600 m in 5 min. The height follows within the median's lag, the climb is all of it, the offset stays.
UNIT_TEST(Barometer_CableCar)
{
  Outing outing;
  outing.m_seconds = 1200;
  outing.m_height = [](double t) { return 1000 + 600 * std::clamp((t - 300) / 300, 0.0, 1.0); };
  Barometer barometer;
  for (double t = 0; t <= outing.m_seconds; t += 1)
  {
    double const height = outing.m_height(t);
    barometer.AddPressure(t, Pascals(height), {}, true /* counts */);
    if (static_cast<int>(t) % 4 == 0)
      barometer.AddReference(t, std::round(height + TerrainError(t)), 5, {}, {});
    // 2 m/s up: the median of 5 lags 2 s, 4 m.
    if (t > 60)
      TEST_LESS(std::abs(*barometer.GetAltitude() - height), 4 + 2 * 2 + 0.5, (t));
  }
  TEST_LESS(std::abs(barometer.GetClimbs()->m_ascent - 600), 6, ());
  TEST_LESS(std::abs(*barometer.GetAltitude() - 1600), 5, ());
}

// The air 15 K warmer than the standard's and not measured: the change reads 5% short; measured, right.
UNIT_TEST(Barometer_Temperature)
{
  Outing outing;
  outing.m_terrain = false;
  outing.m_noisePascals = 0;
  outing.m_warmer = 15;
  outing.m_height = [](double t) { return 1000 * t / 3600; };
  auto const unmeasured = Run(outing);
  TEST_LESS(std::abs(unmeasured.m_ascent - 1000 * 288.15 / (288.15 + 15)), 10, (unmeasured.m_ascent));
  // The measured air at each height: the standard's, 15 K warmer.
  Barometer barometer;
  for (double t = 0; t <= 3600; t += 1)
  {
    double const height = outing.m_height(t);
    double const celsius = 15 + 15 - Barometer::kLapseKelvinPerMeter * height;
    barometer.AddPressure(t, Pascals(height, 101'325, 15), celsius, true /* counts */);
  }
  TEST_LESS(std::abs(barometer.GetClimbs()->m_ascent - 1000), 3, ());
}

// Without the terrain nor the GPS: no height, the climb still right.
UNIT_TEST(Barometer_RelativeOnly)
{
  Outing outing;
  outing.m_terrain = false;
  outing.m_height = [](double t) { return 300 + 200 * std::min(t / 1800, 1.0); };
  auto const r = Run(outing);
  TEST(!r.m_hasAltitude, ());
  TEST_LESS(std::abs(r.m_ascent - 200), 3, ());
}

// Without the terrain: the GPS's height with its error of minutes, smoothed by the offset.
UNIT_TEST(Barometer_GpsFallback)
{
  Outing outing;
  outing.m_terrain = false;
  outing.m_gps = true;
  outing.m_height = [](double t) { return 300 + 200 * std::min(t / 1800, 1.0); };
  auto const r = Run(outing);
  TEST(r.m_hasAltitude, ());
  TEST_LESS(r.m_maxError, 9, ());
  TEST_LESS(std::abs(r.m_ascent - 200), 4, ());
}

// The terrain under the user wins over the GPS for kTerrainHoldSeconds; a reference far off the position counts not.
UNIT_TEST(Barometer_References)
{
  Barometer barometer;
  barometer.AddReference(0, 500, 5, {}, {});
  TEST(!barometer.GetAltitude(), ("No pressure yet"));
  barometer.AddPressure(0, Pascals(500), {}, true);
  TEST(!barometer.GetAltitude(), ());
  TEST(barometer.GetClimbHeight(), ());
  barometer.AddReference(1, 500, 5, 560, 5);
  TEST_ALMOST_EQUAL_ABS(*barometer.GetAltitude(), 500.0, 1e-9, ());
  // The start's median: the GPS's 560 once is not taken while the terrain is under the user.
  barometer.AddReference(2, {}, 5, 560, 5);
  barometer.AddReference(3, 640, 50 /* horizontalAccuracy */, {}, {});
  TEST_ALMOST_EQUAL_ABS(*barometer.GetAltitude(), 500.0, 1e-9, ());
  // A median of the start: 500, 510, 520.
  barometer.AddReference(4, 510, 5, {}, {});
  barometer.AddReference(5, 520, 5, {}, {});
  TEST_ALMOST_EQUAL_ABS(*barometer.GetAltitude(), 510.0, 1e-9, ());
}

// The pressure stops for longer than kStaleSeconds: the change across the gap is in the height, not in the climb.
UNIT_TEST(Barometer_Gap)
{
  Barometer barometer;
  for (double t = 0; t <= 10; t += 1)
    barometer.AddPressure(t, Pascals(100), {}, true);
  TEST(barometer.IsLive(10 + Barometer::kStaleSeconds), ());
  TEST(!barometer.IsLive(11 + Barometer::kStaleSeconds), ());
  for (double t = 200; t <= 210; t += 1)
    barometer.AddPressure(t, Pascals(160), {}, true);
  TEST_LESS(std::abs(*barometer.GetClimbHeight() - 60), 0.5, ());
  TEST_EQUAL(barometer.GetClimbs()->m_ascent, 0, ());
}
}  // namespace barometer_tests
