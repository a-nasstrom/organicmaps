#include "wearable/route_builder.hpp"

#include "wearable/other_ways.hpp"
#include "wearable/track_hints.hpp"

#include "cpu_render/tile_renderer.hpp"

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
#include "base/math.hpp"
#include "base/scope_guard.hpp"
#include "base/timer.hpp"

#include "defines.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <optional>

namespace wearable
{
using namespace routing;

namespace
{
// A start this near a way is on it, the GPS's error aside: the route starts there. From beside it the router takes a
// road 20-40 m away as readily, for a slightly shorter route, and leads the user off the path across the ground (our
// choice: the usual error, less than half the way to a path's neighbour).
double constexpr kOnWayMeters = 10;
// So are a stop and the finish, picked by a finger: it misses by some 2 mm, 15 m on a map near enough to tell a path
// from the road beside it (our choice).
double constexpr kPickedOnWayMeters = 15;

// The user went off the route on another way: on along it, when back is shorter by no more than this share of the time
// and this many seconds, some 250 m on foot (our choice).
double constexpr kAheadLongerShare = 0.1;
double constexpr kAheadLongerSeconds = 180;
// Where the route goes at its start: by this much of it; back when this far from the course. And it turns back later
// when it passes its start this near again.
double constexpr kStartMeters = 20;
double constexpr kBackDegrees = 120;
double constexpr kPassedStartMeters = 5;

// Whether the route goes this course at first and does not come back past its start.
bool GoesAhead(Route const & route, double course)
{
  auto const & points = route.GetPoly().GetPoints();
  auto const & start = points.front();
  bool isAway = false;
  for (size_t i = 1; i < points.size(); ++i)
  {
    m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(points[i - 1], points[i]).ClosestPointTo(start);
    if (isAway && mercator::DistanceOnEarth(start, closest) <= kPassedStartMeters)
      return false;
    double const meters = mercator::DistanceOnEarth(start, points[i]);
    if (isAway || meters < kStartMeters)
      continue;
    isAway = true;
    // Where the route is kStartMeters away, near enough.
    auto const at = points[i - 1] + (points[i] - points[i - 1]) * (kStartMeters / meters);
    double const bearing = math::RadToDeg(std::atan2(at.x - start.x, at.y - start.y));
    if (std::abs(std::remainder(bearing - course, 360)) > kBackDegrees)
      return false;
  }
  return true;
}

// Out of time is not found, not cancelled by the user: the app tells it.
RouterResultCode CheckTimeout(RouterResultCode code, RouterDelegate const & delegate)
{
  if (code != RouterResultCode::Cancelled ||
      delegate.GetCancellable().CancellationStatus() != base::Cancellable::Status::DeadlineExceeded)
    return code;
  LOG(LINFO, ("No route in time"));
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

RoutingOptions::RoadType GetAvoidableRoads(VehicleType type)
{
  auto const roads = RoutingOptions::GetSupportedOptions(type);
  return type == VehicleType::Pedestrian ? roads & ~RoutingOptions::Dirty : roads;
}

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

  return std::make_unique<IndexRouter>(type, true /* loadAltitudes */, parentGetter, countryFileGetter,
                                       countryRectGetter, numMwmIds, MakeNumMwmTree(*numMwmIds, info), *m_traffic,
                                       m_dataSource);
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

bool RouteBuilder::HasMapAt(m2::PointD const & point)
{
  LoadCountries();
  std::string const id = m_countryInfo->GetRegionCountryId(point);
  return !id.empty() && HasMap(id);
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
      trail.m_color = cpu_render::GetTrailColor(type, relation.GetColor()).GetARGB();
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
                                             std::shared_ptr<Route> & approach, std::optional<double> const & course)
{
  approach.reset();
  if (mercator::DistanceOnEarth(user, start) <= kApproachMeters)
    return RouterResultCode::NoError;
  return Build(type, {user, start}, approach, kBuildTimeoutSeconds, course);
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

namespace
{
// The line of a way back with its breaks measured along it.
class WayBackLine
{
public:
  explicit WayBackLine(m2::PointD const & user) : m_last(user) {}

  void Add(m2::PointD const & point)
  {
    // Without heights, as a track followed on both watches.
    m_track.emplace_back(point, geometry::kInvalidAltitude);
    m_meters += mercator::DistanceOnEarth(m_last, point);
    m_last = point;
  }
  // Over a break to the point: the way found, null for straight.
  void AddBreak(std::shared_ptr<Route> const & way, m2::PointD const & to)
  {
    double const from = m_meters;
    if (way)
      for (auto const & point : way->GetPoly().GetPoints())
        Add(point);
    Add(to);
    m_breaks.push_back({from, m_meters});
  }
  // From the user when it is the target alone.
  kml::TrackGeometry GetTrack(m2::PointD const & user) const
  {
    if (m_track.size() > 1)
      return m_track;
    kml::TrackGeometry track = {{user, geometry::kInvalidAltitude}};
    track.insert(track.end(), m_track.begin(), m_track.end());
    return track;
  }

  m2::PointD m_last;
  double m_meters = 0;
  kml::TrackGeometry m_track;
  std::vector<RouteBreak> m_breaks;
};
}  // namespace

RouterResultCode RouteBuilder::BuildWayBack(VehicleType type, m2::PointD const & user,
                                            std::vector<m2::PointD> const & line, std::vector<size_t> const & breaks,
                                            std::shared_ptr<Route> & route, std::vector<RouteBreak> & routeBreaks)
{
  base::Timer const timer;
  WayFinder const finder{
      [&](m2::PointD const & from, m2::PointD const & to, uint32_t seconds, std::shared_ptr<Route> & way)
  { return Build(type, {from, to}, way, seconds); }, [&timer] { return timer.ElapsedSeconds(); }};
  return BuildWayBack(type, user, line, breaks, finder, route, routeBreaks);
}

RouterResultCode RouteBuilder::BuildWayBack(VehicleType type, m2::PointD const & user,
                                            std::vector<m2::PointD> const & line, std::vector<size_t> const & breaks,
                                            WayFinder const & finder, std::shared_ptr<Route> & route,
                                            std::vector<RouteBreak> & routeBreaks)
{
  route.reset();
  routeBreaks.clear();
  if (line.empty())
    return RouterResultCode::RouteNotFound;
  double const deadline = finder.m_now() + kBuildTimeoutSeconds;
  WayBackLine way(user);
  auto nextBreak = breaks.begin();
  for (size_t i = 0; i < line.size(); ++i)
  {
    bool const isBreak = nextBreak != breaks.end() && *nextBreak == i;
    if (isBreak)
      ++nextBreak;
    else if (i > 0 || mercator::DistanceOnEarth(user, line[i]) <= kApproachMeters)
    {
      way.Add(line[i]);
      continue;
    }
    std::shared_ptr<Route> found;
    double const left = deadline - finder.m_now();
    if (left >= 1 && mercator::DistanceOnEarth(way.m_last, line[i]) > kApproachMeters)
    {
      auto const code = finder.m_find(way.m_last, line[i], static_cast<uint32_t>(left), found);
      if (code == RouterResultCode::Cancelled)
        return code;
      if (code != RouterResultCode::NoError)
        found.reset();
    }
    way.AddBreak(found, line[i]);
  }
  auto const code = BuildTrack(type, user, way.GetTrack(user), route);
  if (code == RouterResultCode::NoError)
    routeBreaks = std::move(way.m_breaks);
  return code;
}

RouterResultCode RouteBuilder::RebuildWayBack(VehicleType type, m2::PointD const & user, Guidance const & guidance,
                                              std::shared_ptr<Route> & route, std::vector<RouteBreak> & routeBreaks)
{
  route.reset();
  routeBreaks.clear();
  auto const current = guidance.GetCurrentBreak();
  if (!current)
    return RouterResultCode::RouteNotFound;
  auto const & breaks = guidance.GetBreaks();
  double const endMeters = breaks[*current].m_toMeters;
  auto const & points = guidance.GetRoute().GetPoly().GetPoints();
  auto const & ends = guidance.GetRoute().GetSegDistanceMeters();
  // The break ends at a point of the route.
  size_t next = 1;
  while (next + 1 < points.size() && ends[next - 1] < endMeters - 0.5)
    ++next;

  std::shared_ptr<Route> found;
  if (auto const code = BuildApproach(type, user, points[next], found); code != RouterResultCode::NoError)
    return code;
  WayBackLine way(user);
  way.AddBreak(found, points[next]);
  double const shift = way.m_meters - ends[next - 1];
  for (size_t i = next + 1; i < points.size(); ++i)
    way.Add(points[i]);
  for (size_t i = *current + 1; i < breaks.size(); ++i)
    way.m_breaks.push_back({breaks[i].m_fromMeters + shift, breaks[i].m_toMeters + shift});
  auto const code = BuildTrack(type, user, way.GetTrack(user), route);
  if (code == RouterResultCode::NoError)
    routeBreaks = std::move(way.m_breaks);
  return code;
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
  UpdateTrackHints(m_dataSource, *route);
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

std::shared_ptr<Route> RouteBuilder::Calculate(std::vector<m2::PointD> const & checkpoints,
                                               m2::PointD const & direction, RouterResultCode & code)
{
  RoutesResult result("watch", 0 /* routesId */);
  code = CheckTimeout(
      m_router->CalculateRoute(Checkpoints(std::vector<m2::PointD>(checkpoints)), direction,
                               false /* adjustToPrevRoute */, false /* needAlternatives */, m_delegate, result),
      m_delegate);
  if (code != RouterResultCode::NoError || !result.IsValid())
    return {};
  auto route = std::make_shared<Route>(result.GetActive());
  route->SetRoutingSettings(GetRoutingSettings(m_routerType));
  return route;
}

std::shared_ptr<Route> RouteBuilder::CalculateAhead(std::vector<m2::PointD> const & checkpoints, double course,
                                                    Route const & route)
{
  EdgeProj onWay;
  if (GoesAhead(route, course) || !m_router->FindClosestProjectionToRoad(
                                      checkpoints.front(), m2::PointD::Zero() /* direction */, kOnWayMeters, onWay))
    return {};
  double const radians = math::DegToRad(course);
  m2::PointD direction = onWay.m_edge.GetDirection();
  if (m2::DotProduct(direction, m2::PointD(std::sin(radians), std::cos(radians))) < 0)
    direction = -direction;
  RouterResultCode code;
  auto ahead = Calculate(checkpoints, direction, code);
  double const seconds = route.GetTotalTimeSec();
  if (!ahead || !GoesAhead(*ahead, course) ||
      ahead->GetTotalTimeSec() > seconds + std::min(kAheadLongerShare * seconds, kAheadLongerSeconds))
    return {};
  return ahead;
}

void RouteBuilder::KeepGraph(bool isKept)
{
  m_isGraphKept = isKept;
  if (m_router)
    m_router->KeepGraph(isKept);
}

std::string RouteBuilder::GetRoads(std::vector<Route const *> const & routes) const
{
  // The segments tell the maps by the router's numbers of them, the same until the maps change.
  return m_router ? other_ways::ToText(routes, *m_numMwmIds, m_dataSource) : std::string();
}

RouterResultCode RouteBuilder::Build(VehicleType type, std::vector<m2::PointD> checkpoints,
                                     std::shared_ptr<Route> & route, uint32_t timeoutSeconds,
                                     std::optional<double> const & course, std::string const & knownRoads)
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
    m_router->KeepGraph(m_isGraphKept);
  }

  m_router->SetKnownSegments(other_ways::FromText(knownRoads, *m_numMwmIds, m_dataSource), other_ways::kKnownFactor);
  SCOPE_GUARD(forget, [this] { m_router->SetKnownSegments({}, 1 /* factor */); });

  // Without options in the delegate, the router avoids the roads the user chose, as on the phone.
  m_delegate.Reset();
  m_delegate.SetTimeout(timeoutSeconds);
  RouterResultCode code;
  m_router->SetOnWayRadius(kOnWayMeters, kPickedOnWayMeters);
  route = Calculate(checkpoints, m2::PointD::Zero() /* direction */, code);
  if (!route)
  {
    LOG(LINFO, ("No route", code));
    // As the phone's AsyncRouter: maps missing along the way tell more than the router's failure (its points
    // are not found on a map that is not there).
    if (code != RouterResultCode::Cancelled && !FindMissingMaps(checkpoints).empty())
      return RouterResultCode::NeedMoreMaps;
  }
  if (code == RouterResultCode::RouteNotFound)
  {
    // The way under a point may be cut off from the others (steps, the lanes of a bus station): to any near it.
    m_router->SetOnWayRadius(0, 0);
    m_delegate.SetTimeout(timeoutSeconds);
    route = Calculate(checkpoints, m2::PointD::Zero() /* direction */, code);
  }
  if (!route)
    return code == RouterResultCode::NoError ? RouterResultCode::RouteNotFound : code;
  if (course)
    if (auto ahead = CalculateAhead(checkpoints, *course, *route))
      route = std::move(ahead);
  return code;
}
}  // namespace wearable
