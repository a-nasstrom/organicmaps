#pragma once

#include "routing/vehicle_mask.hpp"

#include "geometry/point2d.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace wearable
{
class RouteBuilder;

// The climb asked of a round trip.
enum class LoopClimb
{
  Any,
  Flatter,
  Hilly
};

// What it should go along more: RouteComposition's trails or its paved surfaces.
enum class LoopSurface
{
  Any,
  Trails,
  Paved
};

std::string DebugPrint(LoopClimb climb);
std::string DebugPrint(LoopSurface surface);

// A round trip to look for: from the start back to it, about this long.
struct LoopRequest
{
  // Pedestrian or Bicycle.
  routing::VehicleType m_type = routing::VehicleType::Pedestrian;
  m2::PointD m_start;  // mercator
  double m_lengthMeters = 10000;
  LoopClimb m_climb = LoopClimb::Any;
  LoopSurface m_surface = LoopSurface::Any;
  // Where the loop should lie from the start: a side of the world, 0 the north, then clockwise by 45°, or towards a
  // point, which comes first; any without both.
  std::optional<int> m_side;
  std::optional<m2::PointD> m_towards;  // mercator
};

struct LoopRoute
{
  // Between the start and the finish, which is the start: the route goes through them in this order.
  std::vector<m2::PointD> m_waypoints;
  // The road the route takes at each waypoint, as its turn notices name it; empty where it has no name.
  std::vector<std::string> m_waypointNames;
  double m_lengthMeters = 0;
  uint32_t m_ascentMeters = 0;
  // From 1 (easy) to 5 by GetHikingGrade or GetCyclingGrade.
  int m_grade = 0;
  // Of the way, by RouteComposition.
  double m_trailShare = 0;
  double m_pavedShare = 0;
  // Of the length, how much goes a second time along the same way, as a spur there and back.
  double m_repeatedShare = 0;
  // Where the loop lies from the start, radians clockwise from the north: towards the middle of its way.
  double m_bearing = 0;
  // The way, a few dozen points evenly along it from the start: to draw the loop's shape.
  std::vector<m2::PointD> m_outline;
};

// Round trips of a given length where no trail fits: a loop through points on a circle
// that passes the start, built by the router, its radius corrected by the length found, in several
// directions from the start; graded by the published difficulty of a hike or a ride (elevation_profile.hpp).
class LoopGenerator
{
public:
  // Called after each route built with the share of the work done.
  using OnProgress = std::function<void(double share)>;

  explicit LoopGenerator(RouteBuilder & builder);

  // The loops found, the best first (GetPenalty), none off the length by more than a quarter. Takes seconds, as each
  // try is a route; RouteBuilder::Cancel stops it. Empty if none was built.
  std::vector<LoopRoute> Generate(LoopRequest const & request, size_t maxCount, OnProgress const & onProgress = {});

  // Lower is better: near to the length, repeating little of the way, and with the climb and the surface asked. These
  // only rank what was found: the router is the same.
  static double GetPenalty(LoopRequest const & request, LoopRoute const & loop);
  // The waypoints of a loop of this size towards the bearing (radians clockwise from the north): three
  // corners of a square in a circle of the radius that passes the start, the fourth corner.
  static std::vector<m2::PointD> GetWaypoints(m2::PointD const & start, double radiusMeters, double bearing);
  // Of the line's length, how much goes along a segment gone before, in either direction.
  static double GetRepeatedShare(std::vector<m2::PointD> const & line);
  // Of the outline's points, how many are within the distance of the line.
  static double GetNearShare(std::vector<m2::PointD> const & outline, std::vector<m2::PointD> const & line,
                             double maxMeters);
  // From the start towards the middle of the line's way (its points weighted by the length around them),
  // radians clockwise from the north in [0, 2π).
  static double GetBearing(m2::PointD const & start, std::vector<m2::PointD> const & line);
  // From the start to a point, as above.
  static double GetBearing(m2::PointD const & start, m2::PointD const & to);
  // The one asked, radians clockwise from the north.
  static std::optional<double> GetWantedBearing(LoopRequest const & request);
  // The directions to try: around the one asked, or all around.
  static std::vector<double> GetBearings(std::optional<double> const & bearing);
  // Points evenly along the line, its ends included.
  static std::vector<m2::PointD> GetOutline(std::vector<m2::PointD> const & line, size_t count);

private:
  RouteBuilder & m_builder;
};
}  // namespace wearable
