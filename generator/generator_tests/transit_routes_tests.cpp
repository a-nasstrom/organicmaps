#include "testing/testing.hpp"

#include "generator/generator_tests_support/test_generator.hpp"
#include "generator/transit_generator.hpp"
#include "generator/transit_routes.hpp"

#include "transit/transit_graph_data.hpp"

#include "base/geo_object_id.hpp"

#include "defines.hpp"

#include <map>
#include <utility>
#include <vector>

namespace transit_routes_tests
{
using namespace routing::transit;
using TestRawGenerator = generator::tests_support::TestRawGenerator;

StopId GetStopId(uint64_t node)
{
  return (1ULL << 50) + node;
}

UNIT_CLASS_TEST(TestRawGenerator, TransitRoutes)
{
  BuildFB("./data/test_data/osm/transit_routes.osm", "TransitRoutes");

  GraphData graph;
  OsmIdToFeatureIdsMap const mapping = {{base::MakeOsmNode(3), {33}}};
  DeserializeFromJson(mapping, GetGenInfo().GetIntermediateFileName(TRANSIT_ROUTES_FILENAME), graph);
  graph.Sort();
  graph.CheckValidSortedUnique();

  auto const & networks = graph.GetNetworks();
  TEST_EQUAL(networks.size(), 2 + 1, ("Also the one without a name"));

  auto const & lines = graph.GetLines();
  TEST_EQUAL(lines.size(), 2, ("Neither hiking routes nor lines with one known stop"));

  auto const & bus = lines[0];
  TEST_EQUAL(bus.GetId(), (1U << 31) + 100, ());
  TEST_EQUAL(bus.GetType(), "bus", ());
  TEST_EQUAL(bus.GetNumber(), "1", ());
  TEST_EQUAL(bus.GetTitle(), "Bus 1: A - C", ());
  TEST_EQUAL(bus.GetColor(), "#00AB0F", ());
  TEST_EQUAL(bus.GetInterval(), 20 * 60, ());
  TEST_EQUAL(bus.GetStopIds(), Ranges({{GetStopId(1), GetStopId(3), GetStopId(5)}}), ());

  // Nodes on the road are replaced with platforms of the first route, except for the one with two platforms.
  auto const & tram = lines[1];
  TEST_EQUAL(tram.GetType(), "tram", ());
  TEST_EQUAL(tram.GetNumber(), "C - A - C", ());
  TEST_EQUAL(tram.GetColor(), "", ());
  TEST_EQUAL(tram.GetInterval(), 15 * 60, ());
  TEST_EQUAL(tram.GetStopIds(), Ranges({{GetStopId(6), GetStopId(3), GetStopId(1), GetStopId(3), GetStopId(7)}}), ());

  std::map<NetworkId, std::string> titles;
  for (auto const & network : networks)
    titles.emplace(network.GetId(), network.GetTitle());
  TEST_EQUAL(titles.at(bus.GetNetworkId()), "City", ());
  TEST_EQUAL(titles.at(tram.GetNetworkId()), "Carrier", ());

  TEST_EQUAL(graph.GetStops().size(), 5, ());
  TEST_EQUAL(graph.GetStops()[0].GetLineIds(), std::vector<LineId>({bus.GetId(), tram.GetId()}), ());

  TEST_EQUAL(graph.GetGates().size(), 5, ());
  for (auto const & gate : graph.GetGates())
  {
    TEST(gate.GetEntrance() && gate.GetExit(), (gate));
    TEST_EQUAL(gate.GetStopIds().size(), 1, (gate));
    TEST_EQUAL(GetStopId(base::GeoObjectId(gate.GetOsmId()).GetSerialId()), gate.GetStopIds()[0], ());
    TEST_EQUAL(gate.GetFeatureId() == 33, gate.GetStopIds()[0] == GetStopId(3), (gate));
  }

  std::map<std::pair<StopId, StopId>, Weight> busTimes, tramTimes;
  for (auto const & edge : graph.GetEdges())
    (edge.GetLineId() == bus.GetId() ? busTimes : tramTimes)[{edge.GetStop1Id(), edge.GetStop2Id()}] = edge.GetWeight();
  TEST_EQUAL(busTimes.size(), 2, ());
  TEST_EQUAL(tramTimes.size(), 4, ());
  // 1 km by 18 km/h: the road of the bus is 1.26 times longer, and the tram has no road.
  TEST_ALMOST_EQUAL_ABS(busTimes.at({GetStopId(1), GetStopId(3)}), 253, 3, ());
  TEST_ALMOST_EQUAL_ABS(tramTimes.at({GetStopId(1), GetStopId(3)}), 260, 1, ());
}

UNIT_TEST(TransitRoutes_Interval)
{
  using generator::ParseTransitInterval;
  TEST_EQUAL(ParseTransitInterval("20"), 20 * 60, ());
  TEST_EQUAL(ParseTransitInterval("00:20"), 20 * 60, ());
  TEST_EQUAL(ParseTransitInterval("1:30:15"), 90 * 60 + 15, ());
  TEST_EQUAL(ParseTransitInterval("00:60:00"), 60 * 60, ());
  for (auto const * bad : {"", "0", "irregular", "ca. 00:10", "10-20", "00:20:", "1:2:3:4", "-5", "99999999"})
    TEST(!ParseTransitInterval(bad), (bad));
}
}  // namespace transit_routes_tests
