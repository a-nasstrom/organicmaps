#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class DataSource;

namespace routing
{
class NumMwmIds;
class Route;
}  // namespace routing

namespace wearable
{
// What a route goes along, as route planners tell it before the start: its surfaces and kinds of ways, in
// meters.
struct RouteComposition
{
  // The map's road surface classes (psurface, from OSM's surface, smoothness and tracktype).
  enum class Surface
  {
    PavedGood,
    PavedBad,
    UnpavedGood,
    UnpavedBad,
    Count
  };

  // The kinds of ways, as the map's highway types group them.
  enum class Way
  {
    // Motorways to unclassified roads.
    Road,
    // Residential, living and service streets.
    Street,
    // Footways, pedestrian streets and steps.
    Footway,
    Cycleway,
    // Tracks: field and forest roads.
    Track,
    // Paths and bridleways.
    Path,
    // Ferries and what the route builds between the roads.
    Other,
    Count
  };

  std::array<double, static_cast<size_t>(Surface::Count)> m_surfaceMeters{};
  std::array<double, static_cast<size_t>(Way::Count)> m_wayMeters{};
  // Of them by trails (IsTrail).
  double m_trailMeters = 0;

  double GetTotalMeters() const;
  // Of the whole way, 0 of an empty one.
  double GetTrailShare() const;
  // By both the paved surfaces.
  double GetPavedShare() const;

  // A road by its types' names, as the classificator reads them ("highway-track", "psurface-unpaved_good").
  // Without a surface mapped (our choice, by what such ways mostly are): tracks and paths unpaved, the rest
  // paved.
  static Surface GetSurface(std::vector<std::string> const & types);
  static Way GetWay(std::vector<std::string> const & types);
  // A track or a path without pavement: a forest track is a trail, a path of asphalt is not.
  static bool IsTrail(std::vector<std::string> const & types);
};

std::string DebugPrint(RouteComposition::Surface surface);
std::string DebugPrint(RouteComposition::Way way);

// Of the route's roads, read from the maps: `numMwmIds` are those the route was built with.
RouteComposition GetRouteComposition(routing::Route const & route, DataSource const & dataSource,
                                     routing::NumMwmIds const & numMwmIds);

// Whether each segment of the route is on a bridge or in a tunnel, by its road's types; for the heights,
// which the maps sample from the terrain under them.
std::vector<bool> GetBridgesAndTunnels(routing::Route const & route, DataSource const & dataSource,
                                       routing::NumMwmIds const & numMwmIds);

// The segments of the route's line over the ground, off any way, by the indices of their first points: from the start
// or a stop to the first way, from the last one to a stop or the finish. Shorter than kMinGroundMeters they are not
// told: less than one dash on the map. None for a line along no roads at all: a track, the ruler.
double constexpr kMinGroundMeters = 5;
std::vector<uint32_t> GetGroundSegments(routing::Route const & route);

// A road's types by their names: a bridge or a tunnel ("highway-secondary-bridge", "highway-path-tunnel").
bool IsBridgeOrTunnel(std::vector<std::string> const & types);
}  // namespace wearable
