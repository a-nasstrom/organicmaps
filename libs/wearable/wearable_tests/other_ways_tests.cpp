#include "testing/testing.hpp"

#include "wearable/wearable_tests/other_ways_cases.hpp"

#include "wearable/other_ways.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/wearable_framework.hpp"

#include "routing/routing_helpers.hpp"

#include "geometry/mercator.hpp"

#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace other_ways_tests
{
using namespace routing;
using namespace wearable;

auto constexpr kType = VehicleType::Pedestrian;

// Of segments of 100 m to the north by the features' ids: the same id is the same road.
std::shared_ptr<Route> MakeRoute(std::vector<uint32_t> const & features, double seconds, bool isForward = true)
{
  double constexpr kStep = 100 / mercator::Bounds::kMetersInDegree;
  std::vector<m2::PointD> points = {{0, 0}, {0, 0}};
  std::vector<RouteSegment> segments;
  std::vector<double> times;
  for (size_t i = 0; i < features.size(); ++i)
  {
    points.emplace_back(0, kStep * (i + 1));
    segments.emplace_back(Segment(0, features[i], 0, isForward), turns::TurnItem(),
                          geometry::PointWithAltitude(points.back(), 0), RouteSegment::RoadNameInfo());
    times.push_back(seconds * (i + 1) / features.size());
  }
  FillSegmentInfo(times, segments);
  auto route = std::make_shared<Route>();
  route->SetGeometry(points.begin(), points.end());
  route->SetRouteSegments(std::move(segments));
  return route;
}

UNIT_TEST(OtherWays_OwnParts)
{
  auto const route = MakeRoute({1, 2, 3, 4, 5}, 100);
  auto const way = MakeRoute({1, 12, 13, 4, 15}, 100, false /* isForward */);
  auto const parts = other_ways::GetOwnParts(*way, {route.get()});
  TEST_EQUAL(parts.size(), 2, ());
  TEST_EQUAL(parts[0].m_first, 1, ());
  TEST_EQUAL(parts[0].m_last, 2, ());
  TEST_ALMOST_EQUAL_ABS(parts[0].m_meters, 200.0, 2.0, ());
  TEST_EQUAL(parts[1].m_first, 4, ());
  TEST_EQUAL(parts[1].m_last, 4, ());
  // Its way there is known, though walked back.
  TEST(other_ways::GetOwnParts(*way, {way.get()}).empty(), ());
  auto const third = MakeRoute({12, 15}, 10);
  TEST_EQUAL(other_ways::GetOwnParts(*way, {route.get(), third.get()}).size(), 1, ());
}

UNIT_TEST(OtherWays_IsGood)
{
  auto const route = MakeRoute({1, 2, 3, 4, 5, 6, 7, 8, 9, 10}, 1000);
  auto const isGood = [&](std::vector<uint32_t> const & features, double seconds)
  { return other_ways::IsGood(*MakeRoute(features, seconds), {route.get()}); };
  // The same, and nearly the same.
  TEST(!isGood({1, 2, 3, 4, 5, 6, 7, 8, 9, 10}, 1000), ());
  TEST(!isGood({1, 2, 3, 14, 15, 6, 7, 8, 9, 10}, 1000), ());
  TEST(isGood({1, 2, 13, 14, 15, 16, 7, 8, 9, 10}, 1000), ());
  // Its own parts are short ones.
  TEST(!isGood({1, 12, 3, 14, 5, 16, 7, 18, 9, 10}, 1000), ());
  // Faster is good, much longer is not.
  TEST(isGood({1, 2, 13, 14, 15, 16, 7, 8, 9, 10}, 500), ());
  TEST(isGood({1, 2, 13, 14, 15, 16, 7, 8, 9, 10}, 1340), ());
  TEST(!isGood({1, 2, 13, 14, 15, 16, 7, 8, 9, 10}, 1360), ());

  // Good beside the route, but a repeat of the way found before.
  auto const way = MakeRoute({1, 2, 13, 14, 15, 16, 7, 8, 9, 10}, 1000);
  TEST(!other_ways::IsGood(*MakeRoute({1, 2, 13, 14, 15, 16, 7, 8, 9, 20}, 1000), {route.get(), way.get()}), ());
}

using other_ways_cases::kFrom;
using other_ways_cases::kStop;
using other_ways_cases::kTo;

class TestMap
{
public:
  TestMap()
  {
    TEST(m_framework.RegisterMap(m_file.GetPath()), ());
    m_builder = std::make_unique<RouteBuilder>(m_framework.GetDataSource());
    m_builder->SetCountries({other_ways_cases::kCountry});
  }

  Guidance Build(std::vector<m2::PointD> const & points, std::string const & knownRoads = {})
  {
    std::shared_ptr<Route> route;
    TEST_EQUAL(m_builder->Build(kType, points, route, RouteBuilder::kBuildTimeoutSeconds, {} /* course */, knownRoads),
               RouterResultCode::NoError, ());
    return {route, kType};
  }

  RouteBuilder & GetBuilder() { return *m_builder; }

private:
  other_ways_cases::MapFile const m_file;
  WearableFramework m_framework{WearableFramework::Params()};
  std::unique_ptr<RouteBuilder> m_builder;
};

// The ways found one after another, two at most.
void FindAll(OtherWays & ways, RouteBuilder & builder, Guidance const & route)
{
  while (auto way = ways.Find(builder, route))
    ways.Add({way, kType});
}

UNIT_TEST(OtherWays_Find)
{
  TestMap map;
  auto route = map.Build({kFrom, kTo});
  auto const points = route.GetRoute().GetPoly().GetPoints();

  OtherWays ways;
  TEST(!ways.CanFind(), ());
  TEST(!ways.Find(map.GetBuilder(), route), ());
  ways.SetRoute(kType, {kFrom, kTo});
  FindAll(ways, map.GetBuilder(), route);
  TEST_EQUAL(ways.GetCount(), other_ways::kMaxCount, ());
  TEST(!ways.CanFind(), ());

  auto const shown = ways.GetShown(route);
  TEST_EQUAL(shown.size(), 2, ());
  for (auto const & way : shown)
  {
    TEST(!way.m_ownParts.empty(), ());
    TEST_LESS(mercator::DistanceOnEarth(way.m_line.front(), points.front()), 1, ());
    TEST_LESS(mercator::DistanceOnEarth(way.m_line.back(), points.back()), 1, ());
    for (auto const & part : way.m_ownParts)
      TEST_GREATER(part.size(), 1, ());
    TEST_LESS(std::abs(way.m_moreMinutes), 10, ());
  }

  // The route after them is as before: the search left nothing in the router.
  TEST_EQUAL(map.Build({kFrom, kTo}).GetRoute().GetPoly().GetPoints(), points, ());

  // The swap and back: nothing is lost, and the times are told from the new route.
  ways.Choose(1, route);
  TEST_EQUAL(route.GetRoute().GetPoly().GetPoints(), shown[1].m_line, ());
  TEST_EQUAL(ways.GetCount(), 2, ());
  auto const swapped = ways.GetShown(route);
  TEST_EQUAL(swapped[0].m_line, shown[0].m_line, ());
  TEST_EQUAL(swapped[1].m_line, points, ());
  TEST_EQUAL(swapped[1].m_moreMinutes, -shown[1].m_moreMinutes, ());
  ways.Choose(1, route);
  TEST_EQUAL(route.GetRoute().GetPoly().GetPoints(), points, ());
  TEST_EQUAL(ways.GetShown(route)[1].m_moreMinutes, shown[1].m_moreMinutes, ());

  ways.Clear();
  TEST_EQUAL(ways.GetCount(), 0, ());
  TEST(ways.CanFind(), ());
  ways.Reset();
  TEST(!ways.CanFind(), ());
}

UNIT_TEST(OtherWays_None)
{
  TestMap map;
  m2::PointD const from = mercator::FromLatLon(53.90286, 27.566584);
  m2::PointD const to = mercator::FromLatLon(53.90188, 27.565768);
  auto const route = map.Build({from, to});
  OtherWays ways;
  ways.SetRoute(kType, {from, to});
  FindAll(ways, map.GetBuilder(), route);
  TEST_EQUAL(ways.GetCount(), 0, ());
  TEST(ways.CanFind(), ());
}

// One way, and the next search comes to the route again.
UNIT_TEST(OtherWays_RepeatIsRefused)
{
  TestMap map;
  m2::PointD const from = mercator::FromLatLon(53.89962, 27.570324);
  m2::PointD const to = mercator::FromLatLon(53.90278, 27.574506);
  auto const route = map.Build({from, to});
  OtherWays ways;
  ways.SetRoute(kType, {from, to});
  FindAll(ways, map.GetBuilder(), route);
  TEST_EQUAL(ways.GetCount(), 1, ());
  auto const way = ways.Find(map.GetBuilder(), route);
  TEST(!way, ());
}

UNIT_TEST(OtherWays_StopsInOrder)
{
  TestMap map;
  std::vector<m2::PointD> const points = {kFrom, kStop, kTo};
  auto const route = map.Build(points);
  OtherWays ways;
  ways.SetRoute(kType, points);
  FindAll(ways, map.GetBuilder(), route);
  TEST_GREATER(ways.GetCount(), 0, ());
  for (size_t i = 0; i < ways.GetCount(); ++i)
  {
    auto way = map.Build(points);
    ways.Choose(i, way);
    TEST_EQUAL(way.GetRoute().GetSubrouteCount(), 2, ());
    for (size_t j = 0; j < 2; ++j)
    {
      auto const & part = way.GetRoute().GetSubrouteAttrs(j);
      auto const & expected = route.GetRoute().GetSubrouteAttrs(j);
      TEST_LESS(mercator::DistanceOnEarth(part.GetStart().GetPoint(), expected.GetStart().GetPoint()), 1, (i, j));
      TEST_LESS(mercator::DistanceOnEarth(part.GetFinish().GetPoint(), expected.GetFinish().GetPoint()), 1, (i, j));
    }
    ways.Choose(i, way);
  }
}

// Off the way chosen, and after a kill, the route built anew is the rest of it, not the usual one the user refused.
UNIT_TEST(OtherWays_ChosenHolds)
{
  TestMap map;
  auto route = map.Build({kFrom, kTo});
  OtherWays ways;
  ways.SetRoute(kType, {kFrom, kTo});
  FindAll(ways, map.GetBuilder(), route);
  TEST_EQUAL(ways.GetCount(), 2, ());

  for (size_t i = 0; i < 2; ++i)
  {
    TEST(route.GetKnownRoads().empty(), (i));
    ways.Choose(i, route);
    std::string const roads = route.GetKnownRoads();
    auto const line = route.GetRoute().GetPoly().GetPoints();
    double const seconds = route.GetRoute().GetTotalTimeSec();
    TEST(!roads.empty(), (i));
    // Small: parts of the ways, not each segment.
    TEST_LESS(roads.size(), 5000, (i));

    // From the start it is the same, told in the same time.
    auto const again = map.Build({kFrom, kTo}, roads);
    TEST_EQUAL(again.GetRoute().GetPoly().GetPoints(), line, (i));
    TEST_ALMOST_EQUAL_ABS(again.GetRoute().GetTotalTimeSec(), seconds, 1e-6, (i));

    size_t returns = 0;
    for (double const meters : {300, 600, 800, 1000})
    {
      m2::PointD const user = other_ways_cases::GetPointAt(line, meters);
      auto const rest = map.Build({user, kTo}, roads).GetRoute().GetPoly().GetPoints();
      TEST_LESS(other_ways_cases::GetAsideMeters(rest, line), 1, (i, meters));
      auto const usual = map.Build({user, kTo}).GetRoute().GetPoly().GetPoints();
      returns += other_ways_cases::GetAsideMeters(usual, line) > 200;
    }
    // Without the known roads it turns back to them: else this proves nothing.
    TEST_GREATER(returns, 0, (i));

    // The map is another one: its features have other numbers.
    std::string other = roads;
    other[0] = other[0] == '9' ? '8' : other[0] + 1;
    auto const usual = map.Build({kFrom, kTo}).GetRoute().GetPoly().GetPoints();
    TEST_EQUAL(map.Build({kFrom, kTo}, other).GetRoute().GetPoly().GetPoints(), usual, (i));
    // Of a map gone.
    TEST_EQUAL(map.Build({kFrom, kTo}, "251201 Austria_Carinthia\n1 0 2\n").GetRoute().GetPoly().GetPoints(), usual,
               ());

    // The usual one chosen back.
    ways.Choose(i, route);
  }
  TEST(route.GetKnownRoads().empty(), ());
}

UNIT_TEST(OtherWays_RoadsAreText)
{
  TestMap map;
  // The router with its numbers of the maps.
  map.Build({kFrom, kTo});
  // Parts of features, there and back once, by their order.
  auto const route = MakeRoute({7, 7, 5, 12}, 100);
  auto const back = MakeRoute({12, 5}, 100, false /* isForward */);
  std::string const roads = map.GetBuilder().GetRoads({route.get(), back.get()});
  size_t const line = roads.find('\n');
  TEST_EQUAL(roads.substr(roads.find(' ') + 1, line - roads.find(' ') - 1), other_ways_cases::kCountry, ());
  // Told by the file itself: the watches register their maps without a version.
  TEST_GREATER(std::stoull(roads), 0, ());
  TEST_EQUAL(roads.substr(line + 1), "5 0 0,7 0 0,12 0 0\n", ());
  TEST(map.GetBuilder().GetRoads({}).empty(), ());
}

UNIT_TEST(OtherWays_Cancelled)
{
  TestMap map;
  auto const route = map.Build({kFrom, kTo});
  OtherWays ways;
  ways.SetRoute(kType, {kFrom, kTo});

  std::atomic<bool> isDone = false;
  std::thread cancelling([&]
  {
    while (!isDone)
      map.GetBuilder().Cancel();
  });
  auto const way = ways.Find(map.GetBuilder(), route);
  isDone = true;
  cancelling.join();
  TEST(!way, ());
  TEST_EQUAL(ways.GetCount(), 0, ());
  // Asked again.
  TEST(ways.Find(map.GetBuilder(), route), ());
}
}  // namespace other_ways_tests
