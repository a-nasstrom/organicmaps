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

#include <cmath>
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

UNIT_TEST(LoopGenerator_NearShare)
{
  auto const start = mercator::FromLatLon(46.61, 13.85);
  auto const east = [&start](double meters, double north) { return mercator::GetSmPoint(start, meters, north); };
  std::vector<m2::PointD> const line = {start, east(1000, 0)};
  TEST_EQUAL(LoopGenerator::GetNearShare({}, line, 75), 0, ());
  // A street alongside 50 m away is the same way; 200 m away another.
  TEST_ALMOST_EQUAL_ABS(LoopGenerator::GetNearShare({east(0, 50), east(500, 50), east(1000, 50)}, line, 75), 1.0, 1e-9,
                        ());
  TEST_ALMOST_EQUAL_ABS(LoopGenerator::GetNearShare({east(0, 200), east(500, 200), east(1000, 200)}, line, 75), 0.0,
                        1e-9, ());
  // Half of it along, half away.
  TEST_ALMOST_EQUAL_ABS(
      LoopGenerator::GetNearShare({east(100, 0), east(400, 10), east(600, 500), east(900, 800)}, line, 75), 0.5, 1e-9,
      ());
}

UNIT_TEST(LoopGenerator_Bearing)
{
  auto const start = mercator::FromLatLon(46.61, 13.85);
  for (double const bearing : {0.0, math::pi / 4, math::pi, 1.75 * math::pi})
  {
    auto waypoints = LoopGenerator::GetWaypoints(start, 1000, bearing);
    std::vector<m2::PointD> line = {start};
    line.insert(line.end(), waypoints.begin(), waypoints.end());
    line.push_back(start);
    double const found = LoopGenerator::GetBearing(start, line);
    TEST(found >= 0 && found < 2 * math::pi, (found));
    TEST_ALMOST_EQUAL_ABS(std::remainder(found - bearing, 2 * math::pi), 0.0, 0.01, (bearing, found));
  }
  // The middle of the way, not of the points: many points on a short curvy side do not pull it there.
  m2::PointD const s(0, 0);
  std::vector<m2::PointD> line = {s, {0.01, 0}, {0.01, 0.01}};
  for (int i = 1; i <= 50; ++i)
    line.push_back({0.01 - 0.0002 * i, 0.01});
  line.push_back(s);
  TEST_ALMOST_EQUAL_ABS(LoopGenerator::GetBearing(s, line), math::pi / 4, 0.05, ());
}

UNIT_TEST(LoopGenerator_Bearings)
{
  TEST_EQUAL(LoopGenerator::GetBearings({}).size(), 6, ());
  auto const east = LoopGenerator::GetBearings(math::pi / 2);
  TEST_EQUAL(east.size(), 3, ());
  TEST_ALMOST_EQUAL_ABS(east[0], math::pi / 2, 1e-9, ());
  // Around it on both sides, within a general direction.
  for (double const bearing : east)
    TEST_LESS_OR_EQUAL(std::abs(bearing - math::pi / 2), math::pi / 4, ());
}

UNIT_TEST(LoopGenerator_Outline)
{
  std::vector<m2::PointD> const line = {{0, 0}, {0, 1}, {0, 1.5}, {0, 4}, {3, 4}};
  TEST_EQUAL(LoopGenerator::GetOutline(line, 10), line, ());
  auto const outline = LoopGenerator::GetOutline(line, 3);
  // Its ends kept, the middle half the way along.
  TEST_EQUAL(outline.size(), 3, ());
  TEST(outline.front().EqualDxDy(line.front(), 1e-9), ());
  TEST(outline.back().EqualDxDy(line.back(), 1e-9), ());
  TEST(outline[1].EqualDxDy(m2::PointD(0, 3.5), 1e-9), (outline[1]));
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
      // Real choices: each near the length, none going mostly the way of another.
      for (size_t i = 0; i < loops.size(); ++i)
      {
        TEST_LESS_OR_EQUAL(std::abs(loops[i].m_lengthMeters - request.m_lengthMeters), 0.25 * request.m_lengthMeters,
                           ());
        for (size_t j = 0; j < i; ++j)
        {
          double const near = LoopGenerator::GetNearShare(loops[i].m_outline, loops[j].m_outline, 100);
          LOG(LINFO, ("  near", i, j, near));
          TEST_LESS_OR_EQUAL(near, 0.6, (i, j));
        }
      }
    }

    // A general direction kept: to the south and to the east.
    for (double const bearing : {math::pi, math::pi / 2})
    {
      LoopRequest request;
      request.m_type = type;
      request.m_start = start;
      request.m_lengthMeters = type == routing::VehicleType::Bicycle ? 30000 : 10000;
      request.m_bearing = bearing;
      auto const loops = generator.Generate(request, 3);
      LOG(LINFO, ("type", type, "bearing", bearing, "loops", loops.size()));
      TEST(!loops.empty(), ());
      for (auto const & loop : loops)
      {
        double const off = std::abs(std::remainder(loop.m_bearing - bearing, 2 * math::pi));
        LOG(LINFO,
            ("  length", loop.m_lengthMeters, "ascent", loop.m_ascentMeters, "bearing", loop.m_bearing, "off", off));
        TEST_LESS(off, math::pi / 3, (loop.m_bearing));
      }
    }
  }

  // Two of three variants walking east in Klagenfurt went along neighbouring streets: other ways now.
  LoopRequest request;
  request.m_start = mercator::FromLatLon(46.6257, 14.2900);
  request.m_grade = 3;
  request.m_bearing = math::pi / 2;
  auto const loops = generator.Generate(request, 3);
  for (size_t i = 0; i < loops.size(); ++i)
  {
    LOG(LINFO, ("east", loops[i].m_lengthMeters, loops[i].m_ascentMeters));
    for (size_t j = 0; j < i; ++j)
    {
      double const near = LoopGenerator::GetNearShare(loops[i].m_outline, loops[j].m_outline, 75);
      LOG(LINFO, ("  near", i, j, near));
      TEST_LESS_OR_EQUAL(near, 0.6, (i, j));
    }
  }
}
}  // namespace route_generator_tests
