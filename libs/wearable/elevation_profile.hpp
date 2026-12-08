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
  geometry::Altitude m_minAltitude = 0;
  geometry::Altitude m_maxAltitude = 0;

  bool IsEmpty() const { return m_altitudes.empty(); }
};

// Empty when fewer than two points have heights.
ElevationProfile MakeElevationProfile(std::vector<geometry::PointWithAltitude> const & line, size_t maxPoints);
ElevationProfile MakeElevationProfile(routing::Route const & route, size_t maxPoints);

// How hard a whole route is by its length and ascent, in five grades from 1, the easiest, to 5.

// A hike, by the U.S. National Park Service's hiking difficulty rating (Shenandoah National Park):
// sqrt(2 * elevation gain in feet * length in miles); its classes easiest (under 50), moderate (50-100),
// moderately strenuous (100-150), strenuous (150-200) and very strenuous (200 and more).
double GetHikingDifficultyRating(double lengthMeters, double ascentMeters);
int GetHikingGrade(double lengthMeters, double ascentMeters);

// A ride, by British Cycling Grading of sportives (2013): length in km * total climb in km, its grades 1 to 5
// at about 100, 200, 300 and 450 (the bands of its chart).
double GetCyclingDifficultyScore(double lengthMeters, double ascentMeters);
int GetCyclingGrade(double lengthMeters, double ascentMeters);

// From the start of the line to its place nearest to the point, to mark the point on the line's chart.
double GetDistanceAlong(std::vector<geometry::PointWithAltitude> const & line, m2::PointD const & point);
}  // namespace wearable
