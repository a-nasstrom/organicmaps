#include "testing/testing.hpp"

#include "wearable/place_search.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_generator.hpp"
#include "wearable/wearable_framework.hpp"

#include "routing/route.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/math.hpp"
#include "base/timer.hpp"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <thread>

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

UNIT_TEST(LoopGenerator_WantedBearing)
{
  auto const start = mercator::FromLatLon(46.61, 13.85);
  LoopRequest request;
  request.m_start = start;
  TEST(!LoopGenerator::GetWantedBearing(request), ());
  for (int side = 0; side < 8; ++side)
  {
    request.m_side = side;
    TEST_ALMOST_EQUAL_ABS(*LoopGenerator::GetWantedBearing(request), side * math::pi / 4, 1e-9, ());
  }
  // The point comes first, however far it is.
  for (double const meters : {500.0, 100000.0})
  {
    request.m_towards = mercator::GetSmPoint(start, meters, meters);
    TEST_ALMOST_EQUAL_ABS(*LoopGenerator::GetWantedBearing(request), math::pi / 4, 0.02, (meters));
    request.m_towards = mercator::GetSmPoint(start, -meters, 0);
    TEST_ALMOST_EQUAL_ABS(*LoopGenerator::GetWantedBearing(request), 1.5 * math::pi, 0.02, (meters));
  }
}

