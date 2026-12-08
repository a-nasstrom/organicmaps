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

// How hard a hike is, by the U.S. National Park Service's hiking difficulty rating (Shenandoah National
// Park): sqrt(2 * elevation gain in feet * length in miles). Its classes are joined into three, as a traffic
// light: under 50 the easiest; 50 to 150 moderate and moderately strenuous; from 150 strenuous and very
// strenuous.
enum class HikingDifficulty
{
  Easy,
  Moderate,
  Hard,
};

double GetHikingDifficultyRating(double lengthMeters, double ascentMeters);
HikingDifficulty GetHikingDifficulty(double lengthMeters, double ascentMeters);
std::string DebugPrint(HikingDifficulty difficulty);

// From the start of the line to its place nearest to the point, to mark the point on the line's chart.
double GetDistanceAlong(std::vector<geometry::PointWithAltitude> const & line, m2::PointD const & point);
}  // namespace wearable
