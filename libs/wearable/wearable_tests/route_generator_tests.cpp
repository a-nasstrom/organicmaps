#include "testing/testing.hpp"

#include "wearable/place_search.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_generator.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/math.hpp"
#include "base/timer.hpp"

#include <cstdlib>

namespace route_generator_tests
{
using namespace wearable;

UNIT_TEST(LoopGenerator_Waypoints)
{
  auto const start = mercator::FromLatLon(46.61, 13.85);
  double constexpr kRadius = 1000;
  for (double const bearing : {0.0, math::pi / 3, math::pi})
  {
    auto const waypoints = LoopGenerator::GetWaypoints(start, kRadius, bearing);
    TEST_EQUAL(waypoints.size(), 3, ());
    // A square in the circle: its sides are the radius times √2, its diagonal through the start twice it.
    std::vector<m2::PointD> corners = {start, waypoints[0], waypoints[1], waypoints[2], start};
    for (size_t i = 1; i < corners.size(); ++i)
      TEST_ALMOST_EQUAL_ABS(mercator::DistanceOnEarth(corners[i - 1], corners[i]), kRadius * std::sqrt(2.0), 5.0, (i));
    TEST_ALMOST_EQUAL_ABS(mercator::DistanceOnEarth(start, waypoints[1]), 2 * kRadius, 5.0, ());
  }
  // Towards the north the farthest corner is to the north of the start.
  auto const north = LoopGenerator::GetWaypoints(start, kRadius, 0);
  TEST_GREATER(north[1].y, start.y, ());
  TEST_ALMOST_EQUAL_ABS(north[1].x, start.x, 1e-9, ());
}

UNIT_TEST(LoopGenerator_RepeatedShare)
{
  m2::PointD const a(0, 0), b(0, 0.001), c(0.001, 0.001), d(0.001, 0);
  TEST_EQUAL(LoopGenerator::GetRepeatedShare({}), 0, ());
  // A loop repeats nothing; there and back repeats half.
  TEST_ALMOST_EQUAL_ABS(LoopGenerator::GetRepeatedShare({a, b, c, d, a}), 0.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(LoopGenerator::GetRepeatedShare({a, b, c, b, a}), 0.5, 1e-6, ());
  // A spur on a loop: the side to d and back.
  TEST_ALMOST_EQUAL_ABS(LoopGenerator::GetRepeatedShare({a, b, c, d, c, b, a}), 0.5, 1e-6, ());
}

// Not a test: how long and how good the loops are on a real map, given by OMIM_LOOP_MAP as the path to an
// .mwm and its maps' directory; skipped without it.
UNIT_TEST(LoopGenerator_RealMap)
{
  char const * path = std::getenv("OMIM_LOOP_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  LoopGenerator generator(builder);

  // Villach, by the Drau, for a walk; Klagenfurt for a ride.
  for (auto const type : {routing::VehicleType::Pedestrian, routing::VehicleType::Bicycle})
  {
    auto const start = type == routing::VehicleType::Bicycle ? mercator::FromLatLon(46.6247, 14.3053)
                                                             : mercator::FromLatLon(46.6141, 13.8466);
    for (int const grade : {1, 3, 5})
    {
      LoopRequest request;
      request.m_type = type;
      request.m_start = start;
      request.m_lengthMeters = type == routing::VehicleType::Bicycle ? 30000 : 10000;
      request.m_grade = grade;
      base::Timer timer;
      auto const loops = generator.Generate(request, 3);
      LOG(LINFO, ("type", type, "grade", grade, "seconds", timer.ElapsedSeconds(), "loops", loops.size()));
      for (auto const & loop : loops)
      {
        std::vector<std::string> names;
        for (size_t i = 0; i < loop.m_waypoints.size(); ++i)
          names.push_back(loop.m_waypointNames[i].empty()
                              ? "~" + GetNameNear(framework.GetDataSource(), loop.m_waypoints[i])
                              : loop.m_waypointNames[i]);
        LOG(LINFO, ("  length", loop.m_lengthMeters, "ascent", loop.m_ascentMeters, "grade", loop.m_grade, "repeated",
                    loop.m_repeatedShare, "points", names));
      }
      TEST(!loops.empty(), ());
    }
  }
}
}  // namespace route_generator_tests
