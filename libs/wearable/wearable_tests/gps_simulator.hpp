#pragma once

#include "platform/location.hpp"

#include "geometry/point2d.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace routing
{
class Route;
}  // namespace routing

namespace wearable_tests
{
// Positions of a walk, a ride or a drive along a line, as the watch's GPS gives them, for tests of the
// guidance over a whole route (after Ferrostar's simulation): at the route's own speed, a fix every few
// meters as the saving GPS gives them, with seeded noise that wanders as the GPS's error does, dropouts
// and detours off the line.
struct GpsSimulation
{
  // Meters between the fixes: 20 for the saving GPS, 5 for the precise one.
  double m_stepMeters = 20;
  // Meters a second; the route's own speed when not set.
  std::optional<double> m_speedMps;
  // The largest error to the sides, in meters, drifting over some 100 m; 0 for exact positions.
  double m_noiseMeters = 0;
  uint32_t m_seed = 1;
  // The accuracy the fixes tell.
  double m_accuracyMeters = 5;
  // Fixes left out, each with this share, as under trees or between buildings.
  double m_dropoutShare = 0;
};

// A detour off the line: from `m_fromMeters` along it, `m_lengthMeters` long, `m_offsetMeters` to the right.
struct Detour
{
  double m_fromMeters = 0;
  double m_lengthMeters = 0;
  double m_offsetMeters = 0;
};

// The fixes along the line (mercator), from its start to its end, with the course and speed set as the
// watch's GPS sets them when moving.
std::vector<location::GpsInfo> Simulate(std::vector<m2::PointD> const & line, double speedMps,
                                        GpsSimulation const & simulation, std::vector<Detour> const & detours = {});
// Along the route's line at its own average speed, unless the simulation sets one.
std::vector<location::GpsInfo> Simulate(routing::Route const & route, GpsSimulation const & simulation,
                                        std::vector<Detour> const & detours = {});
}  // namespace wearable_tests
