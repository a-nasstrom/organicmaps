#pragma once

#include "wearable/guidance.hpp"
#include "wearable/route_composition.hpp"

#include "routing/route.hpp"
#include "routing/router_delegate.hpp"
#include "routing/routing_callbacks.hpp"
#include "routing/routing_options.hpp"
#include "routing/vehicle_mask.hpp"

#include "kml/type_utils.hpp"

#include "indexer/feature_decl.hpp"
#include "indexer/route_relation.hpp"

#include "geometry/point2d.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class DataSource;

namespace routing
{
class IndexRouter;
}  // namespace routing

namespace storage
{
class CountryInfoGetter;
class CountryTree;
}  // namespace storage

namespace traffic
{
class TrafficCache;
}  // namespace traffic

namespace wearable
{
// A hiking, walking or cycling route of the map data (an OSM route relation).
struct Trail
{
  FeatureID m_relation;
  std::string m_name;  // the name, or the ref when there is no name
  feature::RouteRelationBase::Type m_type = feature::RouteRelationBase::Type::Hiking;
  uint32_t m_color = 0;         // ARGB
  double m_distanceMeters = 0;  // to its nearest road
};

// The roads a watch offers to avoid. For a walk not the unpaved ones, though the router can: "prefer paved" is for it.
routing::RoutingOptions::RoadType GetAvoidableRoads(routing::VehicleType type);

// Builds routes on the watch with the maps registered in the data source, without the phone.
// Call Build from one thread at a time, off the UI thread: it takes up to seconds. The data source may
// be read by the renderer at the same time. Countries data (borders and the countries tree) is loaded
// on the first build.
class RouteBuilder
{
public:
  explicit RouteBuilder(DataSource & dataSource);
  ~RouteBuilder();

  // Country maps (file names without extension) to route over; call when the registered maps change.
  void SetCountries(std::vector<std::string> countries);

  routing::RouterResultCode Build(routing::VehicleType type, m2::PointD const & start, m2::PointD const & finish,
                                  std::shared_ptr<routing::Route> & route);
  // Through the stops in their order, as the phone's route with intermediate points: the start, the stops,
  // the finish. NeedMoreMaps when it fails and maps along it are not on the watch (FindMissingMaps).
  // With the user's course (Guidance::GetOffRouteCourse), on along the way they took off the last route when that is
  // not much longer than back. The known roads (GetRoads) cost more (other_ways::kKnownFactor), not in the time told:
  // for another way than theirs, and for its rest on the outing. Those of a map changed since are left out.
  routing::RouterResultCode Build(routing::VehicleType type, std::vector<m2::PointD> checkpoints,
                                  std::shared_ptr<routing::Route> & route,
                                  uint32_t timeoutSeconds = kBuildTimeoutSeconds,
                                  std::optional<double> const & course = {}, std::string const & knownRoads = {});
  // For many routes in a row from one place: the road graph of its map, read for one of them, stays for the next ones
  // until turned off. On the same thread as Build.
  void KeepGraph(bool isKept);
  // The roads of the routes this builder built, a small text to be kept (other_ways::ToText). Empty when the maps
  // changed since.
  std::string GetRoads(std::vector<routing::Route const *> const & routes) const;
  // Straight lines through the points, as the phone's ruler: their length, without roads or maps.
  routing::RouterResultCode BuildRuler(std::vector<m2::PointD> checkpoints, std::shared_ptr<routing::Route> & route);
  // Trails with a road within the radius, the nearest first; also those under a tap, as the phone selects
  // a route of the map by a tap on it.
  std::vector<Trail> FindTrails(m2::PointD const & center, double radiusMeters, size_t maxCount);
  // Lines of the trail with the heights of the map, also from the neighbour maps; empty if it cannot
  // be read.
  std::vector<kml::TrackGeometry> BuildTrail(FeatureID const & relation);

