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
//   Exerc 43(8), 2011) by speed;
// - a load carried on foot (a backpack): its cost on top of the body's, by Pandolf K.B., Givoni B., Goldman R.F.,
//   "Predicting energy expenditure with loads while standing or walking very slowly", J Appl Physiol 43(4), 1977:
//   the equation with the load less the same without it, 2 (W + L) (L / W)^2 + eta L (1.5 V^2 + 0.35 V G) watts.
// Active means above rest, as the watch's Active Energy: 1 MET (3.5 ml O2/kg/min, about 1 kcal/kg/h) is
// taken off.
class WorkoutEnergy
{
public:
  enum class Activity
  {
    OnFoot,
    Cycling,
  };

  enum class Sex
  {
    Unknown,
    Female,
    Male,
  };

  // From the user's health data; 0 or Unknown when not known. The load is the user's setting for the workout (fixed at
  // its start, journaled): 0 for none; a ride ignores it.
  struct Profile
  {
    double m_weightKg = 0;
    double m_ageYears = 0;
    Sex m_sex = Sex::Unknown;
    double m_loadKg = 0;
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

  // Kilocalories; nothing without the weight or without any way done.
  static std::optional<double> GetActiveKcal(Activity activity, Profile const & profile,
                                             std::vector<Segment> const & segments);

  // Per minute, for one stretch; exposed for the tests.
  static double GetKeytelKcalPerMinute(Profile const & profile, double heartRate);
  static double GetAcsmOnFootKcalPerMinute(double weightKg, double metersPerSecond, double grade);
  // The load's cost on foot above the body's (Pandolf et al. 1977 with the load less without it); 0 without a load.
  static double GetLoadKcalPerMinute(double weightKg, double loadKg, double metersPerSecond, double grade);
  static double GetCyclingMet(double metersPerSecond);
};
}  // namespace wearable
