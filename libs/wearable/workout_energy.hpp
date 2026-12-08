#pragma once

#include <optional>
#include <vector>

namespace wearable
{
// Active energy of a workout when the watch does not measure it, from the user's body and the way done,
// by published equations only:
// - with the heart rate: Keytel L.R. et al., "Prediction of energy expenditure from heart rate monitoring
//   during submaximal exercise", J Sports Sci 23(3), 2005, the equations without VO2max;
// - walking and running: the ACSM metabolic equations (ACSM's Guidelines for Exercise Testing and
//   Prescription, 11th ed., 2021) by speed and grade;
// - cycling: the MET values of the Compendium of Physical Activities (Ainsworth B.E. et al., Med Sci Sports
//   Exerc 43(8), 2011) by speed.
// Active means above rest, as the watch's Active Energy: 1 MET (3.5 ml O2/kg/min, about 1 kcal/kg/h) is
// taken off. Driving is not estimated.
class WorkoutEnergy
{
public:
  enum class Activity
  {
    OnFoot,
    Cycling,
    Driving,
  };

  enum class Sex
  {
    Unknown,
    Female,
    Male,
  };

  // From the user's health data; 0 or Unknown when not known.
  struct Profile
  {
    double m_weightKg = 0;
    double m_ageYears = 0;
    Sex m_sex = Sex::Unknown;
  };

  // The way between two samples of the workout.
  struct Segment
  {
    double m_seconds = 0;
    double m_meters = 0;
    // Up is positive.
    double m_climbMeters = 0;
    // Beats per minute; 0 when not measured.
    double m_heartRate = 0;
  };

  // Kilocalories; nothing without the weight, for driving, or without any way done.
  static std::optional<double> GetActiveKcal(Activity activity, Profile const & profile,
                                             std::vector<Segment> const & segments);

  // Per minute, for one stretch; exposed for the tests.
  static double GetKeytelKcalPerMinute(Profile const & profile, double heartRate);
  static double GetAcsmOnFootKcalPerMinute(double weightKg, double metersPerSecond, double grade);
  static double GetCyclingMet(double metersPerSecond);
};
}  // namespace wearable
