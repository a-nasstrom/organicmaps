#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace wearable
{
// A climb of a route, as the climbing apps show them (Garmin ClimbPro, Wahoo Summit): from its foot to its top.
struct Climb
{
  double m_startMeters = 0;
  double m_endMeters = 0;
  double m_startAltitude = 0;
  double m_endAltitude = 0;

  double GetLength() const { return m_endMeters - m_startMeters; }
  double GetHeight() const { return m_endAltitude - m_startAltitude; }
  // Rise over run, as the elevation chart's grades take it.
  double GetGrade() const { return GetLength() > 0 ? GetHeight() / GetLength() : 0; }
};

namespace route_climbs
{
enum class Activity
{
  // Walking and hiking: short steep climbs count too.
  Foot,
  Bicycle
};

// By bicycle, Garmin ClimbPro's "All climbs": at least 500 m at an average grade of at least 3% (its score,
// length in meters times grade in percent, then at least 1500).
double constexpr kBicycleMinLength = 500;
double constexpr kMinGrade = 0.03;
// On foot, Wahoo Summit's climbs after its revision for shorter, steeper ones (as DC Rainmaker reports them,
// Wahoo gives no figures): from 400 m at 3% down to 250 m at 7% and steeper.
double constexpr kFootMinLengthAtMinGrade = 400;
double constexpr kFootMinLength = 250;
double constexpr kFootSteepGrade = 0.07;
// Our choices: a dip within a climb does not end it while under 10 m or a fifth of the height climbed (the
// heights of the maps' terrain wobble, and ClimbPro keeps a climb over short descents too); 1 km without a new
// top ends it; its foot is moved up past a gentle start, so that a flat approach does not hide a steep climb.
double constexpr kMinDipMeters = 10;
double constexpr kDipShare = 0.2;
double constexpr kMaxStallMeters = 1000;
double constexpr kStartStretchMeters = 100;
// The heights are smoothed over 100 m to find the climbs (our choice, as the sports apps smooth the GPS and the
// terrain's heights); the top is then the highest of the true heights near it.
double constexpr kSmoothMeters = 100;
// A rise too gentle on the whole is parted at its flattest 300 m when these rise less than the least grade, and
// its sides are climbs if steep and long enough (our choice: a long drag on foot often has steep parts that
// tire, which ClimbPro, keeping one climb over flats, misses).
double constexpr kSplitMeters = 300;

// The shortest climb at a grade.
double GetMinLength(Activity activity, double grade);

// The climbs of an elevation profile, distances from the start increasing, in their order.
std::vector<Climb> GetClimbs(std::vector<double> const & distances, std::vector<double> const & altitudes,
                             Activity activity);

// The climb at a distance along the route, its foot included.
std::optional<size_t> GetClimbAt(std::vector<Climb> const & climbs, double routeMeters);
}  // namespace route_climbs
}  // namespace wearable
