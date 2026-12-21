#include "wearable/workout_energy.hpp"

#include <algorithm>

namespace wearable
{
namespace
{
// About 5 kcal per liter of oxygen, as the ACSM equations convert it.
double constexpr kKcalPerLiterO2 = 5.0;
double constexpr kKjPerKcal = 4.184;

// Keytel et al. derived their equations from exercise heart rates; nearer to rest the way done is used.
double constexpr kMinExerciseHeartRate = 90;
// ACSM: the walking equation holds for 50-100 m/min, the running one above 134 m/min; between them the
// walking one is used, as for a brisk walk.
double constexpr kMinWalkingMetersPerMinute = 50;
double constexpr kMinRunningMetersPerMinute = 134;
// ACSM equations are for uphill or level grades; downhill is taken as level.
double constexpr kMaxGrade = 0.4;

double constexpr kMetersPerSecondPerMph = 0.44704;

// Pandolf et al.'s terrain factor eta: 1.0 on a treadmill or a paved road (1.1 a dirt road, 1.2 light brush, up to 2.1
// in snow). Our choice: 1.0, as the ACSM equations the body's cost comes from are a treadmill's; a trail's factor would
// raise the whole walk, not the load alone.
double constexpr kTerrainFactor = 1.0;
double constexpr kJoulesPerKcal = 4184;
}  // namespace

double WorkoutEnergy::GetKeytelKcalPerMinute(Profile const & profile, double heartRate)
{
  // Keytel et al. 2005, gross energy expenditure in kJ/min.
  double const kj = profile.m_sex == Sex::Male
                      ? -55.0969 + 0.6309 * heartRate + 0.1988 * profile.m_weightKg + 0.2017 * profile.m_ageYears
                      : -20.4022 + 0.4472 * heartRate - 0.1263 * profile.m_weightKg + 0.074 * profile.m_ageYears;
  double const restingKcal = profile.m_weightKg / 60;
  return std::max(kj / kKjPerKcal - restingKcal, 0.0);
}

double WorkoutEnergy::GetAcsmOnFootKcalPerMinute(double weightKg, double metersPerSecond, double grade)
{
  double const speed = metersPerSecond * 60;
  if (speed < kMinWalkingMetersPerMinute)
    return 0;
  grade = std::clamp(grade, 0.0, kMaxGrade);
  // ml O2/kg/min above rest: horizontal and vertical components.
  double const vo2 =
      speed < kMinRunningMetersPerMinute ? 0.1 * speed + 1.8 * speed * grade : 0.2 * speed + 0.9 * speed * grade;
  return vo2 * weightKg / 1000 * kKcalPerLiterO2;
}

double WorkoutEnergy::GetLoadKcalPerMinute(double weightKg, double loadKg, double metersPerSecond, double grade)
{
  // Counted as the body's is: not standing (below a walk), downhill as level (Pandolf's equation is for the level and
  // uphill, as the ACSM's), at a run as at the brisk walk it was fitted to.
  if (loadKg <= 0 || weightKg <= 0 || metersPerSecond * 60 < kMinWalkingMetersPerMinute)
    return 0;
  double const v = std::min(metersPerSecond, kMinRunningMetersPerMinute / 60);
  double const percent = std::clamp(grade, 0.0, kMaxGrade) * 100;
  double const ratio = loadKg / weightKg;
  double const watts =
      2 * (weightKg + loadKg) * ratio * ratio + kTerrainFactor * loadKg * (1.5 * v * v + 0.35 * v * percent);
  return watts * 60 / kJoulesPerKcal;
}

double WorkoutEnergy::GetCyclingMet(double metersPerSecond)
{
  double const mph = metersPerSecond / kMetersPerSecondPerMph;
  // Compendium 2011, codes 01009-01065, bicycling by speed.
  if (mph < 1)
    return 1;
  if (mph < 10)
    return 4.0;
  if (mph < 12)
    return 6.8;
  if (mph < 14)
    return 8.0;
  if (mph < 16)
    return 10.0;
  if (mph < 20)
    return 12.0;
  return 15.8;
}

std::optional<double> WorkoutEnergy::GetActiveKcal(Activity activity, Profile const & profile,
                                                   std::vector<Segment> const & segments)
{
  if (profile.m_weightKg <= 0)
    return {};

  bool const usesHeartRate = profile.m_sex != Sex::Unknown && profile.m_ageYears > 0;
  double kcal = 0;
  bool hasWay = false;
  for (auto const & segment : segments)
  {
    if (segment.m_seconds <= 0)
      continue;
    hasWay = hasWay || segment.m_meters > 0;
    double const minutes = segment.m_seconds / 60;
    double const speed = segment.m_meters / segment.m_seconds;
    if (usesHeartRate && segment.m_heartRate >= kMinExerciseHeartRate)
    {
      kcal += GetKeytelKcalPerMinute(profile, segment.m_heartRate) * minutes;
      continue;
    }
    if (activity == Activity::OnFoot)
    {
      // The body's cost and the load's on top of it; with the heart rate above, the load shows in the rate itself.
      double const grade = segment.m_meters > 0 ? segment.m_climbMeters / segment.m_meters : 0;
      kcal += (GetAcsmOnFootKcalPerMinute(profile.m_weightKg, speed, grade) +
               GetLoadKcalPerMinute(profile.m_weightKg, profile.m_loadKg, speed, grade)) *
              minutes;
    }
    else
    {
      kcal += (GetCyclingMet(speed) - 1) * profile.m_weightKg * minutes / 60;
    }
  }
  if (!hasWay)
    return {};
  return kcal;
}
}  // namespace wearable
