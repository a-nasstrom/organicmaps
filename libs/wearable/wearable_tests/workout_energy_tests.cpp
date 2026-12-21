#include "testing/testing.hpp"

#include "wearable/workout_energy.hpp"

namespace workout_energy_tests
{
using wearable::WorkoutEnergy;
using Activity = WorkoutEnergy::Activity;
using Sex = WorkoutEnergy::Sex;

double constexpr kEps = 1e-3;

UNIT_TEST(WorkoutEnergy_Keytel)
{
  // Keytel et al. 2005: men -55.0969 + 0.6309 HR + 0.1988 kg + 0.2017 age, women -20.4022 + 0.4472 HR
  // - 0.1263 kg + 0.074 age, in kJ/min; then less the resting 1 kcal/kg/h.
  TEST_ALMOST_EQUAL_ABS(WorkoutEnergy::GetKeytelKcalPerMinute({70, 30, Sex::Male}, 140), 53.1961 / 4.184 - 70.0 / 60,
                        kEps, ());
  TEST_ALMOST_EQUAL_ABS(WorkoutEnergy::GetKeytelKcalPerMinute({60, 30, Sex::Female}, 140), 36.8478 / 4.184 - 60.0 / 60,
                        kEps, ());
}

UNIT_TEST(WorkoutEnergy_Acsm)
{
  // Walking at 80 m/min on the level: 0.1 * 80 = 8 ml/kg/min above rest, 8 * 70 kg / 1000 * 5 kcal/l.
  TEST_ALMOST_EQUAL_ABS(WorkoutEnergy::GetAcsmOnFootKcalPerMinute(70, 80.0 / 60, 0), 2.8, kEps, ());
  // Uphill 5%: + 1.8 * 80 * 0.05; downhill counts as level.
  TEST_ALMOST_EQUAL_ABS(WorkoutEnergy::GetAcsmOnFootKcalPerMinute(70, 80.0 / 60, 0.05), 5.32, kEps, ());
  TEST_ALMOST_EQUAL_ABS(WorkoutEnergy::GetAcsmOnFootKcalPerMinute(70, 80.0 / 60, -0.1), 2.8, kEps, ());
  // Running at 200 m/min: 0.2 * 200 = 40 ml/kg/min.
  TEST_ALMOST_EQUAL_ABS(WorkoutEnergy::GetAcsmOnFootKcalPerMinute(70, 200.0 / 60, 0), 14.0, kEps, ());
  // Standing is rest.
  TEST_EQUAL(WorkoutEnergy::GetAcsmOnFootKcalPerMinute(70, 0.2, 0), 0, ());
}

UNIT_TEST(WorkoutEnergy_Cycling)
{
  // Compendium 2011: 12-13.9 mph is 8.0 MET.
  TEST_EQUAL(WorkoutEnergy::GetCyclingMet(20 / 3.6), 8.0, ());
  TEST_EQUAL(WorkoutEnergy::GetCyclingMet(12 / 3.6), 4.0, ());
  TEST_EQUAL(WorkoutEnergy::GetCyclingMet(40 / 3.6), 15.8, ());

  // An hour at 20 km/h, 70 kg: (8 - 1) MET * 70 kg.
  auto const kcal = WorkoutEnergy::GetActiveKcal(Activity::Cycling, {70, 0, Sex::Unknown}, {{3600, 20000, 0, 0}});
  TEST(kcal, ());
  TEST_ALMOST_EQUAL_ABS(*kcal, 490.0, kEps, ());
}

UNIT_TEST(WorkoutEnergy_Workout)
{
  WorkoutEnergy::Profile const man{70, 30, Sex::Male};
  // Ten minutes walking at 80 m/min, then ten minutes with the heart rate of an effort.
  auto const kcal = WorkoutEnergy::GetActiveKcal(Activity::OnFoot, man, {{600, 800, 0, 85}, {600, 800, 0, 140}});
  TEST(kcal, ());
  TEST_ALMOST_EQUAL_ABS(*kcal, 2.8 * 10 + (53.1961 / 4.184 - 70.0 / 60) * 10, 1e-2, ());

  // Without the age and sex, the heart rate is not used.
  auto const byWay = WorkoutEnergy::GetActiveKcal(Activity::OnFoot, {70, 0, Sex::Unknown}, {{600, 800, 0, 140}});
  TEST(byWay, ());
  TEST_ALMOST_EQUAL_ABS(*byWay, 28.0, kEps, ());

  // Not estimated: without the weight, nothing done.
  TEST(!WorkoutEnergy::GetActiveKcal(Activity::OnFoot, {}, {{600, 800, 0, 0}}), ());
  TEST(!WorkoutEnergy::GetActiveKcal(Activity::OnFoot, man, {{600, 0, 0, 0}}), ());
}
// A backpack on a walk of 75 kg at 1.4 m/s: Pandolf et al. 1977's cost of the load on top of the ACSM's for the body,
// 2 (W + L) (L / W)^2 + L (1.5 V^2 + 0.35 V G) W: 32.42 W with 10 kg on the flat, 72.31 W with 20 kg; on a 10% climb
// 81.42 W and 170.31 W; a descent as the flat.
UNIT_TEST(WorkoutEnergy_Load)
{
  double constexpr kWeight = 75;
  double constexpr kV = 1.4;
  auto const watts = [](double kcalPerMinute) { return kcalPerMinute * 4184 / 60; };
  TEST_EQUAL(WorkoutEnergy::GetLoadKcalPerMinute(kWeight, 0, kV, 0), 0.0, ());
  TEST_ALMOST_EQUAL_ABS(watts(WorkoutEnergy::GetLoadKcalPerMinute(kWeight, 10, kV, 0)), 32.4222, 1e-4, ());
  TEST_ALMOST_EQUAL_ABS(watts(WorkoutEnergy::GetLoadKcalPerMinute(kWeight, 20, kV, 0)), 72.3111, 1e-4, ());
  TEST_ALMOST_EQUAL_ABS(watts(WorkoutEnergy::GetLoadKcalPerMinute(kWeight, 10, kV, 0.1)), 81.4222, 1e-4, ());
  TEST_ALMOST_EQUAL_ABS(watts(WorkoutEnergy::GetLoadKcalPerMinute(kWeight, 20, kV, 0.1)), 170.3111, 1e-4, ());
  TEST_EQUAL(WorkoutEnergy::GetLoadKcalPerMinute(kWeight, 20, kV, -0.1),
             WorkoutEnergy::GetLoadKcalPerMinute(kWeight, 20, kV, 0), ());
  // Standing: nothing, as for the body.
  TEST_EQUAL(WorkoutEnergy::GetLoadKcalPerMinute(kWeight, 20, 0.5, 0), 0.0, ());

  // An hour each: flat, a 10% climb, a 10% descent (5040 m).
  std::vector<WorkoutEnergy::Segment> const flat = {{3600, 5040, 0, 0}};
  std::vector<WorkoutEnergy::Segment> const climb = {{3600, 5040, 504, 0}};
  std::vector<WorkoutEnergy::Segment> const descent = {{3600, 5040, -504, 0}};
  auto const kcal = [&](double load, std::vector<WorkoutEnergy::Segment> const & way)
  { return *WorkoutEnergy::GetActiveKcal(Activity::OnFoot, {kWeight, 0, Sex::Unknown, load}, way); };
  // Load 0 is the body's alone, to the bit: as before.
  TEST_EQUAL(kcal(0, flat), *WorkoutEnergy::GetActiveKcal(Activity::OnFoot, {kWeight, 0, Sex::Unknown}, flat), ());
  TEST_ALMOST_EQUAL_ABS(kcal(0, flat), 189.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(kcal(10, flat), 189.0 + 32.4222 * 3600 / 4184, 1e-3, ());
  TEST_ALMOST_EQUAL_ABS(kcal(20, flat), 189.0 + 72.3111 * 3600 / 4184, 1e-3, ());
  TEST_ALMOST_EQUAL_ABS(kcal(0, climb), 529.2, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(kcal(10, climb), 529.2 + 81.4222 * 3600 / 4184, 1e-3, ());
  TEST_ALMOST_EQUAL_ABS(kcal(20, climb), 529.2 + 170.3111 * 3600 / 4184, 1e-3, ());
  TEST_EQUAL(kcal(20, descent), kcal(20, flat), ());

  // A ride ignores it.
  std::vector<WorkoutEnergy::Segment> const ride = {{3600, 20000, 0, 0}};
  TEST_EQUAL(*WorkoutEnergy::GetActiveKcal(Activity::Cycling, {70, 0, Sex::Unknown, 20}, ride),
             *WorkoutEnergy::GetActiveKcal(Activity::Cycling, {70, 0, Sex::Unknown}, ride), ());
  // By the heart rate, the load is in the rate already.
  WorkoutEnergy::Profile man{70, 30, Sex::Male};
  auto withLoad = man;
  withLoad.m_loadKg = 20;
  std::vector<WorkoutEnergy::Segment> const effort = {{600, 800, 0, 140}};
  TEST_EQUAL(*WorkoutEnergy::GetActiveKcal(Activity::OnFoot, withLoad, effort),
             *WorkoutEnergy::GetActiveKcal(Activity::OnFoot, man, effort), ());
}
}  // namespace workout_energy_tests
