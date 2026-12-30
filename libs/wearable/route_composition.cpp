#include "wearable/route_composition.hpp"

#include "routing/route.hpp"
#include "routing/segment.hpp"

#include "routing_common/num_mwm_id.hpp"

#include "indexer/classificator.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <map>
#include <numeric>
#include <string_view>

namespace wearable
{
namespace
{
bool Has(std::vector<std::string> const & types, std::string_view name)
{
  return std::find(types.begin(), types.end(), name) != types.end();
}

std::string_view HighwayOf(std::vector<std::string> const & types)
{
  std::string_view constexpr kPrefix = "highway-";
  for (auto const & type : types)
  {
    if (type.starts_with(kPrefix))
    {
      std::string_view highway(type);
      highway.remove_prefix(kPrefix.size());
      // "highway-footway-sidewalk" is a footway.
      return highway.substr(0, highway.find('-'));
    }
  }
  return {};
}
}  // namespace

double RouteComposition::GetTotalMeters() const
{
  return std::accumulate(m_wayMeters.begin(), m_wayMeters.end(), 0.0);
}

double RouteComposition::GetTrailShare() const
{
  double const total = GetTotalMeters();
  return total > 0 ? m_trailMeters / total : 0;
}

double RouteComposition::GetPavedShare() const
{
  double const total = GetTotalMeters();
  double const paved = m_surfaceMeters[static_cast<size_t>(Surface::PavedGood)] +
                       m_surfaceMeters[static_cast<size_t>(Surface::PavedBad)];
  return total > 0 ? paved / total : 0;
}

RouteComposition::Surface RouteComposition::GetSurface(std::vector<std::string> const & types)
{
  if (Has(types, "psurface-paved_good"))
    return Surface::PavedGood;
  if (Has(types, "psurface-paved_bad"))
    return Surface::PavedBad;
  if (Has(types, "psurface-unpaved_good"))
    return Surface::UnpavedGood;
  if (Has(types, "psurface-unpaved_bad"))
    return Surface::UnpavedBad;
  auto const way = GetWay(types);
  return way == Way::Track || way == Way::Path ? Surface::UnpavedGood : Surface::PavedGood;
}

RouteComposition::Way RouteComposition::GetWay(std::vector<std::string> const & types)
{
  auto const highway = HighwayOf(types);
  static std::map<std::string_view, Way> const kWays = {
      {"motorway", Way::Road},  {"trunk", Way::Road},         {"primary", Way::Road},
      {"secondary", Way::Road}, {"tertiary", Way::Road},      {"unclassified", Way::Road},
      {"road", Way::Road},      {"residential", Way::Street}, {"living_street", Way::Street},
      {"service", Way::Street}, {"footway", Way::Footway},    {"pedestrian", Way::Footway},
      {"steps", Way::Footway},  {"cycleway", Way::Cycleway},  {"track", Way::Track},
      {"path", Way::Path},      {"bridleway", Way::Path},
  };
  // Links of the roads are roads.
  std::string_view const base = highway.substr(0, highway.find("_link"));
  auto const it = kWays.find(base);
  return it == kWays.end() ? Way::Other : it->second;
}

bool RouteComposition::IsTrail(std::vector<std::string> const & types)
{
  auto const way = GetWay(types);
  auto const surface = GetSurface(types);
  return (way == Way::Track || way == Way::Path) && (surface == Surface::UnpavedGood || surface == Surface::UnpavedBad);
}

std::string DebugPrint(RouteComposition::Surface surface)
{
  switch (surface)
  {
  case RouteComposition::Surface::PavedGood: return "PavedGood";
  case RouteComposition::Surface::PavedBad: return "PavedBad";
  case RouteComposition::Surface::UnpavedGood: return "UnpavedGood";
  case RouteComposition::Surface::UnpavedBad: return "UnpavedBad";
  case RouteComposition::Surface::Count: return "Count";
  }
  return "Unknown";
}

std::string DebugPrint(RouteComposition::Way way)
{
  switch (way)
  {
  case RouteComposition::Way::Road: return "Road";
  case RouteComposition::Way::Street: return "Street";
  case RouteComposition::Way::Footway: return "Footway";
  case RouteComposition::Way::Cycleway: return "Cycleway";
  case RouteComposition::Way::Track: return "Track";
  case RouteComposition::Way::Path: return "Path";
  case RouteComposition::Way::Other: return "Other";
  case RouteComposition::Way::Count: return "Count";
  }
  return "Unknown";
}

namespace
{
// The type names of each real road segment's feature, read once per feature; `fn(index, meters, types)`
// gets null types for segments without a road of the maps (fakes, other maps).
template <typename Fn>
void ForEachRoadSegment(routing::Route const & route, DataSource const & dataSource,
                        routing::NumMwmIds const & numMwmIds, Fn && fn)
{
  std::map<FeatureID, std::vector<std::string>> types;
  std::map<routing::NumMwmId, std::unique_ptr<FeaturesLoaderGuard>> guards;
  double previous = 0;
  auto const & segments = route.GetRouteSegments();
  for (size_t i = 0; i < segments.size(); ++i)
  {
    double const meters = segments[i].GetDistFromBeginningMeters() - previous;
    previous = segments[i].GetDistFromBeginningMeters();
    auto const & segment = segments[i].GetSegment();
    if (!segment.IsRealSegment() || !numMwmIds.ContainsFileForMwm(segment.GetMwmId()))
    {
      fn(i, meters, nullptr);
      continue;
    }
    auto & guard = guards[segment.GetMwmId()];
    if (!guard)
    {
      auto const mwmId = dataSource.GetMwmIdByCountryFile(numMwmIds.GetFile(segment.GetMwmId()));
      guard = std::make_unique<FeaturesLoaderGuard>(dataSource, mwmId);
    }
    FeatureID const id(guard->GetId(), segment.GetFeatureId());
    auto it = types.find(id);
    if (it == types.end())
    {
      std::vector<std::string> names;
      if (auto feature = guard->GetFeatureByIndex(segment.GetFeatureId()))
        for (uint32_t const type : feature::TypesHolder(*feature))
          names.push_back(classif().GetReadableObjectName(type));
      it = types.emplace(id, std::move(names)).first;
    }
    fn(i, meters, &it->second);
  }
}
}  // namespace

bool IsBridgeOrTunnel(std::vector<std::string> const & types)
{
  return std::any_of(types.begin(), types.end(), [](std::string const & type)
  { return type.starts_with("highway-") && (type.ends_with("-bridge") || type.ends_with("-tunnel")); });
}

std::vector<bool> GetBridgesAndTunnels(routing::Route const & route, DataSource const & dataSource,
                                       routing::NumMwmIds const & numMwmIds)
{
  std::vector<bool> level(route.GetRouteSegments().size(), false);
  ForEachRoadSegment(route, dataSource, numMwmIds, [&](size_t i, double, std::vector<std::string> const * types)
  { level[i] = types && IsBridgeOrTunnel(*types); });
  return level;
}

std::vector<uint32_t> GetGroundSegments(routing::Route const & route)
{
  auto const & segments = route.GetRouteSegments();
  if (std::ranges::none_of(segments, [](auto const & s) { return s.GetSegment().IsRealSegment(); }))
    return {};
  std::vector<uint32_t> ground;
  auto const & line = route.GetPoly().GetPoints();
  ASSERT_EQUAL(line.size(), segments.size() + 1, ());
  // The router tells a part of a road as the road: what it builds itself is only the way to it.
  for (size_t i = 0; i < segments.size(); ++i)
    if (!segments[i].GetSegment().IsRealSegment() &&
        mercator::DistanceOnEarth(line[i], line[i + 1]) >= kMinGroundMeters)
      ground.push_back(static_cast<uint32_t>(i));
  return ground;
}

RouteComposition GetRouteComposition(routing::Route const & route, DataSource const & dataSource,
                                     routing::NumMwmIds const & numMwmIds)
{
  RouteComposition composition;
  ForEachRoadSegment(route, dataSource, numMwmIds, [&](size_t, double meters, std::vector<std::string> const * types)
  {
    if (meters <= 0)
      return;
    // What the route builds between the roads.
    auto const surface = types ? RouteComposition::GetSurface(*types) : RouteComposition::Surface::PavedGood;
    auto const way = types ? RouteComposition::GetWay(*types) : RouteComposition::Way::Other;
    composition.m_surfaceMeters[static_cast<size_t>(surface)] += meters;
    composition.m_wayMeters[static_cast<size_t>(way)] += meters;
    if (types && RouteComposition::IsTrail(*types))
      composition.m_trailMeters += meters;
  });
  return composition;
}
}  // namespace wearable
