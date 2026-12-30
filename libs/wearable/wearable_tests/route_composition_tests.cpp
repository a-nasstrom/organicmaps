#include "testing/testing.hpp"

#include "wearable/route_composition.hpp"

#include "routing/route.hpp"
#include "routing/routing_helpers.hpp"

#include "geometry/mercator.hpp"

namespace route_composition_tests
{
using namespace wearable;
using Surface = RouteComposition::Surface;
using Way = RouteComposition::Way;

UNIT_TEST(RouteComposition_Surface)
{
  // The map's surface wins.
  TEST_EQUAL(RouteComposition::GetSurface({"highway-track", "psurface-paved_good"}), Surface::PavedGood, ());
  TEST_EQUAL(RouteComposition::GetSurface({"highway-residential", "psurface-paved_bad"}), Surface::PavedBad, ());
  TEST_EQUAL(RouteComposition::GetSurface({"highway-path", "psurface-unpaved_bad"}), Surface::UnpavedBad, ());
  TEST_EQUAL(RouteComposition::GetSurface({"highway-service", "psurface-unpaved_good"}), Surface::UnpavedGood, ());
  // Without it: tracks and paths unpaved, the rest paved.
  TEST_EQUAL(RouteComposition::GetSurface({"highway-track"}), Surface::UnpavedGood, ());
  TEST_EQUAL(RouteComposition::GetSurface({"highway-path", "hwtag-nobicycle"}), Surface::UnpavedGood, ());
  TEST_EQUAL(RouteComposition::GetSurface({"highway-residential"}), Surface::PavedGood, ());
  TEST_EQUAL(RouteComposition::GetSurface({}), Surface::PavedGood, ());
}

UNIT_TEST(RouteComposition_BridgeOrTunnel)
{
  TEST(IsBridgeOrTunnel({"highway-secondary-bridge", "psurface-paved_good"}), ());
  TEST(IsBridgeOrTunnel({"highway-path-tunnel"}), ());
  TEST(!IsBridgeOrTunnel({"highway-path-difficult"}), ());
  TEST(!IsBridgeOrTunnel({"railway-rail-bridge"}), ());
  TEST(!IsBridgeOrTunnel({}), ());
}

UNIT_TEST(RouteComposition_Way)
{
  TEST_EQUAL(RouteComposition::GetWay({"highway-primary"}), Way::Road, ());
  TEST_EQUAL(RouteComposition::GetWay({"highway-primary_link"}), Way::Road, ("Links are roads"));
  TEST_EQUAL(RouteComposition::GetWay({"highway-unclassified"}), Way::Road, ());
  TEST_EQUAL(RouteComposition::GetWay({"highway-residential", "psurface-paved_good"}), Way::Street, ());
  TEST_EQUAL(RouteComposition::GetWay({"highway-service-driveway"}), Way::Street, ());
  TEST_EQUAL(RouteComposition::GetWay({"highway-footway-sidewalk"}), Way::Footway, ());
  TEST_EQUAL(RouteComposition::GetWay({"highway-steps"}), Way::Footway, ());
  TEST_EQUAL(RouteComposition::GetWay({"highway-cycleway"}), Way::Cycleway, ());
  TEST_EQUAL(RouteComposition::GetWay({"highway-track", "hwtag-yesfoot"}), Way::Track, ());
  TEST_EQUAL(RouteComposition::GetWay({"highway-bridleway"}), Way::Path, ());
  TEST_EQUAL(RouteComposition::GetWay({"route-ferry"}), Way::Other, ());

  RouteComposition composition;
  composition.m_wayMeters[static_cast<size_t>(Way::Path)] = 100;
  composition.m_wayMeters[static_cast<size_t>(Way::Road)] = 50;
  TEST_ALMOST_EQUAL_ABS(composition.GetTotalMeters(), 150.0, 1e-9, ());
}

UNIT_TEST(RouteComposition_Trail)
{
  TEST(RouteComposition::IsTrail({"highway-track"}), ("A forest track"));
  TEST(RouteComposition::IsTrail({"highway-path", "psurface-unpaved_bad"}), ());
  TEST(RouteComposition::IsTrail({"highway-bridleway"}), ());
  TEST(!RouteComposition::IsTrail({"highway-track", "psurface-paved_good"}), ());
  TEST(!RouteComposition::IsTrail({"highway-path", "psurface-paved_bad"}), ());
  TEST(!RouteComposition::IsTrail({"highway-footway", "psurface-unpaved_good"}), ("Of a park"));
  TEST(!RouteComposition::IsTrail({"highway-residential", "psurface-unpaved_good"}), ());
  TEST(!RouteComposition::IsTrail({}), ());
}

UNIT_TEST(RouteComposition_Shares)
{
  RouteComposition composition;
  TEST_EQUAL(composition.GetTrailShare(), 0, ());
  TEST_EQUAL(composition.GetPavedShare(), 0, ());
  composition.m_wayMeters[static_cast<size_t>(Way::Path)] = 100;
  composition.m_wayMeters[static_cast<size_t>(Way::Road)] = 300;
  composition.m_surfaceMeters[static_cast<size_t>(Surface::UnpavedBad)] = 100;
  composition.m_surfaceMeters[static_cast<size_t>(Surface::PavedGood)] = 200;
  composition.m_surfaceMeters[static_cast<size_t>(Surface::PavedBad)] = 100;
  composition.m_trailMeters = 100;
  TEST_ALMOST_EQUAL_ABS(composition.GetTrailShare(), 0.25, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(composition.GetPavedShare(), 0.75, 1e-9, ());
}

// Segments of these lengths to the north, along a road or not.
routing::Route MakeRoute(std::vector<std::pair<double, bool>> const & lengths)
{
  using namespace routing;
  m2::PointD point = mercator::FromLatLon(46, 14);
  std::vector<m2::PointD> line = {point};
  std::vector<RouteSegment> segments;
  std::vector<double> times;
  for (auto const & [meters, isRoad] : lengths)
  {
    point = mercator::GetSmPoint(point, 0, meters);
    line.push_back(point);
    auto const i = static_cast<uint32_t>(segments.size());
    segments.emplace_back(Segment(isRoad ? 0 : kFakeNumMwmId, 0, i, true), turns::TurnItem(),
                          geometry::PointWithAltitude(point, 0), RouteSegment::RoadNameInfo());
    times.push_back(i);
  }
  FillSegmentInfo(times, segments);
  Route route;
  route.SetGeometry(line.begin(), line.end());
  route.SetRouteSegments(std::move(segments));
  return route;
}

UNIT_TEST(RouteComposition_GroundSegments)
{
  using Segments = std::vector<uint32_t>;
  // From the start, to a stop and back, to the finish.
  TEST_EQUAL(GetGroundSegments(MakeRoute({{30, false}, {90, true}, {20, false}, {20, false}, {5, true}, {60, false}})),
             Segments({0, 2, 3, 5}), ());
  // The points on the ways, or by them.
  TEST_EQUAL(GetGroundSegments(MakeRoute({{0, false}, {90, true}, {4, false}})), Segments(), ());
  // Not by the roads: a track, the ruler.
  TEST_EQUAL(GetGroundSegments(MakeRoute({{30, false}, {90, false}})), Segments(), ());
}
}  // namespace route_composition_tests
