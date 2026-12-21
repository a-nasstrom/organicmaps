#pragma once

#include "geometry/point2d.hpp"
#include "geometry/point_with_altitude.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace routing
{
class Route;
}  // namespace routing

namespace wearable
{
// The heights along a route or a track for its chart, with the totals the phone shows.
struct ElevationProfile
{
  // The chart: distances from the start and heights, at most the requested number of points.
  std::vector<double> m_distancesMeters;
  std::vector<geometry::Altitude> m_altitudes;
  // As the phone counts them (ElevationInfo with kDefThresholdMWM): changes under 5 m are noise.
  uint32_t m_ascentMeters = 0;
  uint32_t m_descentMeters = 0;
  // The climb from the start to each point of the chart, filtered once at full resolution as m_ascentMeters is (its
  // last value): every climb along the route is told from it, between two places or left (D1, watchos F11).
  std::vector<double> m_cumAscentMeters;
  geometry::Altitude m_minAltitude = 0;
  geometry::Altitude m_maxAltitude = 0;

  bool IsEmpty() const { return m_altitudes.empty(); }
};

// Empty when fewer than two points have heights.
ElevationProfile MakeElevationProfile(std::vector<geometry::PointWithAltitude> const & line, size_t maxPoints);
// `level`, when given, tells of each route segment whether it is on a bridge or in a tunnel: the terrain's
// heights under a bridge or over a tunnel are not the way's, which goes straight between its ends, as
// Valhalla's elevation does. The heights of the maps are sampled from the terrain at each point.
ElevationProfile MakeElevationProfile(routing::Route const & route, size_t maxPoints,
                                      std::vector<bool> const & level = {});

// The climb between two distances along a profile (its m_distancesMeters and m_cumAscentMeters): cum(to) - cum(from),
// interpolated between the points; 0 backwards.
double GetAscentBetween(std::vector<double> const & distances, std::vector<double> const & cumAscent, double from,
                        double to);
// The climb left from a distance along a profile to its end: the total less what was climbed.
double GetAscentLeft(std::vector<double> const & distances, std::vector<double> const & cumAscent, double passed);

// How hard a whole route is by its length and ascent, in five grades from 1, the easiest, to 5.

// A hike, by the U.S. National Park Service's hiking difficulty rating (Shenandoah National Park):
// sqrt(2 * elevation gain in feet * length in miles); its classes easiest (under 50), moderate (50-100),
// moderately strenuous (100-150), strenuous (150-200) and very strenuous (200 and more).
double GetHikingDifficultyRating(double lengthMeters, double ascentMeters);
int GetHikingGrade(double lengthMeters, double ascentMeters);
// How far the hike is from the grade's class, in widths of the first class (50); 0 in it.
double GetHikingGradeDistance(double lengthMeters, double ascentMeters, int grade);

// A ride, by British Cycling Grading of sportives (2013): length in km * total climb in km, its grades 1 to 5
// at about 100, 200, 300 and 450 (the bands of its chart).
double GetCyclingDifficultyScore(double lengthMeters, double ascentMeters);
int GetCyclingGrade(double lengthMeters, double ascentMeters);
// How far the ride is from the grade's band, in widths of the first band (100); 0 in it.
double GetCyclingGradeDistance(double lengthMeters, double ascentMeters, int grade);

// How steep a stretch is, from 1 (easy) to 5, to color the elevation chart; `grade` is rise over run, up
// positive.
// On foot by Tobler's hiking function (W. Tobler, 1993): walking speed 6 * exp(-3.5 * |grade + 0.05|) km/h,
// graded by its share of the fastest speed (gently downhill) at 0.7, 0.5, 0.35 and 0.2: about 5, 15, 25
// and 41% uphill, and 15, 25, 35 and 51% downhill.
int GetHikingSlopeGrade(double grade);
// By bicycle by the gradient bands of cycling climb profiles at 3, 6, 9 and 12% uphill; downhill is easy.
int GetCyclingSlopeGrade(double grade);

// From the start of the line to its place nearest to the point, to mark the point on the line's chart.
double GetDistanceAlong(std::vector<geometry::PointWithAltitude> const & line, m2::PointD const & point);
}  // namespace wearable
