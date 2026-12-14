#pragma once

#include "wearable/route_composition.hpp"

#include "routing/route.hpp"
#include "routing/router_delegate.hpp"
#include "routing/routing_callbacks.hpp"
#include "routing/vehicle_mask.hpp"

#include "kml/type_utils.hpp"

#include "indexer/feature_decl.hpp"
#include "indexer/route_relation.hpp"

#include "geometry/point2d.hpp"

#include <cstdint>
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
  // the finish. NeedMoreMaps when it fails and maps along it are not on the watch (FindMissingMaps). By car the route leaves the start in the direction the user moves (mercator, zero when not
  // known), as the phone's: not back across the road or with a U-turn.
  routing::RouterResultCode Build(routing::VehicleType type, std::vector<m2::PointD> checkpoints,
                                  std::shared_ptr<routing::Route> & route,
                                  m2::PointD const & direction = m2::PointD::Zero());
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
  // 60 m, by the map's roads and paths for the way of travel (public transport walked to), guided before the
  // route and not counted in it. Null nearer (the route starts at the user) or when no way is found.
  routing::RouterResultCode BuildApproach(routing::VehicleType type, m2::PointD const & user, m2::PointD const & start,
                                          std::shared_ptr<routing::Route> & approach);
  // Along the track from the user: from its first point with the approach to it when that is far, straight
  // from the user otherwise.
  routing::RouterResultCode BuildTrackWithApproach(routing::VehicleType type, m2::PointD const & user,
                                                   kml::TrackGeometry const & track,
                                                   std::shared_ptr<routing::Route> & route,
                                                   std::shared_ptr<routing::Route> & approach);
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
  // The maps under a line (a track or a trail) that are not on the watch, in the order the line reaches
  // them; its points every 200 m at least are looked up (our choice: a track's points are dense, a region
  // narrower than that is not missed by the way on it).
  std::vector<std::string> FindMissingMapsAlong(std::vector<m2::PointD> const & line);

  // Stops a build running on another thread; it returns Cancelled.
  void Cancel() { m_delegate.Cancel(); }

private:
  void LoadCountries();

  std::unique_ptr<routing::IndexRouter> MakeRouter(routing::VehicleType type);
  bool HasMap(std::string const & countryId) const;

  DataSource & m_dataSource;
  std::vector<std::string> m_countries;
  std::unique_ptr<storage::CountryInfoGetter> m_countryInfo;
  std::unique_ptr<storage::CountryTree> m_countryTree;
  std::unique_ptr<traffic::TrafficCache> m_traffic;
  std::unique_ptr<routing::IndexRouter> m_router;
  // The maps of m_router, by its numbers of them in the route's segments.
  std::shared_ptr<routing::NumMwmIds> m_numMwmIds;
  // All the maps of the countries tree, for the world map's graph across borders.
  std::shared_ptr<routing::NumMwmIds> m_allMwmIds;
  routing::VehicleType m_routerType = routing::VehicleType::Count;
  routing::RouterDelegate m_delegate;
};
}  // namespace wearable
