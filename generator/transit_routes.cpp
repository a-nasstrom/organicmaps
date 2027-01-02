#include "generator/transit_routes.hpp"

#include "generator/intermediate_data.hpp"
#include "generator/intermediate_elements.hpp"
#include "generator/osm_element.hpp"
#include "generator/route_relations.hpp"

#include "geometry/mercator.hpp"

#include "coding/file_writer.hpp"

#include "base/assert.hpp"
#include "base/geo_object_id.hpp"
#include "base/logging.hpp"
#include "base/stl_helpers.hpp"
#include "base/string_utils.hpp"

#include <glaze/json.hpp>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace generator
{
// Fields of routing::transit::GraphData.
namespace transit_json
{
struct Point
{
  double x, y;
};

struct Stop
{
  uint64_t id;
  std::string osm_id;
  Point point;
  std::set<uint64_t> line_ids;
};

struct Gate
{
  std::string osm_id;
  Point point;
  uint32_t weight;
  std::vector<uint64_t> stop_ids;
  bool entrance, exit;
};

struct Edge
{
  uint64_t stop1_id, stop2_id;
  uint32_t weight;
  bool transfer;
  uint64_t line_id;
};

struct Line
{
  uint64_t id;
  std::string number, title, type, color;
  uint64_t network_id;
  std::vector<uint64_t> stop_ids;
  uint32_t interval;
};

struct Network
{
  uint64_t id;
  std::string title;
};

struct Graph
{
  std::vector<Stop> stops;
  std::vector<Gate> gates;
  std::vector<Edge> edges;
  std::vector<Line> lines;
  std::vector<Network> networks;
};
}  // namespace transit_json

namespace
{
using Stop = TransitRoute::Stop;
using StopType = TransitRoute::StopType;

// Ids of lines, networks and stops do not meet the ones of subways.
uint64_t constexpr kFirstLineId = 1ULL << 31;
uint64_t constexpr kFirstStopId = 1ULL << 50;

uint32_t constexpr kDefaultIntervalSec = 15 * 60;
double constexpr kSpeedMpS = 18 / 3.6;  // With stops.
double constexpr kDefaultDetour = 1.3;
// A node on the road and a platform that are closer make one stop.
double constexpr kMaxDistanceToPlatformM = 100;

std::string_view GetType(feature::RouteRelationBase::Type type)
{
  using Type = feature::RouteRelationBase::Type;
  switch (type)
  {
  case Type::Bus: return "bus";
  case Type::Tram: return "tram";
  case Type::Trolleybus: return "trolleybus";
  default: return {};
  }
}

std::string GetColor(dp::Color const & color)
{
  if (color == feature::RouteRelationBase::kEmptyColor)
    return {};
  std::ostringstream out;
  out << '#' << std::hex << std::uppercase << std::setfill('0') << std::setw(6) << (color.GetRGBA() >> 8);
  return out.str();
}

/// @return Platform of the stop on the road, if it is the next member.
std::optional<uint64_t> GetNextPlatform(std::vector<Stop> const & stops, size_t i)
{
  if (stops[i].m_type != StopType::OnRoad || i + 1 == stops.size() || stops[i + 1].m_type != StopType::Platform)
    return {};
  if (mercator::DistanceOnEarth(stops[i].m_point, stops[i + 1].m_point) >= kMaxDistanceToPlatformM)
    return {};
  return stops[i + 1].m_id;
}

/// Some routes have both a node on the road and a platform for each stop, others have one of them.
/// Leaves platforms only where possible, otherwise lines do not meet at their common stops.
class Platforms
{
public:
  explicit Platforms(std::vector<TransitRoute> const & routes)
  {
    for (auto const & route : routes)
    {
      for (size_t i = 0; i < route.m_stops.size(); ++i)
      {
        if (auto const platform = GetNextPlatform(route.m_stops, i))
        {
          auto const [it, inserted] = m_platforms.emplace(route.m_stops[i].m_id, route.m_stops[i + 1]);
          if (!inserted && it->second && it->second->m_id != *platform)
            it->second = {};  // Ambiguous
        }
      }
    }
  }

  std::vector<Stop> Replace(std::vector<Stop> const & stops) const
  {
    std::vector<Stop> res;
    for (size_t i = 0; i < stops.size(); ++i)
    {
      if (GetNextPlatform(stops, i))
        continue;

      Stop stop = stops[i];
      if (stop.m_type == StopType::OnRoad)
        if (auto const it = m_platforms.find(stop.m_id); it != m_platforms.end() && it->second)
          stop = *it->second;

      if (res.empty() || res.back().m_id != stop.m_id)
        res.push_back(stop);
    }
    return res;
  }

private:
  std::unordered_map<uint64_t, std::optional<Stop>> m_platforms;
};

class GraphBuilder
{
public:
  explicit GraphBuilder(std::vector<TransitRoute> const & routes)
  {
    for (auto const & route : routes)
      m_networks.emplace(route.m_network, 0);
    uint64_t id = kFirstLineId;
    for (auto & [title, networkId] : m_networks)
    {
      networkId = id++;
      m_graph.networks.push_back({networkId, title});
    }
  }

  void Add(TransitRoute const & route, std::vector<Stop> const & stops)
  {
    // Stops of other countries are unknown.
    if (stops.size() < 2)
      return;

    double direct = 0;
    for (size_t i = 1; i < stops.size(); ++i)
      direct += mercator::DistanceOnEarth(stops[i - 1].m_point, stops[i].m_point);
    // Some routes have no or not all ways.
    double const detour = direct > 0 && route.m_lengthM >= direct ? route.m_lengthM / direct : kDefaultDetour;

    uint64_t const lineId = kFirstLineId + route.m_id;
    std::vector<uint64_t> ids;
    std::set<std::pair<uint64_t, uint64_t>> edges;
    for (size_t i = 0; i < stops.size(); ++i)
    {
      uint64_t const id = kFirstStopId + stops[i].m_id;
      ids.push_back(id);
      auto & stop = m_stops.emplace(id, stops[i]).first->second;
      stop.m_lines.insert(lineId);

      // A line may pass the same stops several times.
      if (i == 0 || !edges.emplace(ids[i - 1], id).second)
        continue;
      double const distance = mercator::DistanceOnEarth(stops[i - 1].m_point, stops[i].m_point) * detour;
      auto const weight = std::max(1L, std::lround(distance / kSpeedMpS));
      m_graph.edges.push_back({ids[i - 1], id, static_cast<uint32_t>(weight), false /* transfer */, lineId});
    }

    m_graph.lines.push_back({lineId, route.m_number, route.m_title, route.m_type, route.m_color,
                             m_networks.at(route.m_network), std::move(ids), route.m_intervalSec});
  }

  transit_json::Graph Finish()
  {
    for (auto & [id, stop] : m_stops)
    {
      auto const osmId = strings::to_string(base::MakeOsmNode(stop.m_stop.m_id).GetEncodedId());
      transit_json::Point const point{stop.m_stop.m_point.x, stop.m_stop.m_point.y};
      m_graph.stops.push_back({id, osmId, point, std::move(stop.m_lines)});
      m_graph.gates.push_back({osmId, point, 0 /* weight */, {id}, true /* entrance */, true /* exit */});
    }
    return std::move(m_graph);
  }

private:
  struct StopLines
  {
    StopLines(Stop const & stop) : m_stop(stop) {}

    Stop m_stop;
    std::set<uint64_t> m_lines;
  };

  transit_json::Graph m_graph;
  std::map<std::string, uint64_t> m_networks;
  std::map<uint64_t, StopLines> m_stops;
};
}  // namespace

std::optional<uint32_t> ParseTransitInterval(std::string_view interval)
{
  std::vector<uint32_t> parts;
  for (size_t start = 0; start <= interval.size();)
  {
    auto const end = std::min(interval.find(':', start), interval.size());
    if (!strings::to_uint(interval.substr(start, end - start), parts.emplace_back()) || parts.back() > 24 * 60)
      return {};
    start = end + 1;
  }

  uint32_t sec = 0;
  switch (parts.size())
  {
  case 1: sec = parts[0] * 60; break;
  case 2: sec = (parts[0] * 60 + parts[1]) * 60; break;
  case 3: sec = (parts[0] * 60 + parts[1]) * 60 + parts[2]; break;
  }
  return sec > 0 ? std::optional(sec) : std::nullopt;
}

std::shared_ptr<CollectorInterface> TransitRoutesCollector::Clone(IDRInterfacePtr const & cache) const
{
  return std::make_shared<TransitRoutesCollector>(GetFilename(), cache ? cache : m_cache);
}

void TransitRoutesCollector::Collect(OsmElement const & element)
{
  if (!element.IsNode())
    return;

  auto const transport = element.GetTag("public_transport");
  auto type = StopType::Unknown;
  if (transport == "stop_position" || element.GetTag("railway") == "tram_stop")
    type = StopType::OnRoad;
  else if (transport == "platform" || element.GetTag("highway") == "bus_stop")
    type = StopType::Platform;
  else if (transport.empty())
    return;
  m_stops.emplace(element.m_id,
                  TransitRoute::Stop{element.m_id, type, mercator::FromLatLon(element.m_lat, element.m_lon)});
}

void TransitRoutesCollector::CollectRawRelation(OsmElement const & element)
{
  if (element.GetTag("type") != "route")
    return;
  auto const relation = OsmRoute::Parse(element);
  if (!relation)
    return;
  auto const & base = relation->m_base;
  auto const type = GetType(base.GetType());
  if (type.empty())
    return;

  TransitRoute route;
  route.m_id = element.m_id;
  route.m_type = type;
  route.m_title = base.GetDefaultName();
  route.m_number = base.GetRef().empty() ? route.m_title : base.GetRef();
  route.m_color = GetColor(base.GetColor());
  route.m_network = base.GetNetwork().empty() ? base.GetParam(feature::RouteRelationBase::OperatorIdx)
                                              : std::string_view(base.GetNetwork());
  route.m_intervalSec = ParseTransitInterval(element.GetTag("interval")).value_or(kDefaultIntervalSec);

  for (auto const & member : element.m_members)
  {
    std::string_view const role = member.m_role;
    bool const isPlatform = role.starts_with("platform");
    if (member.m_type == OsmElement::EntityType::Way && !isPlatform)
    {
      route.m_lengthM += GetLengthM(member.m_ref);
    }
    else if (member.m_type == OsmElement::EntityType::Node && (isPlatform || role.starts_with("stop") || role.empty()))
    {
      auto const stopType = isPlatform ? StopType::Platform : role.empty() ? StopType::Unknown : StopType::OnRoad;
      route.m_stops.push_back({member.m_ref, stopType, {}});
    }
  }
  m_routes.push_back(std::move(route));
}

double TransitRoutesCollector::GetLengthM(uint64_t way) const
{
  WayElement element(way);
  if (!m_cache->GetWay(way, element))
    return 0;

  double length = 0;
  m2::PointD prev, point;
  for (size_t i = 0; i < element.m_nodes.size(); ++i)
  {
    if (!m_cache->GetNode(element.m_nodes[i], point.y, point.x))
      return 0;
    if (i > 0)
      length += mercator::DistanceOnEarth(prev, point);
    prev = point;
  }
  return length;
}

void TransitRoutesCollector::FillStops(TransitRoute & route) const
{
  base::EraseIf(route.m_stops, [this](Stop & stop)
  {
    auto const it = m_stops.find(stop.m_id);
    if (it == m_stops.end())
      return true;  // It is in another country, or is not a stop.
    stop.m_point = it->second.m_point;
    if (stop.m_type == StopType::Unknown)
      stop.m_type = it->second.m_type;
    return stop.m_type == StopType::Unknown;
  });
}

void TransitRoutesCollector::MergeInto(TransitRoutesCollector & collector) const
{
  collector.m_routes.insert(collector.m_routes.end(), m_routes.begin(), m_routes.end());
  collector.m_stops.insert(m_stops.begin(), m_stops.end());
}

void TransitRoutesCollector::Save()
{
  std::sort(m_routes.begin(), m_routes.end(), base::LessBy(&TransitRoute::m_id));
  for (auto & route : m_routes)
    FillStops(route);

  Platforms const platforms(m_routes);
  GraphBuilder builder(m_routes);
  for (auto const & route : m_routes)
    builder.Add(route, platforms.Replace(route.m_stops));
  auto const graph = builder.Finish();

  std::string json;
  auto const error = glz::write_json(graph, json);
  CHECK(!error, (glz::format_error(error)));
  FileWriter(GetFilename()).Write(json.data(), json.size());
  LOG(LINFO, ("Written transit routes:", graph.lines.size(), "stops:", graph.stops.size()));
}
}  // namespace generator
