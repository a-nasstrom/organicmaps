#include "testing/testing.hpp"

#include "generator/tunnel_bridge_altitudes.hpp"

#include <vector>

namespace tunnel_bridge_altitudes_test
{
using generator::GroundPoints;
using generator::LevelTunnelsAndBridges;
using generator::TunnelOrBridge;
using geometry::Altitudes;

// All the roads are along the equator or a meridian near it, so equal steps have equal lengths.
double constexpr kStep = 0.001;

m2::PointD P(int x, int y = 0)
{
  return {x * kStep, y * kStep};
}

UNIT_TEST(TunnelBridgeAltitudes_Straight)
{
  // Steps of different lengths, the last quarter of the climb is on the last quarter of the way.
  std::vector<TunnelOrBridge> roads = {{{P(0), P(1), P(6), P(8)}, {100, 900, 1900, 180}}};
  LevelTunnelsAndBridges(roads, {P(0), P(8)});
  TEST_EQUAL(roads[0].m_altitudes, Altitudes({100, 110, 160, 180}), ());
}

UNIT_TEST(TunnelBridgeAltitudes_DeadEndsAreOnGround)
{
  std::vector<TunnelOrBridge> roads = {{{P(0), P(1), P(2)}, {10, 50, 30}}};
  LevelTunnelsAndBridges(roads, {});
  TEST_EQUAL(roads[0].m_altitudes, Altitudes({10, 20, 30}), ());
}

UNIT_TEST(TunnelBridgeAltitudes_SeveralRoadsInARow)
{
  std::vector<TunnelOrBridge> roads = {
      {{P(0), P(1), P(2)}, {100, 500, 1700}}, {{P(2), P(3)}, {1700, 1500}}, {{P(6), P(4), P(3)}, {160, 800, 1500}}};
  LevelTunnelsAndBridges(roads, {P(0), P(6)});
  TEST_EQUAL(roads[0].m_altitudes, Altitudes({100, 110, 120}), ());
  TEST_EQUAL(roads[1].m_altitudes, Altitudes({120, 130}), ());
  TEST_EQUAL(roads[2].m_altitudes, Altitudes({160, 140, 130}), ());
}

UNIT_TEST(TunnelBridgeAltitudes_Fork)
{
  // Three ways of the same length meet under the ground.
  std::vector<TunnelOrBridge> roads = {{{P(0), P(1), P(2)}, {100, 999, 100}}, {{P(1, 1), P(1)}, {160, 999}}};
  LevelTunnelsAndBridges(roads, {P(0), P(2), P(1, 1)});
  TEST_EQUAL(roads[0].m_altitudes, Altitudes({100, 120, 100}), ());
  TEST_EQUAL(roads[1].m_altitudes, Altitudes({160, 120}), ());
}

UNIT_TEST(TunnelBridgeAltitudes_ExitInTheMiddle)
{
  // An ordinary road begins at the middle of the bridge.
  std::vector<TunnelOrBridge> roads = {{{P(0), P(1), P(2), P(3), P(4)}, {100, 0, 140, 0, 100}}};
  LevelTunnelsAndBridges(roads, {P(0), P(2), P(4)});
  TEST_EQUAL(roads[0].m_altitudes, Altitudes({100, 120, 140, 120, 100}), ());
}

UNIT_TEST(TunnelBridgeAltitudes_TwinTubes)
{
  // Two long tubes with short passages between them: a system of equations with very different lengths.
  int constexpr kCount = 200;
  std::vector<TunnelOrBridge> roads(2);
  GroundPoints ground;
  for (int tube = 0; tube < 2; ++tube)
  {
    for (int i = 0; i <= kCount; ++i)
    {
      roads[tube].m_points.push_back({i * kStep, tube * kStep / 100});
      roads[tube].m_altitudes.push_back(i == 0 ? 1000 : i == kCount ? 1400 : 3000);
    }
    ground.insert(roads[tube].m_points.front());
    ground.insert(roads[tube].m_points.back());
  }
  for (int i = 10; i < kCount; i += 10)
    roads.push_back({{roads[0].m_points[i], roads[1].m_points[i]}, {3000, 3000}});

  LevelTunnelsAndBridges(roads, ground);
  for (int tube = 0; tube < 2; ++tube)
    for (int i = 0; i <= kCount; ++i)
      TEST_EQUAL(roads[tube].m_altitudes[i], 1000 + 2 * i, (tube, i));
}

UNIT_TEST(TunnelBridgeAltitudes_Loops)
{
  // A closed network without a way out keeps the ground.
  std::vector<TunnelOrBridge> closed = {{{P(0), P(1), P(1, 1), P(0)}, {10, 20, 30, 10}}};
  LevelTunnelsAndBridges(closed, {});
  TEST_EQUAL(closed[0].m_altitudes.front(), 10, ());
  TEST_EQUAL(closed[0].m_altitudes.back(), 10, ());

  // A spiral bridge which begins and ends at the same point of the ground.
  std::vector<TunnelOrBridge> spiral = {{{P(0), P(1), P(1, 1), P(0)}, {10, 200, 300, 10}}};
  LevelTunnelsAndBridges(spiral, {P(0)});
  TEST_EQUAL(spiral[0].m_altitudes, Altitudes({10, 10, 10, 10}), ());

  std::vector<TunnelOrBridge> empty;
  LevelTunnelsAndBridges(empty, {});
}
}  // namespace tunnel_bridge_altitudes_test
