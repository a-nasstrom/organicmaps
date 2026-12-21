#include "testing/testing.hpp"

#include "wearable/workout_analysis.hpp"

namespace workout_analysis_tests
{
using namespace wearable;
using namespace wearable::workout_analysis;

UNIT_TEST(WorkoutAnalysis_MaxHeartRate)
{
  // Tanaka: 208 − 0.7 × age.
  TEST_ALMOST_EQUAL_ABS(GetMaxHeartRate(40), 180.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetMaxHeartRate(20), 194.0, 1e-9, ());
}

UNIT_TEST(WorkoutAnalysis_Zones)
{
  double constexpr kMax = 200;
  // A minute at each: 90 (below the zones), 110 (1), 130 (2), 150 (3), 170 (4), 190 (5), 210 (above: 5).
  std::vector<WorkoutPoint> points;
  double time = 0;
  for (double const rate : {90.0, 110.0, 130.0, 150.0, 170.0, 190.0, 210.0})
  {
    points.push_back({time, time, {}, rate});
    time += 60;
  }
  points.push_back({time, time, {}, {}});
  auto const zones = GetZoneSeconds(points, kMax);
  TEST_EQUAL(zones[0], 60, ());
  TEST_EQUAL(zones[1], 60, ());
  TEST_EQUAL(zones[2], 60, ());
  TEST_EQUAL(zones[3], 60, ());
  TEST_EQUAL(zones[4], 120, ());

  // Without the heart rate or the maximum nothing is counted.
  std::vector<WorkoutPoint> const unmeasured = {{0, 0, {}, {}}, {60, 60, {}, {}}};
  for (double const seconds : GetZoneSeconds(unmeasured, kMax))
    TEST_EQUAL(seconds, 0, ());
  for (double const seconds : GetZoneSeconds(points, 0))
    TEST_EQUAL(seconds, 0, ());
}

UNIT_TEST(WorkoutAnalysis_Terrain)
{
  // 100 m up by 20 m, 100 m flat with 2 m of noise, 100 m down by 20 m.
  std::vector<WorkoutPoint> const points = {
      {0, 0, 500.0, {}},    {10, 50, 510.0, {}},  {20, 100, 520.0, {}}, {30, 150, 522.0, {}},
      {40, 200, 519.0, {}}, {50, 250, 510.0, {}}, {60, 300, 500.0, {}},
  };
  auto const terrain = GetTerrain(points);
  TEST_ALMOST_EQUAL_ABS(terrain.m_uphillMeters, 100.0, 1e-9, ());
  // The flat part goes with the descent once the height leaves the noise: the way since the last change.
  TEST_ALMOST_EQUAL_ABS(terrain.m_downhillMeters, 200.0, 1e-9, ());
  TEST_EQUAL(terrain.m_minAltitude, 500.0, ());
  TEST_EQUAL(terrain.m_maxAltitude, 522.0, ());

  // A slow drift over a long way is flat too: 6 m over a kilometer.
  auto const drift = GetTerrain({{0, 0, 500.0, {}}, {600, 1000, 494.0, {}}});
  TEST_EQUAL(drift.m_downhillMeters, 0, ());

  // Noise alone is flat.
  std::vector<WorkoutPoint> const flat = {{0, 0, 500.0, {}}, {10, 50, 503.0, {}}, {20, 100, 498.0, {}}};
  auto const flatTerrain = GetTerrain(flat);
  TEST_EQUAL(flatTerrain.m_uphillMeters, 0, ());
  TEST_EQUAL(flatTerrain.m_downhillMeters, 0, ());

  // Without heights nothing is known.
  auto const unknown = GetTerrain({{0, 0, {}, {}}, {10, 50, {}, {}}});
  TEST(!unknown.m_minAltitude, ());
}

UNIT_TEST(WorkoutAnalysis_Splits)
{
  // 2.5 km: the first kilometer in 600 s at 100 bpm, the second in 500 s at 120, the rest in 300 s.
  std::vector<WorkoutPoint> const points = {
      {0, 0, {}, 100.0},
      {600, 1000, {}, 120.0},
      {1100, 2000, {}, 130.0},
      {1400, 2500, {}, {}},
  };
  auto const splits = GetSplits(points, 1000);
  TEST_EQUAL(splits.size(), 3, ());
  TEST_ALMOST_EQUAL_ABS(splits[0].m_seconds, 600.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(splits[1].m_seconds, 500.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(splits[2].m_meters, 500.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(*splits[0].m_averageHeartRate, 100.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(*splits[1].m_averageHeartRate, 120.0, 1e-6, ());
  // The rest is not a whole kilometer: the second is the fastest.
  TEST_EQUAL(GetFastestSplit(splits, 1000), 1, ());

  // A rest of a few steps (30 m) is no split of its own: it goes to the last one, and the splits add up to the way
  // (watchos F10: a summary of 930 m beside splits of 0.74 km).
  std::vector<WorkoutPoint> const steps = {{0, 0, {}, {}}, {600, 1000, {}, {}}, {620, 1030, {}, {}}};
  auto const stepSplits = GetSplits(steps, 1000);
  TEST_EQUAL(stepSplits.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(stepSplits[0].m_meters, 1030.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(stepSplits[0].m_seconds, 620.0, 1e-6, ());
  // Shorter than a few steps in all: one split of it.
  auto const shortSplits = GetSplits({{0, 0, {}, {}}, {20, 30, {}, {}}}, 1000);
  TEST_EQUAL(shortSplits.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(shortSplits[0].m_meters, 30.0, 1e-6, ());

  // A split crossing two samples: the heart rate weighted by time.
  std::vector<WorkoutPoint> const mixed = {{0, 0, {}, 100.0}, {300, 500, {}, 140.0}, {600, 1000, {}, {}}};
  auto const mixedSplits = GetSplits(mixed, 1000);
  TEST_EQUAL(mixedSplits.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(*mixedSplits[0].m_averageHeartRate, 120.0, 1e-6, ());
  // One whole split is not marked.
  TEST(!GetFastestSplit(mixedSplits, 1000), ());

  TEST(GetSplits({}, 1000).empty(), ());
}

UNIT_TEST(WorkoutAnalysis_MaxSpeed)
{
  // 1 m/s for two minutes, a 10 s jump of 50 m (GPS noise), then 2 m/s for a minute.
  std::vector<WorkoutPoint> points;
  double distance = 0;
  for (double t = 0; t <= 120; t += 5)
  {
    points.push_back({t, distance, {}, {}});
    distance += 5;
  }
  distance += 45;
  for (double t = 125; t <= 185; t += 5)
  {
    points.push_back({t, distance, {}, {}});
    distance += 10;
  }
  double const maxSpeed = GetMaxSpeed(points);
  // Over half a minute the jump adds 1.5 m/s at most to the walk's 2 m/s.
  TEST_GREATER_OR_EQUAL(maxSpeed, 2.0, ());
  TEST_LESS(maxSpeed, 3.6, ());
  TEST_EQUAL(GetMaxSpeed({{0, 0, {}, {}}, {10, 100, {}, {}}}), 0, ("Shorter than the window"));
}
}  // namespace workout_analysis_tests
