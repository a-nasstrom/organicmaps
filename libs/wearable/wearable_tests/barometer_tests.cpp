#include "testing/testing.hpp"

#include "wearable/barometer.hpp"
#include "wearable/workout_session.hpp"

#include "base/logging.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include <unistd.h>
#include <functional>
#include <optional>
#include <random>

namespace barometer_tests
{
using wearable::Barometer;
using wearable::WorkoutSession;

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
    barometer.AddPressure(t, pascals, outing.m_celsius,
                          outing.m_moves(t) ? Barometer::Moves::ByUser : Barometer::Moves::Standing);
    if (static_cast<int>(t) % 4 == 0)
    {
      if (outing.m_terrain)
        barometer.AddTerrain(t, std::round(height + TerrainError(place)), 5);
      else if (outing.m_gps)
        barometer.AddGps(t, height + 6 * std::sin(t / 200) + 3 * std::sin(t / 7), 8);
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

// The same front while walking on the flat: the offset takes the drift off the shown height after its lag, but only the
// pressure's change is climbed (review 8 P1-2: an offset's correction never is), so the front's 17 m are, as on any
// barometric watch.
UNIT_TEST(Barometer_WeatherFrontWhileWalking)
{
  Outing outing;
  outing.m_height = [](double) { return 620.0; };
  outing.m_seaPascals = [](double t) { return 101'325 - 200 * std::min(t / 3600, 1.0); };
  outing.m_seconds = 5400;
  auto const r = Run(outing);
  TEST_LESS(std::abs(r.m_ascent - 17.6), 2.5, ());
  TEST_LESS(r.m_descent, 1, ());
  TEST_LESS(r.m_maxError, 10, ());
  TEST_LESS(r.m_lastError, 5, ());
}

// A cable car: 600 m in 5 min. The height follows within the median's lag and the offset stays; the lift's height is
// no climb (review 8 P2: faster than a person climbs, Barometer::kMaxClimbSpeed).
UNIT_TEST(Barometer_CableCar)
{
  Barometer barometer;
  for (double t = 0; t <= 1200; t += 1)
  {
    double const height = 1000 + 600 * std::clamp((t - 300) / 300, 0.0, 1.0);
    barometer.AddPressure(t, Pascals(height), {}, Barometer::Moves::ByUser);
    if (static_cast<int>(t) % 4 == 0)
      barometer.AddTerrain(t, std::round(height + TerrainError(t)), 5);
    // 2 m/s up: the median of 5 lags 2 s, 4 m.
    if (t > 60)
      TEST_LESS(std::abs(*barometer.GetAltitude() - height), 4 + 2 * 2 + 0.5, (t));
  }
  // Its first 3 s, before 10 s of it are faster than a person: 4 m.
  TEST_LESS(barometer.GetClimbs()->m_ascent, 6, ());
  TEST_LESS(std::abs(*barometer.GetAltitude() - 1600), 5, ());
}

// The bounds of a person's climb: on foot a vertical kilometre's pace (0.55 m/s) is climbed, a chairlift's 1.2 m/s is
// not; a run down scree (1.4 m/s) is descended, a gondola's 2 m/s down is not; by bicycle a fast descent (2.5 m/s down)
// is, a car's 1 m/s up a pass is not.
UNIT_TEST(Barometer_ClimbSpeedBounds)
{
  struct Case
  {
    bool m_isBicycle;
    double m_metersPerSecond;
    bool m_counts;
  };
  for (auto const & c :
       {Case{false, 0.55, true}, Case{false, 1.2, false}, Case{false, -0.9, true}, Case{false, -1.4, true},
        Case{false, -2.0, false}, Case{true, -2.5, true}, Case{true, 1.0, false}, Case{true, 0.5, true}})
  {
    Barometer barometer(c.m_isBicycle);
    for (double t = 0; t <= 300; t += 1)
      barometer.AddPressure(t, Pascals(1000 + c.m_metersPerSecond * t), {}, Barometer::Moves::ByUser);
    auto const climbs = *barometer.GetClimbs();
    double const counted = c.m_metersPerSecond > 0 ? climbs.m_ascent : climbs.m_descent;
    double const expected = c.m_counts ? std::abs(c.m_metersPerSecond) * 300 : 0;
    // Counted: the dead band at the end, the median's two samples at the start. Not counted: but the first seconds,
    // before kClimbSpeedSeconds of it show its speed.
    double const tolerance = c.m_counts ? 2 + 2.5 * std::abs(c.m_metersPerSecond)
                                        : std::abs(c.m_metersPerSecond) * Barometer::kClimbSpeedSeconds;
    TEST_LESS(std::abs(counted - expected), tolerance, (c.m_isBicycle, c.m_metersPerSecond));
  }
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
    barometer.AddPressure(t, Pascals(height, 101'325, 15), celsius, Barometer::Moves::ByUser);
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
  barometer.AddTerrain(0, 500, 5);
  TEST(!barometer.GetAltitude(), ("No pressure yet"));
  barometer.AddPressure(0, Pascals(500), {}, Barometer::Moves::ByUser);
  TEST(!barometer.GetAltitude(), ());
  TEST(barometer.GetClimbHeight(), ());
  // An indoor start: positions of 25 m do not tie the first offset (V-11: 15 m).
  barometer.AddTerrain(1, 485, 25);
  TEST(!barometer.GetAltitude(), ());
  barometer.AddTerrain(2, 500, 5);
  barometer.AddGps(2, 560, 5);
  TEST_ALMOST_EQUAL_ABS(*barometer.GetAltitude(), 500.0, 1e-9, ());
  // The start's median: the GPS's 560 is not taken while the terrain is under the user, nor a terrain read 50 m off.
  barometer.AddGps(3, 560, 5);
  barometer.AddTerrain(3, 640, 50);
  TEST_ALMOST_EQUAL_ABS(*barometer.GetAltitude(), 500.0, 1e-9, ());
  // A median of the start: 500, 510, 520.
  barometer.AddTerrain(4, 510, 5);
  barometer.AddTerrain(5, 520, 5);
  TEST_ALMOST_EQUAL_ABS(*barometer.GetAltitude(), 510.0, 1e-9, ());
}

// After the start a reading weighs at most 10 s of the time since the last one, and one 15 m or more off is another
// place's until it stays so for 10 min (review 8 P1-2).
UNIT_TEST(Barometer_ReferenceCapAndOutliers)
{
  Barometer barometer;
  for (double t = 0; t <= 40; t += 1)
  {
    barometer.AddPressure(t, Pascals(500), {}, Barometer::Moves::ByUser);
    barometer.AddTerrain(t, 500, 5);
  }
  // 30 min without a reading, then one 10 m off: 10 s of weight, 0.6% of the way.
  for (double t = 41; t <= 1840; t += 1)
    barometer.AddPressure(t, Pascals(500), {}, Barometer::Moves::ByUser);
  barometer.AddTerrain(1840, 510, 5);
  TEST_LESS(*barometer.GetAltitude() - 500, 0.1, ());
  // 80 m below for 9 min (a gondola): not taken; for 10 min and more: taken, slowly.
  for (double t = 1841; t < 1841 + 540; t += 4)
  {
    barometer.AddPressure(t, Pascals(500), {}, Barometer::Moves::ByUser);
    barometer.AddTerrain(t, 420, 5);
  }
  TEST_LESS(std::abs(*barometer.GetAltitude() - 500), 0.1, ());
  for (double t = 1841 + 540; t < 1841 + 700; t += 4)
  {
    barometer.AddPressure(t, Pascals(500), {}, Barometer::Moves::ByUser);
    barometer.AddTerrain(t, 420, 5);
  }
  TEST_LESS(*barometer.GetAltitude(), 499, ());
}

// The pressure stops for longer than kStaleSeconds: the change across the gap is in the height, not in the climb.
UNIT_TEST(Barometer_Gap)
{
  Barometer barometer;
  for (double t = 0; t <= 10; t += 1)
    barometer.AddPressure(t, Pascals(100), {}, Barometer::Moves::ByUser);
  TEST(barometer.IsLive(10 + Barometer::kStaleSeconds), ());
  TEST(!barometer.IsLive(11 + Barometer::kStaleSeconds), ());
  for (double t = 200; t <= 210; t += 1)
    barometer.AddPressure(t, Pascals(160), {}, Barometer::Moves::ByUser);
  TEST_LESS(std::abs(*barometer.GetClimbHeight() - 60), 0.5, ());
  TEST_EQUAL(barometer.GetClimbs()->m_ascent, 0, ());
}

// A position that comes late asks for the height of its own time, across a gap too.
UNIT_TEST(Barometer_HeightAtATime)
{
  Barometer barometer;
  TEST(!barometer.GetClimbHeight(0), ());
  for (double t = 10; t <= 40; t += 1)
    barometer.AddPressure(t, Pascals(100 + t), {}, Barometer::Moves::ByUser);
  barometer.AddGps(40, 600, 5);
  // The median lags 2 s.
  TEST_ALMOST_EQUAL_ABS(*barometer.GetClimbHeight(20.5), 8.0, 0.3, ());
  TEST_ALMOST_EQUAL_ABS(*barometer.GetAltitude(20.5), 580.0, 0.3, ());
  // Newer than the last pressure; from before the first, as of one that came then.
  TEST_EQUAL(barometer.GetClimbHeight(45), barometer.GetClimbHeight(), ());
  TEST(!barometer.GetClimbHeight(5), ());

  for (double t = 200; t <= 210; t += 1)
    barometer.AddPressure(t, Pascals(300), {}, Barometer::Moves::ByUser);
  TEST_ALMOST_EQUAL_ABS(*barometer.GetClimbHeight(20.5), 8.0, 0.3, ());
  TEST(!barometer.IsLive(150), ());
  TEST(!barometer.GetAltitude(150), ());
  TEST(barometer.IsLive(205), ());
}

// The session: positions each 2 s walking east at 1.2 m/s or standing, with the GPS's height (vertical accuracy 8 m),
// the terrain's under it when `terrain`, and the pressure each second while `pressure` is on.
namespace session
{
using wearable::activity_journal::Fix;

double constexpr kMono = 1000;
int64_t constexpr kWall = 1'766'000'000'000;

struct Walk
{
  std::function<double(double t)> m_height;
  // Along the way, m/s; 0 standing.
  std::function<double(double t)> m_speed = [](double) { return 1.2; };
  std::function<double(double t)> m_seaPascals = [](double) { return 101'325.0; };
  std::function<bool(double t)> m_pressure = [](double) { return true; };
  // Positions each 2 s while this holds.
  std::function<bool(double t)> m_gps = [](double) { return true; };
  routing::VehicleType m_vehicle = routing::VehicleType::Pedestrian;
  bool m_terrain = true;
  // The terrain's height under the position at a time, with the true height and the way walked; by default the
  // ground's, with its error.
  std::function<double(double t, double height, double east)> m_terrainAt = [](double, double height, double east)
  { return std::round(height + TerrainError(east / 1.2)); };
  bool m_isFree = true;
  double m_seconds = 1800;
};

WorkoutSession::Config MakeConfig(bool isFree, routing::VehicleType vehicle = routing::VehicleType::Pedestrian)
{
  WorkoutSession::Config config;
  config.m_vehicle = vehicle;
  config.m_kind = wearable::workout_session::GetKind(vehicle);
  config.m_autoPause = true;
  config.m_isFree = isFree;
  config.m_distanceFilterMeters = 2;
  config.m_routeId = isFree ? "" : "route";
  return config;
}

// Fed from `from` up to `until`.
void Feed(WorkoutSession & session, Walk const & walk, double from, double until)
{
  double east = 0;
  for (double t = 0; t < from; t += 1)
    east += walk.m_speed(t);
  for (double t = from; t <= until; t += 1)
  {
    double const speed = walk.m_speed(t);
    east += speed;
    double const height = walk.m_height(t);
    double const mono = kMono + t;
    if (walk.m_pressure(t))
      session.OnPressure(mono, Pascals(height, walk.m_seaPascals(t)) + 2 * std::sin(t * 1.7));
    if (static_cast<int>(t) % 2 == 0 && walk.m_gps(t))
    {
      Fix fix;
      double const jitter = speed > 0 ? 0 : 1.5 * std::sin(t * 0.37);
      fix.m_lat = 46.62;
      fix.m_lon = 14.30 + (east + jitter) / (111'320.0 * std::cos(46.62 * M_PI / 180));
      fix.m_horizontalAccuracy = 5;
      fix.m_altitude = height + 5 * std::sin(t / 90);
      fix.m_verticalAccuracy = 8;
      fix.m_speed = speed;
      fix.m_speedAccuracy = 0.3;
      session.OnFix(mono, fix);
      // Read for the position itself, a moment later, as both watches read it.
      if (walk.m_terrain && session.WantsTerrain(mono))
        session.OnTerrain(mono + 0.05, fix.m_lat, fix.m_lon, walk.m_terrainAt(t, height, east));
    }
    session.Tick(mono, kWall + static_cast<int64_t>(t * 1000));
  }
}

WorkoutSession::Snapshot Run(Walk const & walk, std::string const & path = {})
{
  WorkoutSession session(MakeConfig(walk.m_isFree, walk.m_vehicle), path, kMono, kWall);
  Feed(session, walk, 0, walk.m_seconds);
  auto const snapshot = session.GetSnapshot(kMono + walk.m_seconds);
  LOG(LINFO, ("altitude", snapshot.m_altitude, "ascent", snapshot.m_ascent, "descent", snapshot.m_descent));
  return snapshot;
}

double Up(double t)
{
  return 500 + 200 * std::min(t / 1200, 1.0);
}
}  // namespace session

// A recording without a route and a navigation show the same height and climb from the same inputs: one filter.
UNIT_TEST(Barometer_SessionFreeAndNavigationAlike)
{
  session::Walk walk;
  walk.m_height = session::Up;
  auto const free = session::Run(walk);
  walk.m_isFree = false;
  auto const navigation = session::Run(walk);
  TEST_EQUAL(free.m_altitude, navigation.m_altitude, ());
  TEST_EQUAL(free.m_ascent, navigation.m_ascent, ());
  TEST_LESS(std::abs(*free.m_ascent - 200), 4, ());
  TEST_LESS(std::abs(*free.m_altitude - 700), 5, ());
  TEST_LESS(*free.m_descent, 2, ());
}

// The weather falls 2 hPa an hour while the user stands 50 min (the stop told by the positions): no climb.
UNIT_TEST(Barometer_SessionFrontWhileStanding)
{
  session::Walk walk;
  walk.m_seconds = 3600;
  walk.m_height = [](double) { return 450.0; };
  walk.m_speed = [](double t) { return t < 300 || t > 3300 ? 1.2 : 0.0; };
  walk.m_seaPascals = [](double t) { return 101'325 - 200 * std::clamp(t - 300, 0.0, 3000.0) / 3600; };
  auto const snapshot = session::Run(walk);
  TEST_EQUAL(*snapshot.m_ascent, 0, ());
  TEST_EQUAL(*snapshot.m_descent, 0, ());
  // The terrain's error where the user stood (6.9 m) and the offset's lag (8.5 m at the most).
  TEST_LESS(std::abs(*snapshot.m_altitude - 450), 6.9 + 8.5, ());
}

// The sensor stops in the middle and comes back: the GPS's heights count meanwhile, from the last pressure, the
// barometer's around them; the climb is the walk's, not twice its middle nor without it. Without terrain the height
// shown is the GPS's meanwhile.
UNIT_TEST(Barometer_SessionSensorStopsMidway)
{
  session::Walk walk;
  walk.m_height = session::Up;
  walk.m_terrain = false;
  walk.m_pressure = [](double t) { return t < 400 || t > 800; };
  auto const snapshot = session::Run(walk);
  TEST_LESS(std::abs(*snapshot.m_ascent - 200), 4, ());
  TEST_LESS(*snapshot.m_descent, 2, ());

  WorkoutSession midway(session::MakeConfig(true), {}, session::kMono, session::kWall);
  session::Feed(midway, walk, 0, 600);
  TEST(!midway.WantsTerrain(session::kMono + 600), ());
  // The GPS's last height (an even second's position).
  TEST_ALMOST_EQUAL_ABS(*midway.GetSnapshot(session::kMono + 600).m_altitude,
                        session::Up(600) + 5 * std::sin(600.0 / 90), 0.01, ());
  session::Feed(midway, walk, 601, 900);
  TEST(midway.WantsTerrain(session::kMono + 900), ());
}

// Without a sensor (some watches, the simulators and emulators) the heights and the climb are the GPS's and the map's,
// with the 5 m dead band, as before the barometer: the session's own tests and fixtures hold them.
UNIT_TEST(Barometer_SessionWithoutSensor)
{
  session::Walk walk;
  walk.m_height = session::Up;
  walk.m_pressure = [](double) { return false; };
  WorkoutSession session(session::MakeConfig(true), {}, session::kMono, session::kWall);
  session::Feed(session, walk, 0, walk.m_seconds);
  TEST(!session.WantsTerrain(session::kMono + walk.m_seconds), ());
  auto const snapshot = session.GetSnapshot(session::kMono + walk.m_seconds);
  // The last position's GPS height (vertical accuracy 8 m).
  TEST_ALMOST_EQUAL_ABS(*snapshot.m_altitude, 700 + 5 * std::sin(1800.0 / 90), 0.01, ());
  auto const climbs = wearable::workout_metrics::GetClimbs(session.GetSummary().m_samples);
  TEST_EQUAL(snapshot.m_ascent, climbs->m_ascent, ());
}

// A kill in the middle: the journal's replay shows what the live session showed, the barometer's state included.
UNIT_TEST(Barometer_SessionReplayEqualsLive)
{
  auto const path =
      (std::filesystem::temp_directory_path() / ("wearable_barometer_replay_" + std::to_string(getpid()) + ".journal"))
          .string();
  session::Walk walk;
  walk.m_height = session::Up;
  for (double const stop : {20.0, 700.0, 1500.0})
  {
    std::filesystem::remove(path);
    auto live = std::make_unique<WorkoutSession>(session::MakeConfig(true), path, session::kMono, session::kWall);
    session::Feed(*live, walk, 0, stop);
    auto const snapshot = live->GetSnapshot(session::kMono + stop);
    live.reset();
    auto const contents = wearable::activity_journal::Read(path);
    TEST(contents, ());
    auto const replay = WorkoutSession::Replay(*contents);
    auto const replayed = replay->GetSnapshot(stop);
    TEST_EQUAL(replayed.m_altitude, snapshot.m_altitude, (stop));
    TEST_EQUAL(replayed.m_ascent, snapshot.m_ascent, (stop));
    TEST_EQUAL(replayed.m_descent, snapshot.m_descent, (stop));
    // Recovered and fed the rest: the climb of the whole walk.
    auto recovered = WorkoutSession::Recover(path, session::kMono + stop + 1, session::kWall + 1000 * (stop + 1));
    recovered->SetPaused(session::kMono + stop + 1, false);
    session::Feed(*recovered, walk, stop + 1, walk.m_seconds);
    TEST_LESS(std::abs(*recovered->GetSnapshot(session::kMono + walk.m_seconds).m_ascent - 200), 4, (stop));
  }
  std::filesystem::remove(path);
}
// Review 8 P1-1: the climb holds across the stop detector's "stopped". A 40% slope at 0.45 m/s (the stop's 0.5 m/s on
// foot) climbs 650 m/h: 600 m.
UNIT_TEST(Barometer_SessionSlowSteepClimb)
{
  session::Walk walk;
  walk.m_seconds = 600 / (0.4 * 0.45);
  walk.m_speed = [](double) { return 0.45; };
  walk.m_height = [](double t) { return 1200 + 0.4 * 0.45 * t; };
  auto const snapshot = session::Run(walk);
  TEST_LESS(std::abs(*snapshot.m_ascent - 600), 6, ());
  TEST_LESS(*snapshot.m_descent, 2, ());
}

// A 12% ramp by bicycle at 1.3 m/s (the stop's 1.5 m/s by bicycle) for 5 min: 47 m.
UNIT_TEST(Barometer_SessionSlowRampByBicycle)
{
  session::Walk walk;
  walk.m_vehicle = routing::VehicleType::Bicycle;
  walk.m_seconds = 300;
  walk.m_speed = [](double) { return 1.3; };
  walk.m_height = [](double t) { return 400 + 0.12 * 1.3 * t; };
  auto const snapshot = session::Run(walk);
  TEST_LESS(std::abs(*snapshot.m_ascent - 0.12 * 1.3 * 300), 2.5, ());
}

// The GPS lost for 60 s under trees on a 15% climb at 1.2 m/s (a stop by the silence): its 11 m are climbed.
UNIT_TEST(Barometer_SessionGpsLostOnAClimb)
{
  session::Walk walk;
  walk.m_seconds = 300;
  walk.m_gps = [](double t) { return t < 120 || t > 180; };
  walk.m_height = [](double t) { return 700 + 0.15 * 1.2 * t; };
  auto const snapshot = session::Run(walk);
  TEST_LESS(std::abs(*snapshot.m_ascent - 0.15 * 1.2 * 300), 2.5, ());
}

// The weather's drift during a lunch of 45 min (review 8 P2): no descent when walking on, a usual day (1 hPa in 3 h) or
// a front (2 hPa an hour, 13 m).
UNIT_TEST(Barometer_SessionLunchDriftIsNoDescent)
{
  for (double const hpaPerHour : {1.0 / 3, 2.0})
  {
    session::Walk walk;
    walk.m_seconds = 600 + 2700 + 600;
    walk.m_speed = [](double t) { return t < 600 || t > 3300 ? 1.2 : 0.0; };
    walk.m_height = [](double) { return 900.0; };
    walk.m_seaPascals = [hpaPerHour](double t)
    { return 101'325 - 100 * hpaPerHour * std::clamp((t - 600) / 3600, 0.0, 0.75); };
    auto const snapshot = session::Run(walk);
    TEST_EQUAL(*snapshot.m_ascent, 0, (hpaPerHour));
    TEST_EQUAL(*snapshot.m_descent, 0, (hpaPerHour));
  }
}
// Review 8 P1-2: a cable car up 600 m in 5 min with the GPS lost on the way. The first position at the top gets the
// terrain under it, not the valley's read for the last position: no false descent, no ascent while the offset recovers.
// A terrain reading for a position that is not the last one (the valley's, read late) is not taken.
UNIT_TEST(Barometer_SessionCableCarWithTheGpsLost)
{
  session::Walk walk;
  walk.m_seconds = 2400;
  walk.m_speed = [](double t) { return t < 300 ? 1.2 : (t < 600 ? 3.0 : 1.2); };
  walk.m_gps = [](double t) { return t < 300 || t >= 600; };
  walk.m_height = [](double t) { return 900 + 600 * std::clamp((t - 300) / 300, 0.0, 1.0); };
  WorkoutSession session(session::MakeConfig(true), {}, session::kMono, session::kWall);
  session::Feed(session, walk, 0, 600);
  // The valley's terrain for the position at 298 s, late.
  session.OnTerrain(session::kMono + 600.5, 46.62, 14.30 + 357.6 / (111'320.0 * std::cos(46.62 * M_PI / 180)), 900);
  session::Feed(session, walk, 601, walk.m_seconds);
  auto const snapshot = session.GetSnapshot(session::kMono + walk.m_seconds);
  TEST_LESS(std::abs(*snapshot.m_altitude - 1500), 8, ());
  TEST_LESS(*snapshot.m_descent, 2, ());
  // The walks before and after are flat: the lift's height is no climb, but its first 3 s (4 m).
  TEST_LESS(*snapshot.m_ascent, 6, ());
}

// A terrain that is not the ground under the user: a bridge 30 m over a valley for 3 min, a tunnel 100 m under a hill
// for 5 min (positions inside it). Readings more than max(3 sigma, 15 m) off the offset are not taken for 10 min: the
// height stays the user's.
UNIT_TEST(Barometer_SessionBridgeAndTunnel)
{
  for (double const below : {30.0, -100.0})
  {
    session::Walk walk;
    walk.m_seconds = 1500;
    walk.m_height = [](double) { return 640.0; };
    double const from = below > 0 ? 600 : 500;
    double const to = below > 0 ? 780 : 800;
    walk.m_terrainAt = [below, from, to](double t, double height, double east)
    { return std::round(height + TerrainError(east / 1.2) - (t >= from && t < to ? below : 0)); };
    double maxError = 0;
    WorkoutSession session(session::MakeConfig(true), {}, session::kMono, session::kWall);
    for (double t = 0; t <= walk.m_seconds; t += 10)
    {
      session::Feed(session, walk, t, std::min(t + 9, walk.m_seconds));
      if (t >= 120)
        maxError = std::max(maxError, std::abs(*session.GetSnapshot(session::kMono + t + 9).m_altitude - 640));
    }
    auto const snapshot = session.GetSnapshot(session::kMono + walk.m_seconds);
    TEST_LESS(maxError, 8, (below));
    TEST_LESS(*snapshot.m_ascent, 2, (below));
    TEST_LESS(*snapshot.m_descent, 2, (below));
  }
}
// Review 8 follow-up: the weather's allowance covers only the stop's last kHoldWindowSeconds. A slow steep climb made
// before the stop detector says moving again is counted after a long stop too: after a lunch of 30 min, 35% for the
// first 15 m (5 m up); after an hour, 15 m in 3 min; and after an hour in a front (17 m of drift), the same 15 m
// without the drift.
UNIT_TEST(Barometer_SessionSlowClimbAfterALongStop)
{
  struct Case
  {
    double m_stopSeconds;
    double m_climbMeters;
    double m_climbSeconds;
    double m_hpaPerHour;
  };
  for (auto const & c : {Case{1800, 0.35 * 15, 15 / 0.45, 0}, Case{3600, 15, 180, 0}, Case{3600, 15, 180, 2}})
  {
    double const stop = 300;
    double const climb = stop + c.m_stopSeconds;
    double const flat = climb + c.m_climbSeconds;
    session::Walk walk;
    walk.m_seconds = flat + 300;
    walk.m_speed = [=](double t) { return t < stop ? 1.2 : (t < climb ? 0.0 : (t < flat ? 0.45 : 1.2)); };
    walk.m_height = [=](double t)
    { return 700 + c.m_climbMeters * std::clamp((t - climb) / c.m_climbSeconds, 0.0, 1.0); };
    walk.m_seaPascals = [=](double t)
    { return 101'325 - 100 * c.m_hpaPerHour * std::clamp(t - stop, 0.0, c.m_stopSeconds) / 3600; };
    auto const snapshot = session::Run(walk);
    TEST_LESS(std::abs(*snapshot.m_ascent - c.m_climbMeters), wearable::Barometer::kDeadBandMeters,
              (c.m_stopSeconds, c.m_climbMeters, c.m_hpaPerHour));
    TEST_LESS(*snapshot.m_descent, 1, (c.m_stopSeconds, c.m_climbMeters, c.m_hpaPerHour));
  }
}

// Review 9 P1-D: what rises the user in a pause by hand or in a vehicle is no climb, however slow: a funicular at
// 0.4 m/s in a pause by hand, a bus at 10 m/s up a pass at 0.5 m/s, told by its positions or across a gap of the GPS.
// The climb walked before and after stays, the height shown follows; with the barometer and without it alike.
UNIT_TEST(Barometer_SessionNoClimbInAPauseOrAVehicle)
{
  enum class Leg
  {
    PausedByHand,
    Bus,
    BusWithoutGps,
  };
  for (auto const leg : {Leg::PausedByHand, Leg::Bus, Leg::BusWithoutGps})
  {
    for (bool const pressure : {true, false})
    {
      double const rate = leg == Leg::PausedByHand ? 0.4 : 0.5;
      session::Walk walk;
      walk.m_seconds = 1200;
      walk.m_pressure = [pressure](double) { return pressure; };
      // 30 m walked up before, the leg from 400 to 700 s, 30 m walked up after.
      walk.m_speed = [leg](double t) { return t >= 400 && t < 700 ? (leg == Leg::PausedByHand ? 0.5 : 10.0) : 1.2; };
      walk.m_gps = [leg](double t) { return leg != Leg::BusWithoutGps || t < 400 || t >= 700; };
      walk.m_height = [rate](double t)
      {
        return 800 + 0.1 * std::clamp(t - 50, 0.0, 300.0) + rate * std::clamp(t - 400, 0.0, 300.0) +
               0.1 * std::clamp(t - 800, 0.0, 300.0);
      };
      WorkoutSession session(session::MakeConfig(true), {}, session::kMono, session::kWall);
      session::Feed(session, walk, 0, 399);
      if (leg == Leg::PausedByHand)
        session.SetPaused(session::kMono + 399.5, true);
      session::Feed(session, walk, 400, 699);
      if (leg == Leg::PausedByHand)
        session.SetPaused(session::kMono + 699.5, false);
      session::Feed(session, walk, 700, walk.m_seconds);
      auto const snapshot = session.GetSnapshot(session::kMono + walk.m_seconds);
      double const ascent = snapshot.m_ascent.value_or(0);
      LOG(LINFO, ("leg", static_cast<int>(leg), "pressure", pressure, "ascent", ascent, "descent", snapshot.m_descent));
      // Without the barometer the GPS's own error of 5 m in 9 min is in it, and its dead band of 5 m.
      TEST_LESS(std::abs(ascent - 60), pressure ? 6 : 15, (static_cast<int>(leg), pressure, ascent));
      TEST_LESS(std::abs(*snapshot.m_altitude - (860 + rate * 300)), 9, (static_cast<int>(leg), pressure));
    }
  }
}
}  // namespace barometer_tests
