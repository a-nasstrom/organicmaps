#include "testing/testing.hpp"

#include "wearable/route_composition.hpp"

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
}  // namespace route_composition_tests
