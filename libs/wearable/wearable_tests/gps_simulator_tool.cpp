// Positions with the GPS's drift along a way, for the watch simulator: the waypoints of
// `xcrun simctl location <device> start`, made by the same simulation as the guidance tests (gps_simulator).
//
// wearable_gps_simulator [--noise M] [--seed N] [--step M] [--detour FROM,LENGTH,OFFSET]... LAT,LON LAT,LON...
//
// Prints "LAT,LON LAT,LON ..." to pass to simctl, which moves along them at its own --speed.

#include "wearable/wearable_tests/gps_simulator.hpp"

#include "geometry/mercator.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{
int Usage()
{
  std::fprintf(stderr,
               "Usage: wearable_gps_simulator [--noise M] [--seed N] [--step M] [--detour FROM,LENGTH,OFFSET]... "
               "LAT,LON LAT,LON...\n");
  return 1;
}
}  // namespace

int main(int argc, char ** argv)
{
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 5;
  std::vector<wearable_tests::Detour> detours;
  std::vector<m2::PointD> line;
  for (int i = 1; i < argc; ++i)
  {
    std::string const arg = argv[i];
    bool const hasValue = i + 1 < argc;
    if (arg == "--noise" && hasValue)
      simulation.m_noiseMeters = std::atof(argv[++i]);
    else if (arg == "--seed" && hasValue)
      simulation.m_seed = static_cast<uint32_t>(std::atoi(argv[++i]));
    else if (arg == "--step" && hasValue)
      simulation.m_stepMeters = std::atof(argv[++i]);
    else if (arg == "--detour" && hasValue)
    {
      wearable_tests::Detour detour;
      if (std::sscanf(argv[++i], "%lf,%lf,%lf", &detour.m_fromMeters, &detour.m_lengthMeters, &detour.m_offsetMeters) !=
          3)
        return Usage();
      detours.push_back(detour);
    }
    else
    {
      double lat = 0, lon = 0;
      if (std::sscanf(argv[i], "%lf,%lf", &lat, &lon) != 2)
        return Usage();
      line.push_back(mercator::FromLatLon(lat, lon));
    }
  }
  if (line.size() < 2)
    return Usage();

  // The speed only sets the fixes' times; simctl moves at its own.
  auto const fixes = wearable_tests::Simulate(line, 1.4, simulation, detours);
  for (size_t i = 0; i < fixes.size(); ++i)
    std::printf("%s%.6f,%.6f", i == 0 ? "" : " ", fixes[i].m_latitude, fixes[i].m_longitude);
  std::printf("\n");
  return 0;
}