  // A route along the track from its first point, with a straight approach from the start, turn hints where
  // the track bends and its heights; as the phone follows tracks (routing::TrackRouter).
  routing::RouterResultCode BuildTrack(routing::VehicleType type, m2::PointD const & start,
                                       kml::TrackGeometry const & track, std::shared_ptr<routing::Route> & route);
  // The approach: the way from the user to the start of a route, a track or a trail when it is farther than
  // kApproachMeters, by the map's roads and paths for the way of travel, guided before the
  // route and not counted in it. Null nearer (the route starts at the user) or when no way is found.
  routing::RouterResultCode BuildApproach(routing::VehicleType type, m2::PointD const & user, m2::PointD const & start,
                                          std::shared_ptr<routing::Route> & approach,
                                          std::optional<double> const & course = {});
  // Farther than this from the start, the way to it is an approach by the map's roads and paths, as OsmAnd rejoins a
  // track by a route beyond 60 m: a straight line crosses rails, rivers and buildings. Nearer, the route starts at the
  // user.
  static double constexpr kApproachMeters = 60;
  // Along the track from the user: from its first point with the approach to it when that is far, straight
  // from the user otherwise.
  routing::RouterResultCode BuildTrackWithApproach(routing::VehicleType type, m2::PointD const & user,
                                                   kml::TrackGeometry const & track,
                                                   std::shared_ptr<routing::Route> & route,
                                                   std::shared_ptr<routing::Route> & approach);
  // Along a way back (GetWayBack's line and breaks) from the user, always from its first point: one track route. Over
  // its breaks, and from the user to its first point when farther than kApproachMeters, it goes by the map's roads and
  // paths, straight where none lead; `routeBreaks` tells where along the route, for Guidance::SetBreaks. All its ways
  // together take at most the time of one route: the breaks left then go straight and are built anew when the user is
  // off them (RebuildWayBack).
  routing::RouterResultCode BuildWayBack(routing::VehicleType type, m2::PointD const & user,
                                         std::vector<m2::PointD> const & line, std::vector<size_t> const & breaks,
                                         std::shared_ptr<routing::Route> & route,
                                         std::vector<RouteBreak> & routeBreaks);
  // Finds the ways over its breaks; tests give their own.
  struct WayFinder
  {
    // In at most these seconds.
    std::function<routing::RouterResultCode(m2::PointD const & from, m2::PointD const & to, uint32_t seconds,
                                            std::shared_ptr<routing::Route> & way)>
        m_find;
    // Seconds of a steady clock.
    std::function<double()> m_now;
  };
  routing::RouterResultCode BuildWayBack(routing::VehicleType type, m2::PointD const & user,
                                         std::vector<m2::PointD> const & line, std::vector<size_t> const & breaks,
                                         WayFinder const & finder, std::shared_ptr<routing::Route> & route,
                                         std::vector<RouteBreak> & routeBreaks);
  // A route the watch cannot find in this time is not worth the battery: the router gives up, as BRouter bounds its
  // search; the phone's routes take seconds.
  static uint32_t constexpr kBuildTimeoutSeconds = 30;
  // Off the way over the break the user is in: a new way from the user to its end, then the way back as it was. No
  // route when none is found: the last one is still the way.
  routing::RouterResultCode RebuildWayBack(routing::VehicleType type, m2::PointD const & user,
                                           Guidance const & guidance, std::shared_ptr<routing::Route> & route,
                                           std::vector<RouteBreak> & routeBreaks);
  // A route along the trail, as the phone follows a selected one: from the entry (a tap on the trail) on
  // the line nearest to it, in the trail's direction or `reverse`; without an entry, along the longest
  // line from its end nearer to the start.
  // With `approach`, the way to the trail is the approach when far (BuildTrackWithApproach).
  routing::RouterResultCode BuildTrailRoute(routing::VehicleType type, m2::PointD const & start,
                                            FeatureID const & relation, std::optional<m2::PointD> const & entry,
                                            bool reverse, std::shared_ptr<routing::Route> & route,
                                            std::shared_ptr<routing::Route> * approach = nullptr);

  // The surfaces and kinds of ways of a route this builder built by the roads, as the route planners tell
  // them; empty for tracks and the ruler.
  RouteComposition GetComposition(routing::Route const & route) const;
  // Whether each segment of a route this builder built by the roads is on a bridge or in a tunnel, for its
  // heights (MakeElevationProfile); empty for tracks and the ruler.
  std::vector<bool> GetBridgesAndTunnels(routing::Route const & route) const;

  // The maps a route through the points needs that are not on the watch, as the phone's router tells them
  // (routing::AbsentRegionsFinder: the regions of the points and those the route between them crosses, by
  // the world map's graph of the roads across borders). Empty when all are there.
  std::vector<std::string> FindMissingMaps(std::vector<m2::PointD> const & checkpoints);
  // Whether the watch has the map of the region at the point: a route from there can be built (none at sea).
  bool HasMapAt(m2::PointD const & point);
  // The maps under a line (a track or a trail) that are not on the watch, in the order the line reaches
  // them; its points every 200 m at least are looked up (our choice: a track's points are dense, a region
  // narrower than that is not missed by the way on it).
  std::vector<std::string> FindMissingMapsAlong(std::vector<m2::PointD> const & line);

  // Stops a build running on another thread; it returns Cancelled.
  void Cancel() { m_delegate.Cancel(); }

private:
  void LoadCountries();

  // By m_router, null when not found; `direction`: the first way only this way along it, when given.
  std::shared_ptr<routing::Route> Calculate(std::vector<m2::PointD> const & checkpoints, m2::PointD const & direction,
                                            routing::RouterResultCode & code);
  // On along the way under the user when `route` goes back along it and that is not much longer; null otherwise.
  std::shared_ptr<routing::Route> CalculateAhead(std::vector<m2::PointD> const & checkpoints, double course,
                                                 routing::Route const & route);
  std::unique_ptr<routing::IndexRouter> MakeRouter(routing::VehicleType type);
  bool HasMap(std::string const & countryId) const;

  DataSource & m_dataSource;
  std::vector<std::string> m_countries;
  std::unique_ptr<storage::CountryInfoGetter> m_countryInfo;
  std::unique_ptr<storage::CountryTree> m_countryTree;
  std::unique_ptr<traffic::TrafficCache> m_traffic;
  std::unique_ptr<routing::IndexRouter> m_router;
  bool m_isGraphKept = false;
  // The maps of m_router, by its numbers of them in the route's segments.
  std::shared_ptr<routing::NumMwmIds> m_numMwmIds;
  // All the maps of the countries tree, for the world map's graph across borders.
  std::shared_ptr<routing::NumMwmIds> m_allMwmIds;
  routing::VehicleType m_routerType = routing::VehicleType::Count;
  routing::RouterDelegate m_delegate;
};
}  // namespace wearable