UNIT_TEST(LoopGenerator_Penalty)
{
  auto const loop = [](double meters, double ascent, double trails, double repeated = 0)
  {
    LoopRoute loop;
    loop.m_lengthMeters = meters;
    loop.m_ascentMeters = ascent;
    loop.m_trailShare = trails;
    loop.m_pavedShare = 1 - trails;
    loop.m_repeatedShare = repeated;
    return loop;
  };
  LoopRequest any;
  any.m_lengthMeters = 10000;
  auto const isBetter = [](LoopRequest const & request, LoopRoute const & a, LoopRoute const & b)
  { return LoopGenerator::GetPenalty(request, a) < LoopGenerator::GetPenalty(request, b); };

  auto const flat = loop(11000, 50, 0.1), hilly = loop(11000, 400, 0.1), trails = loop(11000, 50, 0.8);
  // Without a wish only the length and the repeated way tell.
  TEST_ALMOST_EQUAL_ABS(LoopGenerator::GetPenalty(any, flat), LoopGenerator::GetPenalty(any, hilly), 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(LoopGenerator::GetPenalty(any, flat), LoopGenerator::GetPenalty(any, trails), 1e-9, ());
  TEST(isBetter(any, loop(10000, 400, 0.1), flat), ());
  TEST(isBetter(any, loop(9500, 50, 0.1), flat), ("Shorter or longer alike"));
  TEST(isBetter(any, flat, loop(11000, 50, 0.1, 0.3)), ());

  auto request = any;
  request.m_climb = LoopClimb::Flatter;
  TEST(isBetter(request, flat, hilly), ());
  request.m_climb = LoopClimb::Hilly;
  TEST(isBetter(request, hilly, flat), ());
  // By the climb of a kilometer, not of the whole way.
  TEST(isBetter(request, loop(9000, 360, 0), loop(11000, 380, 0)), ());

  request = any;
  request.m_surface = LoopSurface::Trails;
  TEST(isBetter(request, trails, flat), ());
  request.m_surface = LoopSurface::Paved;
  TEST(isBetter(request, flat, trails), ());
  // Both wishes at once.
  request.m_climb = LoopClimb::Hilly;
  TEST(isBetter(request, hilly, flat), ());
  TEST(isBetter(request, hilly, loop(11000, 400, 0.8)), ());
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

// The road graph kept during a search changes nothing: its loops are those of routes built each by a new builder. On
// the map given by OMIM_LOOP_MAP (Carinthia), over the border too with OMIM_LOOP_NEIGHBOUR (Slovenia West).
UNIT_TEST(LoopGenerator_KeptGraph)
{
  WearableFramework framework({});
  std::vector<std::string> countries;
  for (auto const * variable : {"OMIM_LOOP_MAP", "OMIM_LOOP_NEIGHBOUR"})
  {
    char const * path = std::getenv(variable);
    if (!path)
      break;
    TEST(framework.RegisterMap(path), ());
    std::string name = path;
    base::GetNameFromFullPath(name);
    base::GetNameWithoutExt(name);
    countries.push_back(name);
  }
  if (countries.empty())
    return;
  auto const start =
      countries.size() == 1 ? mercator::FromLatLon(46.6322, 14.2890) : mercator::FromLatLon(46.5190, 13.7540);
  RouteBuilder builder(framework.GetDataSource());
  builder.SetCountries(countries);
  LoopGenerator generator(builder);

  LoopRequest request;
  request.m_start = start;
  request.m_lengthMeters = 5000;
  for (auto const type : {routing::VehicleType::Pedestrian, routing::VehicleType::Bicycle})
  {
    request.m_type = type;
    auto const loops = generator.Generate(request, 6);
    TEST(!loops.empty(), (type));
    for (auto const & loop : loops)
    {
      std::vector<m2::PointD> points = {start};
      points.insert(points.end(), loop.m_waypoints.begin(), loop.m_waypoints.end());
      points.push_back(start);
      RouteBuilder fresh(framework.GetDataSource());
      fresh.SetCountries(countries);
      std::shared_ptr<routing::Route> route;
      TEST_EQUAL(fresh.Build(type, points, route), routing::RouterResultCode::NoError, ());
      TEST_EQUAL(route->GetTotalDistanceMeters(), loop.m_lengthMeters, (type));
      TEST_EQUAL(LoopGenerator::GetOutline(route->GetPoly().GetPoints(), loop.m_outline.size()), loop.m_outline, ());
    }

    // Cancelled in the middle, and one right after it.
    std::atomic<bool> isDone = false;
    std::thread canceller;
    auto const cancelled = generator.Generate(request, 6, [&](double)
    {
      if (!canceller.joinable())
        canceller = std::thread([&]
        {
          while (!isDone)
            builder.Cancel();
        });
    });
    isDone = true;
    canceller.join();
    TEST(cancelled.empty(), (type));
    auto const again = generator.Generate(request, 6);
    TEST_EQUAL(again.size(), loops.size(), (type));
    for (size_t i = 0; i < loops.size(); ++i)
      TEST_EQUAL(again[i].m_outline, loops[i].m_outline, (type, i));
  }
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

  // Klagenfurt between the hills and the plain, the plain to the east of it, the hills of the Gurktal.
  struct Place
  {
    char const * m_name;
    ms::LatLon m_start;
    std::vector<double> m_onFoot, m_byBicycle;
  };
  std::vector<Place> const places = {{"town", {46.6257, 14.2900}, {5000, 10000, 20000}, {30000, 60000}},
                                     {"flat", {46.6480, 14.4500}, {10000}, {30000}},
                                     {"hills", {46.8140, 13.7930}, {10000}, {30000}}};
  auto const find = [&generator](LoopRequest const & request, std::string const & what)
  {
    base::Timer timer;
    auto const loops = generator.Generate(request, 3);
    LOG(LINFO, (request.m_type, request.m_lengthMeters / 1000, what, "seconds", timer.ElapsedSeconds()));
    TEST(!loops.empty(), (what));
    // Real choices: each near the length, none going mostly the way of another.
    for (size_t i = 0; i < loops.size(); ++i)
    {
      auto const & loop = loops[i];
      LOG(LINFO, ("  length", loop.m_lengthMeters, "ascent", loop.m_ascentMeters, "trails", loop.m_trailShare, "paved",
                  loop.m_pavedShare, "repeated", loop.m_repeatedShare, "points", loop.m_waypointNames));
      TEST_LESS_OR_EQUAL(std::abs(loop.m_lengthMeters - request.m_lengthMeters), 0.25 * request.m_lengthMeters, ());
      for (size_t j = 0; j < i; ++j)
        TEST_LESS_OR_EQUAL(LoopGenerator::GetNearShare(loop.m_outline, loops[j].m_outline, 100), 0.6, (i, j));
    }
    return loops;
  };

  for (auto const & place : places)
  {
    for (auto const type : {routing::VehicleType::Pedestrian, routing::VehicleType::Bicycle})
    {
      for (double const meters : type == routing::VehicleType::Bicycle ? place.m_byBicycle : place.m_onFoot)
      {
        LoopRequest request;
        request.m_type = type;
        request.m_start = mercator::FromLatLon(place.m_start);
        request.m_lengthMeters = meters;
        std::string const name = place.m_name;
        // The first one is what is asked for, no worse than without the wish.
        auto const any = find(request, name + " any").front();
        auto const climb = [](LoopRoute const & loop) { return loop.m_ascentMeters / loop.m_lengthMeters; };
        double constexpr kEps = 1e-9;
        request.m_climb = LoopClimb::Flatter;
        TEST_LESS_OR_EQUAL(climb(find(request, name + " flatter").front()), climb(any) + kEps, ());
        request.m_climb = LoopClimb::Hilly;
        TEST_GREATER_OR_EQUAL(climb(find(request, name + " hilly").front()), climb(any) - kEps, ());
        request.m_climb = LoopClimb::Any;
        request.m_surface = LoopSurface::Trails;
        TEST_GREATER_OR_EQUAL(find(request, name + " trails").front().m_trailShare, any.m_trailShare - kEps, ());
        request.m_surface = LoopSurface::Paved;
        TEST_GREATER_OR_EQUAL(find(request, name + " paved").front().m_pavedShare, any.m_pavedShare - kEps, ());
      }
    }
  }

  // A general direction kept: to the south, and towards a point in the east.
  LoopRequest request;
  request.m_start = mercator::FromLatLon(46.6257, 14.2900);
  request.m_side = 4;
  auto const isTowards = [&](double bearing, std::string const & what)
  {
    for (auto const & loop : find(request, what))
      TEST_LESS(std::abs(std::remainder(loop.m_bearing - bearing, 2 * math::pi)), math::pi / 3, (loop.m_bearing));
  };
  isTowards(math::pi, "to the south");
  request.m_towards = mercator::GetSmPoint(request.m_start, 5000, 0);
  isTowards(math::pi / 2, "to the point");
}
}  // namespace route_generator_tests
