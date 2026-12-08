#include "wearable/route_composition.hpp"

#include "routing/route.hpp"
#include "routing/segment.hpp"

#include "routing_common/num_mwm_id.hpp"

#include "indexer/classificator.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"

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

RouteComposition GetRouteComposition(routing::Route const & route, DataSource const & dataSource,
                                     routing::NumMwmIds const & numMwmIds)
{
  RouteComposition composition;
  std::map<FeatureID, std::pair<RouteComposition::Surface, RouteComposition::Way>> kinds;
  std::map<routing::NumMwmId, std::unique_ptr<FeaturesLoaderGuard>> guards;
  double previous = 0;
  for (auto const & routeSegment : route.GetRouteSegments())
  {
    double const meters = routeSegment.GetDistFromBeginningMeters() - previous;
    previous = routeSegment.GetDistFromBeginningMeters();
    auto const & segment = routeSegment.GetSegment();
    if (meters <= 0)
      continue;
    if (!segment.IsRealSegment() || !numMwmIds.ContainsFileForMwm(segment.GetMwmId()))
    {
      composition.m_wayMeters[static_cast<size_t>(RouteComposition::Way::Other)] += meters;
      composition.m_surfaceMeters[static_cast<size_t>(RouteComposition::Surface::PavedGood)] += meters;
      continue;
    }

    auto & guard = guards[segment.GetMwmId()];
    if (!guard)
    {
      auto const mwmId = dataSource.GetMwmIdByCountryFile(numMwmIds.GetFile(segment.GetMwmId()));
      guard = std::make_unique<FeaturesLoaderGuard>(dataSource, mwmId);
    }
    FeatureID const id(guard->GetId(), segment.GetFeatureId());
    auto it = kinds.find(id);
    if (it == kinds.end())
    {
      std::vector<std::string> types;
      if (auto feature = guard->GetFeatureByIndex(segment.GetFeatureId()))
        for (uint32_t const type : feature::TypesHolder(*feature))
          types.push_back(classif().GetReadableObjectName(type));
      it =
          kinds.emplace(id, std::make_pair(RouteComposition::GetSurface(types), RouteComposition::GetWay(types))).first;
    }
    composition.m_surfaceMeters[static_cast<size_t>(it->second.first)] += meters;
    composition.m_wayMeters[static_cast<size_t>(it->second.second)] += meters;
  }
  return composition;
}
}  // namespace wearable
