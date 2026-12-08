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

  // Not estimated: without the weight, driving, nothing done.
  TEST(!WorkoutEnergy::GetActiveKcal(Activity::OnFoot, {}, {{600, 800, 0, 0}}), ());
  TEST(!WorkoutEnergy::GetActiveKcal(Activity::Driving, man, {{600, 8000, 0, 0}}), ());
  TEST(!WorkoutEnergy::GetActiveKcal(Activity::OnFoot, man, {{600, 0, 0, 0}}), ());
}
}  // namespace workout_energy_tests
