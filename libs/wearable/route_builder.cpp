#include "wearable/route_builder.hpp"

#include "map/relation_track.hpp"

#include "routing/absent_regions_finder.hpp"
#include "routing/checkpoints.hpp"
#include "routing/index_router.hpp"
#include "routing/routing_settings.hpp"
#include "routing/ruler_router.hpp"
#include "routing/track_router.hpp"

#include "routing_common/num_mwm_id.hpp"

#include "storage/country_info_getter.hpp"
#include "storage/country_tree.hpp"

#include "traffic/traffic_cache.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/scales.hpp"

#include "platform/country_file.hpp"
#include "platform/platform.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "base/logging.hpp"

#include "defines.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <optional>

namespace wearable
{
using namespace routing;

namespace
{
// A route the watch cannot find in this time is not worth the battery: the router gives up (Cancelled),
// as BRouter bounds its search; the phone's routes take seconds.
uint32_t constexpr kBuildTimeoutSeconds = 30;

// Out of time is not found, not cancelled by the user: the app tells it.
RouterResultCode CheckTimeout(RouterResultCode code, RouterDelegate const & delegate)
{
  if (code != RouterResultCode::Cancelled ||
      delegate.GetCancellable().CancellationStatus() != base::Cancellable::Status::DeadlineExceeded)
    return code;
  LOG(LINFO, ("No route in", kBuildTimeoutSeconds, "seconds"));
  return RouterResultCode::RouteNotFound;
}

// As storage::MakeNumMwmTree, which would link the whole Storage with its downloader.
std::unique_ptr<m4::Tree<NumMwmId>> MakeNumMwmTree(NumMwmIds const & numMwmIds,
                                                   storage::CountryInfoGetter const & countryInfo)
{
  auto tree = std::make_unique<m4::Tree<NumMwmId>>();
  numMwmIds.ForEachId([&](NumMwmId id)
  {
    mercator::ForEachRectWrapped(countryInfo.GetLimitRectForLeaf(numMwmIds.GetFile(id).GetName()),
                                 [&](m2::RectD const & rect) { tree->Add(id, rect); });
  });
  return tree;
}
}  // namespace

RouteBuilder::RouteBuilder(DataSource & dataSource)
  : m_dataSource(dataSource)
  , m_traffic(std::make_unique<traffic::TrafficCache>())
{}

RouteBuilder::~RouteBuilder() = default;

void RouteBuilder::SetCountries(std::vector<std::string> countries)
{
  if (countries == m_countries)
    return;
  m_countries = std::move(countries);
  m_router.reset();
}

void RouteBuilder::LoadCountries()
{
  if (m_countryInfo)
    return;
  m_countryInfo = storage::CountryInfoReader::CreateCountryInfoGetter(GetPlatform());
  m_countryTree = std::make_unique<storage::CountryTree>();
  storage::CountriesInfo countriesInfo;
  storage::LoadCountriesFromFile(COUNTRIES_FILE, *m_countryTree, countriesInfo);
}

std::unique_ptr<IndexRouter> RouteBuilder::MakeRouter(VehicleType type)
{
  auto numMwmIds = std::make_shared<NumMwmIds>();
  m_numMwmIds = numMwmIds;
  for (auto const & country : m_countries)
  {
    platform::CountryFile const file(country);
    if (m_dataSource.GetMwmIdByCountryFile(file).IsAlive())
      numMwmIds->RegisterFile(file);
  }

  auto const & info = *m_countryInfo;
  auto const & tree = *m_countryTree;
  // Vehicle models depend on the country: a region map takes the rules of its country.
  auto const parentGetter = [&tree](std::string const & id) -> std::string
  {
    storage::CountryTree::NodesBufferT nodes;
    tree.Find(id, nodes);
    return nodes.size() == 1 ? nodes[0]->Value().GetParent() : std::string();
  };
  auto const countryFileGetter = [&info](m2::PointD const & p) { return info.GetRegionCountryId(p); };
  auto const countryRectGetter = [&info](std::string const & id) { return info.GetLimitRectForLeaf(id); };

  bool const loadAltitudes = type != VehicleType::Car;
  return std::make_unique<IndexRouter>(type, loadAltitudes, parentGetter, countryFileGetter, countryRectGetter,
                                       numMwmIds, MakeNumMwmTree(*numMwmIds, info), *m_traffic, m_dataSource);
}

bool RouteBuilder::HasMap(std::string const & countryId) const
{
  return std::find(m_countries.begin(), m_countries.end(), countryId) != m_countries.end();
}

std::vector<std::string> RouteBuilder::FindMissingMaps(std::vector<m2::PointD> const & checkpoints)
{
  ASSERT_GREATER_OR_EQUAL(checkpoints.size(), 2, ());
  LoadCountries();
  if (!m_allMwmIds)
  {
    m_allMwmIds = std::make_shared<NumMwmIds>();
    m_countryTree->GetRoot().ForEachInSubtree([this](storage::CountryTree::Node const & node)
    {
      if (node.ChildrenCount() == 0)
        m_allMwmIds->RegisterFile(platform::CountryFile(node.Value().Name()));
    });
  }
  auto const & info = *m_countryInfo;
  AbsentRegionsFinder finder([&info](m2::PointD const & p) { return info.GetRegionCountryId(p); },
                             [this](std::string const & id) { return HasMap(id); }, m_allMwmIds, m_dataSource);
  m_delegate.Reset();
  if (finder.GenerateAbsentRegions(Checkpoints(std::vector<m2::PointD>(checkpoints)), m_delegate) ==
      RouterResultCode::InternalError)
    return {};
  auto const absent = finder.GetAbsentRegions();
  return {absent.begin(), absent.end()};
}

std::vector<std::string> RouteBuilder::FindMissingMapsAlong(std::vector<m2::PointD> const & line)
{
  double constexpr kStepMeters = 200;
  LoadCountries();
  std::vector<std::string> missing;
  auto const check = [&](m2::PointD const & point)
  {
    std::string const id = m_countryInfo->GetRegionCountryId(point);
    if (!id.empty() && !HasMap(id) && std::find(missing.begin(), missing.end(), id) == missing.end())
      missing.push_back(id);
  };
  std::optional<m2::PointD> last;
  for (size_t i = 0; i < line.size(); ++i)
  {
    if (last)
    {
      double const length = mercator::DistanceOnEarth(*last, line[i]);
      // Dense points are skipped; a long leg is looked at each step along it.
      if (length < kStepMeters && i + 1 < line.size())
        continue;
      auto const steps = static_cast<int>(length / kStepMeters);
      for (int k = 1; k < steps; ++k)
        check(*last + (line[i] - *last) * (static_cast<double>(k) / steps));
    }
    check(line[i]);
    last = line[i];
  }
  return missing;
}

std::vector<Trail> RouteBuilder::FindTrails(m2::PointD const & center, double radiusMeters, size_t maxCount)
{
  using Type = feature::RouteRelationBase::Type;
  // Trails without their own color, as in drape.
  uint32_t constexpr kDefaultColor = 0xFF800080;

  std::map<FeatureID, Trail> trails;
  m2::RectD const rect = mercator::RectByCenterXYAndSizeInMeters(center, 2 * radiusMeters);
  m_dataSource.ForEachInRect([&](FeatureType & f)
  {
    if (f.GetGeomType() != feature::GeomType::Line || f.GetRelations().empty())
      return;
    // To the line, not only its points: a tap may land between them.
    double distance = std::numeric_limits<double>::max();
    std::optional<m2::PointD> prev;
    f.ForEachPoint([&](m2::PointD const & p)
    {
      m2::PointD const closest = prev ? m2::ParametrizedSegment<m2::PointD>(*prev, p).ClosestPointTo(center) : p;
      distance = std::min(distance, mercator::DistanceOnEarth(center, closest));
      prev = p;
    }, scales::GetUpperScale());
    if (distance > radiusMeters)
      return;
    for (uint32_t const id : f.GetRelations())
    {
      FeatureID const key(f.GetID().m_mwmId, id);
      if (auto const it = trails.find(key); it != trails.end())
      {
        it->second.m_distanceMeters = std::min(it->second.m_distanceMeters, distance);
        continue;
      }
      auto reader = f.ReadRelation(id);
      Type const type = reader.GetType();
      if (type != Type::Foot && type != Type::Hiking && type != Type::Bicycle && type != Type::MTB)
        continue;
      auto const & relation = reader.GetRel();
      Trail trail;
      trail.m_relation = key;
      trail.m_name = relation.GetDefaultName();
      if (trail.m_name.empty())
        trail.m_name = relation.GetRef();
      trail.m_type = type;
      auto const color = relation.GetColor();
      trail.m_color = color == feature::RouteRelationBase::kEmptyColor ? kDefaultColor : color.GetARGB();
      trail.m_distanceMeters = distance;
      trails.emplace(key, std::move(trail));
    }
  }, rect, scales::GetUpperScale());

  std::vector<Trail> result;
  result.reserve(trails.size());
  for (auto & [id, trail] : trails)
    if (!trail.m_name.empty())
      result.push_back(std::move(trail));
  std::sort(result.begin(), result.end(),
            [](Trail const & l, Trail const & r) { return l.m_distanceMeters < r.m_distanceMeters; });
  if (result.size() > maxCount)
    result.resize(maxCount);
  return result;
}

std::vector<kml::TrackGeometry> RouteBuilder::BuildTrail(FeatureID const & relation)
{
  LoadCountries();
  RelationTrackBuilder builder(m_dataSource, FeatureID(), m_countryInfo.get());
  auto data = builder.Build(relation);
  std::vector<kml::TrackGeometry> lines;
  if (!data)
    return lines;
  lines.reserve(data->m_lines.size());
  for (auto & line : data->m_lines)
    lines.push_back(std::move(line.m_points));
  return lines;
}

RouterResultCode RouteBuilder::BuildApproach(VehicleType type, m2::PointD const & user, m2::PointD const & start,
                                             std::shared_ptr<Route> & approach)
{
  // Farther than this from the start, the way to it is an approach by the map's roads and paths, as OsmAnd
  // rejoins a track by a route beyond 60 m: a straight line crosses rails, rivers and buildings. Nearer, the
  // route starts at the user.
  double constexpr kApproachMeters = 60;
  approach.reset();
  if (mercator::DistanceOnEarth(user, start) <= kApproachMeters)
    return RouterResultCode::NoError;
  // Public transport is not taken to a start: it is walked to.
  return Build(type == VehicleType::Transit ? VehicleType::Pedestrian : type, user, start, approach);
}

RouterResultCode RouteBuilder::BuildTrackWithApproach(VehicleType type, m2::PointD const & user,
                                                      kml::TrackGeometry const & track, std::shared_ptr<Route> & route,
                                                      std::shared_ptr<Route> & approach)
{
  route.reset();
  approach.reset();
  if (track.size() < 2)
    return RouterResultCode::RouteNotFound;
  // Without a way to the track found, straight to it, as the phone.
  if (BuildApproach(type, user, track.front().GetPoint(), approach) != RouterResultCode::NoError)
    approach.reset();
  return BuildTrack(type, approach ? track.front().GetPoint() : user, track, route);
}

RouterResultCode RouteBuilder::BuildTrack(VehicleType type, m2::PointD const & start, kml::TrackGeometry const & track,
                                          std::shared_ptr<Route> & route)
{
  route.reset();
  if (track.size() < 2)
    return RouterResultCode::RouteNotFound;
  auto data = std::make_shared<TrackFollowingData>();
  data->m_points = track;
  TrackRouter router(type, std::move(data));

  m_delegate.Reset();
  m_delegate.SetTimeout(kBuildTimeoutSeconds);
  RoutesResult result("watch-track", 0 /* routesId */);
  RouterResultCode const code = CheckTimeout(
      router.CalculateRoute(Checkpoints(start, track.back().GetPoint()), m2::PointD::Zero(),
                            false /* adjustToPrevRoute */, false /* needAlternatives */, m_delegate, result),
      m_delegate);
  if (code != RouterResultCode::NoError || !result.IsValid())
    return code == RouterResultCode::NoError ? RouterResultCode::RouteNotFound : code;
  // As RoutingSession::AssignRoute.
  route = std::make_shared<Route>(result.GetActive());
  route->SetRoutingSettings(GetRoutingSettings(type));
  return code;
}

namespace
{
// The nearest segment of the line to the point: the index of its end and the nearest point on it.
std::pair<size_t, m2::PointD> FindNearestSegment(kml::TrackGeometry const & line, m2::PointD const & point)
{
  std::pair<size_t, m2::PointD> nearest{1, line.front().GetPoint()};
  double nearestDistance = std::numeric_limits<double>::max();
  for (size_t i = 1; i < line.size(); ++i)
  {
    m2::PointD const p =
        m2::ParametrizedSegment<m2::PointD>(line[i - 1].GetPoint(), line[i].GetPoint()).ClosestPointTo(point);
    double const distance = mercator::DistanceOnEarth(p, point);
    if (distance < nearestDistance)
    {
      nearestDistance = distance;
      nearest = {i, p};
    }
  }
  return nearest;
}
}  // namespace

RouterResultCode RouteBuilder::BuildTrailRoute(VehicleType type, m2::PointD const & start, FeatureID const & relation,
                                               std::optional<m2::PointD> const & entry, bool reverse,
                                               std::shared_ptr<Route> & route, std::shared_ptr<Route> * approach)
{
  auto const build = [&](kml::TrackGeometry const & track)
  {
    return approach ? BuildTrackWithApproach(type, start, track, route, *approach)
                    : BuildTrack(type, start, track, route);
  };
  route.reset();
  auto lines = BuildTrail(relation);
  std::erase_if(lines, [](auto const & line) { return line.size() < 2; });
  if (lines.empty())
    return RouterResultCode::RouteNotFound;

  if (!entry)
  {
    auto & track = *std::max_element(lines.begin(), lines.end(),
                                     [](auto const & l, auto const & r) { return l.size() < r.size(); });
    if (mercator::DistanceOnEarth(start, track.back().GetPoint()) <
        mercator::DistanceOnEarth(start, track.front().GetPoint()))
    {
      std::reverse(track.begin(), track.end());
    }
    return build(track);
  }

  // The line under the tap, and what is left of it from there.
  auto & line = *std::min_element(lines.begin(), lines.end(), [&](auto const & l, auto const & r)
  {
    return mercator::DistanceOnEarth(*entry, FindNearestSegment(l, *entry).second) <
           mercator::DistanceOnEarth(*entry, FindNearestSegment(r, *entry).second);
  });
  if (reverse)
    std::reverse(line.begin(), line.end());
  auto const [next, point] = FindNearestSegment(line, *entry);
  kml::TrackGeometry track;
  track.reserve(line.size() - next + 1);
  track.emplace_back(point, line[next - 1].GetAltitude());
  track.insert(track.end(), line.begin() + static_cast<std::ptrdiff_t>(next), line.end());
  if (track.size() < 2)
    return RouterResultCode::RouteNotFound;
  return build(track);
}

RouteComposition RouteBuilder::GetComposition(Route const & route) const
{
  if (!m_numMwmIds)
    return {};
  return GetRouteComposition(route, m_dataSource, *m_numMwmIds);
}

std::vector<bool> RouteBuilder::GetBridgesAndTunnels(Route const & route) const
{
  if (!m_numMwmIds)
    return {};
  return wearable::GetBridgesAndTunnels(route, m_dataSource, *m_numMwmIds);
}

RouterResultCode RouteBuilder::BuildRuler(std::vector<m2::PointD> checkpoints, std::shared_ptr<Route> & route)
{
  ASSERT_GREATER_OR_EQUAL(checkpoints.size(), 2, ());
  route.reset();
  m_delegate.Reset();
  RoutesResult result("watch-ruler", 0 /* routesId */);
  // Its methods are reached through IRouter, as RoutingManager uses it.
  std::unique_ptr<IRouter> const ruler = std::make_unique<RulerRouter>();
  RouterResultCode const code =
      ruler->CalculateRoute(Checkpoints(std::move(checkpoints)), m2::PointD::Zero(), false /* adjustToPrevRoute */,
                            false /* needAlternatives */, m_delegate, result);
  if (code != RouterResultCode::NoError || !result.IsValid())
    return code == RouterResultCode::NoError ? RouterResultCode::RouteNotFound : code;
  route = std::make_shared<Route>(result.GetActive());
  // As the phone's ruler, timed as a walk.
  route->SetRoutingSettings(GetRoutingSettings(VehicleType::Pedestrian));
  return code;
}

RouterResultCode RouteBuilder::Build(VehicleType type, m2::PointD const & start, m2::PointD const & finish,
                                     std::shared_ptr<Route> & route)
{
  return Build(type, {start, finish}, route);
}

RouterResultCode RouteBuilder::Build(VehicleType type, std::vector<m2::PointD> checkpoints,
                                     std::shared_ptr<Route> & route, m2::PointD const & direction)
{
  ASSERT_GREATER_OR_EQUAL(checkpoints.size(), 2, ());
  route.reset();
  if (m_countries.empty())
    return RouterResultCode::NeedMoreMaps;

  LoadCountries();
  if (!m_router || m_routerType != type)
  {
    m_router = MakeRouter(type);
    m_routerType = type;
  }

  // Without options in the delegate, the router avoids the roads the user chose, as on the phone.
  m_delegate.Reset();
  m_delegate.SetTimeout(kBuildTimeoutSeconds);
  RoutesResult result("watch", 0 /* routesId */);
  std::vector<m2::PointD> const points = checkpoints;
  RouterResultCode const code = CheckTimeout(
      m_router->CalculateRoute(Checkpoints(std::move(checkpoints)),
                               GetRoutingSettings(type).m_useDirectionForRouteBuilding ? direction : m2::PointD::Zero(),
                               false /* adjustToPrevRoute */, false /* needAlternatives */, m_delegate, result),
      m_delegate);
  if (code != RouterResultCode::NoError || !result.IsValid())
  {
    LOG(LINFO, ("No route", code));
    // As the phone's AsyncRouter: maps missing along the way tell more than the router's failure (its points
    // are not found on a map that is not there).
    if (code != RouterResultCode::Cancelled && !FindMissingMaps(points).empty())
      return RouterResultCode::NeedMoreMaps;
    return code == RouterResultCode::NoError ? RouterResultCode::RouteNotFound : code;
  }
  route = std::make_shared<Route>(result.GetActive());
  route->SetRoutingSettings(GetRoutingSettings(type));
  return code;
}
}  // namespace wearable
