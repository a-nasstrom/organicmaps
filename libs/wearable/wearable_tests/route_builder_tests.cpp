#include "testing/testing.hpp"

#include "wearable/elevation_profile.hpp"
#include "wearable/map_matching.hpp"
#include "wearable/phone_route.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_composition.hpp"
#include "wearable/wearable_framework.hpp"

#include "routing/routing_options.hpp"

#include "platform/platform.hpp"

#include "base/file_name_utils.hpp"
#include "base/math.hpp"

#include "geometry/angles.hpp"
#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <memory>
#include <string>

namespace route_builder_tests
{
using namespace wearable;

UNIT_TEST(RouteBuilder_NeedsMaps)
{
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<routing::Route> route;
  auto const code = builder.Build(routing::VehicleType::Pedestrian, mercator::FromLatLon(53.9, 27.56),
                                  mercator::FromLatLon(53.91, 27.57), route);
  TEST_EQUAL(code, routing::RouterResultCode::NeedMoreMaps, ());
  TEST(!route, ());
}

UNIT_TEST(RouteBuilder_StartWithoutItsMap)
{
  // The watch has some map, but not the one of the region the user is in.
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  RouteBuilder builder(framework.GetDataSource());
  builder.SetCountries({"minsk-pass"});
  std::shared_ptr<routing::Route> route;
  auto const code = builder.Build(routing::VehicleType::Pedestrian, mercator::FromLatLon(42.5, 1.5),
                                  mercator::FromLatLon(42.51, 1.52), route);
  TEST_EQUAL(code, routing::RouterResultCode::NeedMoreMaps, ());
  TEST(!route, ());
}

UNIT_TEST(RouteBuilder_Ruler)
{
  // No maps: the ruler measures straight lines.
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::vector<m2::PointD> const points = {mercator::FromLatLon(53.9, 27.56), mercator::FromLatLon(53.91, 27.56),
                                          mercator::FromLatLon(53.91, 27.58)};
  std::shared_ptr<routing::Route> route;
  TEST_EQUAL(builder.BuildRuler(points, route), routing::RouterResultCode::NoError, ());
  TEST(route, ());
  double const length =
      mercator::DistanceOnEarth(points[0], points[1]) + mercator::DistanceOnEarth(points[1], points[2]);
  TEST_ALMOST_EQUAL_ABS(route->GetTotalDistanceMeters(), length, 1.0, ());
  // Through the stop.
  auto const & polyline = route->GetPoly().GetPoints();
  TEST(std::find(polyline.begin(), polyline.end(), points[1]) != polyline.end(), ());
}
// Not a test: what a walk over the Kreuzbergl in Klagenfurt goes along, on the map given by OMIM_ROUTE_MAP.
// The way to a track from afar is an approach of its own by the map's roads and paths, not straight across the
// rails, and the track's route starts at its first point; nearby, or without maps, straight from the user as the
// phone's, without an approach.
UNIT_TEST(RouteBuilder_TrackApproachRealMap)
{
  m2::PointD const user = mercator::FromLatLon(46.62128, 14.28600);
  kml::TrackGeometry const track = {{mercator::FromLatLon(46.6285, 14.2860), geometry::kDefaultAltitudeMeters},
                                    {mercator::FromLatLon(46.6300, 14.2875), geometry::kDefaultAltitudeMeters}};
  m2::PointD const entry = track.front().GetPoint();
  double const straight = mercator::DistanceOnEarth(user, entry);
  auto const longestLeg = [](std::vector<m2::PointD> const & points)
  {
    double longest = 0;
    for (size_t i = 1; i < points.size(); ++i)
      longest = std::max(longest, mercator::DistanceOnEarth(points[i - 1], points[i]));
    return longest;
  };

  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<routing::Route> route;
  std::shared_ptr<routing::Route> approach;
  // Without maps: no approach, straight from the user.
  TEST_EQUAL(builder.BuildTrackWithApproach(routing::VehicleType::Pedestrian, user, track, route, approach),
             routing::RouterResultCode::NoError, ());
  TEST(!approach, ());
  TEST(route->GetPoly().GetPoints().front().EqualDxDy(user, mercator::kPointEqualityEps), ());

  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  TEST(framework.RegisterMap(path), ());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  TEST_EQUAL(builder.BuildTrackWithApproach(routing::VehicleType::Pedestrian, user, track, route, approach),
             routing::RouterResultCode::NoError, ());
  TEST(approach, ());
  auto const & way = approach->GetPoly().GetPoints();
  LOG(LINFO, ("Straight", straight, "the approach", way.size(), "points,", approach->GetTotalDistanceMeters(),
              "m, the longest leg", longestLeg(way)));
  TEST_GREATER(way.size(), 3, ());
  TEST_LESS(longestLeg(way), 0.8 * straight, ());
  // The track's route is the track: from its first point, its length.
  TEST_LESS(mercator::DistanceOnEarth(route->GetPoly().GetPoints().front(), entry), 1.0, ());
  TEST_ALMOST_EQUAL_ABS(route->GetTotalDistanceMeters(), mercator::DistanceOnEarth(entry, track.back().GetPoint()), 1.0,
                        ());

  // Within 60 m: no approach, straight from the user.
  m2::PointD const near = mercator::FromLatLon(46.62815, 14.2860);
  TEST_EQUAL(builder.BuildTrackWithApproach(routing::VehicleType::Pedestrian, near, track, route, approach),
             routing::RouterResultCode::NoError, ());
  TEST(!approach, ());
  TEST(route->GetPoly().GetPoints().front().EqualDxDy(near, mercator::kPointEqualityEps), ());
}

// The phone's route taken over far from it: the approach by the map's roads to its start, or to where it goes on.
UNIT_TEST(RouteBuilder_PhoneRouteApproachRealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  auto const type = routing::VehicleType::Pedestrian;
  std::shared_ptr<routing::Route> planned;
  TEST_EQUAL(
      builder.Build(type, mercator::FromLatLon(46.6240, 14.3080), mercator::FromLatLon(46.6290, 14.3230), planned),
      routing::RouterResultCode::NoError, ());
  std::vector<ms::LatLon> line;
  for (auto const & point : planned->GetPoly().GetPoints())
    line.push_back(mercator::ToLatLon(point));
  double const total = planned->GetTotalDistanceMeters();

  // 400 m from its start; near its finish; from the start again with 1 km left.
  ms::LatLon const nearStart(46.6215, 14.3040), nearFinish(46.6300, 14.3260);
  for (auto const & [user, left] : {std::pair(nearStart, -1.0), {nearFinish, -1.0}, {nearStart, 1000.0}})
  {
    kml::TrackGeometry track;
    for (auto const & point : phone_route::GetHandOverLine(line, left, user))
      track.emplace_back(mercator::FromLatLon(point), geometry::kDefaultAltitudeMeters);
    std::shared_ptr<routing::Route> route, approach;
    TEST_EQUAL(builder.BuildTrackWithApproach(type, mercator::FromLatLon(user), track, route, approach),
               routing::RouterResultCode::NoError, ());
    TEST(approach, (user, left));
    LOG(LINFO, ("From", user, "the approach", approach->GetTotalDistanceMeters(), "m, the route",
                route->GetTotalDistanceMeters(), "of", total));
    TEST_GREATER(approach->GetPoly().GetSize(), 3, ());
    if (left < 0)
      TEST_ALMOST_EQUAL_ABS(route->GetTotalDistanceMeters(), total, 5.0, ());
    else
      TEST_LESS(route->GetTotalDistanceMeters(), left + 5, ());
  }
}

UNIT_TEST(RouteBuilder_CompositionRealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  std::shared_ptr<routing::Route> route;
  TEST_EQUAL(builder.Build(routing::VehicleType::Pedestrian, mercator::FromLatLon(46.6215, 14.2878),
                           mercator::FromLatLon(46.6307, 14.2586), route),
             routing::RouterResultCode::NoError, ());
  auto const composition = builder.GetComposition(*route);
  LOG(LINFO, ("Length", route->GetTotalDistanceMeters(), "surfaces", composition.m_surfaceMeters, "ways",
              composition.m_wayMeters));
  // Every meter is of some surface and some way.
  TEST_ALMOST_EQUAL_ABS(composition.GetTotalMeters(), route->GetTotalDistanceMeters(), 1.0, ());
  double surfaces = 0;
  for (double const meters : composition.m_surfaceMeters)
    surfaces += meters;
  TEST_ALMOST_EQUAL_ABS(surfaces, composition.GetTotalMeters(), 1e-6, ());
}

UNIT_TEST(RouteBuilder_AvoidableRoads)
{
  using enum routing::RoutingOptions::Road;
  TEST_EQUAL(GetAvoidableRoads(routing::VehicleType::Pedestrian), Ferry | Steps | DifficultTrail, ());
  TEST_EQUAL(GetAvoidableRoads(routing::VehicleType::Bicycle), Ferry | Dirty | Steps, ());
}

// The roads to avoid, as the watch's settings save them, change the route: here difficult trails on a walk up to
// the Dobratsch from the south.
UNIT_TEST(RouteBuilder_AvoidRealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  auto const saved = routing::RoutingOptions::LoadFromSettings(routing::VehicleType::Pedestrian);
  auto const build = [&](routing::RoutingOptions const & options)
  {
    routing::RoutingOptions::SaveToSettings(routing::VehicleType::Pedestrian, options);
    std::shared_ptr<routing::Route> route;
    TEST_EQUAL(builder.Build(routing::VehicleType::Pedestrian, mercator::FromLatLon(46.5700, 13.6700),
                             mercator::FromLatLon(46.6050, 13.6720), route),
               routing::RouterResultCode::NoError, ());
    return route;
  };
  auto const usual = build({});
  routing::RoutingOptions avoid;
  avoid.Add(routing::RoutingOptions::Road::DifficultTrail);
  auto const avoiding = build(avoid);
  routing::RoutingOptions::SaveToSettings(routing::VehicleType::Pedestrian, saved);
  LOG(LINFO, ("Usual", usual->GetTotalDistanceMeters(), usual->GetTotalTimeSec(), "avoiding difficult trails",
              avoiding->GetTotalDistanceMeters(), avoiding->GetTotalTimeSec()));
  // Another way, not the same one with a penalty: much of it is away from the usual route.
  auto const & usualPoints = usual->GetPoly().GetPoints();
  double const away = mercator::MetersToMercator(200);
  size_t farPoints = 0;
  auto const & points = avoiding->GetPoly().GetPoints();
  for (auto const & point : points)
  {
    double nearest = std::numeric_limits<double>::max();
    for (size_t i = 1; i < usualPoints.size(); ++i)
      nearest = std::min(
          nearest,
          m2::ParametrizedSegment<m2::PointD>(usualPoints[i - 1], usualPoints[i]).SquaredDistanceToPoint(point));
    if (nearest > away * away)
      ++farPoints;
  }
  LOG(LINFO, ("Points away from the usual route", farPoints, "of", points.size()));
  TEST_GREATER(farPoints, points.size() / 4, ());
  // Round the difficult trails the walk takes longer.
  TEST_GREATER(avoiding->GetTotalTimeSec(), usual->GetTotalTimeSec(), ());
}
// The way from Klagenfurt to Villach crosses rivers and roads on bridges: the heights go straight over
// them rather than along the terrain, with no more climbing than the terrain's.
UNIT_TEST(RouteBuilder_BridgesRealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  std::shared_ptr<routing::Route> route;
  // By bike: the routes of walkers and cyclists have the maps' heights.
  TEST_EQUAL(builder.Build(routing::VehicleType::Bicycle, mercator::FromLatLon(46.6180, 14.2620),
                           mercator::FromLatLon(46.6130, 13.8460), route),
             routing::RouterResultCode::NoError, ());
  auto const level = builder.GetBridgesAndTunnels(*route);
  TEST_EQUAL(level.size(), route->GetRouteSegments().size(), ());
  auto const count = std::count(level.begin(), level.end(), true);
  auto const terrain = MakeElevationProfile(*route, 200);
  auto const straight = MakeElevationProfile(*route, 200, level);
  LOG(LINFO, ("Bridge and tunnel segments", count, "of", level.size(), "ascent", terrain.m_ascentMeters, "->",
              straight.m_ascentMeters, "descent", terrain.m_descentMeters, "->", straight.m_descentMeters));
  TEST_GREATER(count, 0, ());
  TEST_LESS_OR_EQUAL(straight.m_ascentMeters, terrain.m_ascentMeters, ());
}
// A walk recorded along a route, with the GPS's noise, is matched to the route's own roads: its surfaces and
// kinds of ways come out as the route's.
UNIT_TEST(MapMatching_RecordedWalkRealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  std::shared_ptr<routing::Route> route;
  TEST_EQUAL(builder.Build(routing::VehicleType::Pedestrian, mercator::FromLatLon(46.6215, 14.2878),
                           mercator::FromLatLon(46.6307, 14.2586), route),
             routing::RouterResultCode::NoError, ());
  auto const planned = builder.GetComposition(*route);

  // A point every 5 m along the route, drifting up to 6 m to the sides over some 100 m, as the GPS's error
  // wanders (a mercator unit is some 1.45 times the equator's meter at this latitude).
  std::vector<m2::PointD> track;
  auto const & line = route->GetPoly().GetPoints();
  double const side = mercator::MetersToMercator(6) * 1.45;
  double along = 0;
  for (size_t i = 1; i < line.size(); ++i)
  {
    double const meters = mercator::DistanceOnEarth(line[i - 1], line[i]);
    for (double done = 0; done < meters; done += 5)
    {
      m2::PointD const p = line[i - 1] + (line[i] - line[i - 1]) * (done / meters);
      double const drift = std::sin((along + done) / 100 * 2 * M_PI);
      track.push_back(p + m2::PointD(side * drift * 0.6, side * drift));
    }
    along += meters;
  }
  auto const walked = GetTrackComposition(track, framework.GetDataSource());
  LOG(LINFO, ("Planned", planned.m_wayMeters, planned.m_surfaceMeters));
  LOG(LINFO, ("Walked ", walked.m_wayMeters, walked.m_surfaceMeters));
  // About as long as the route, and as the route by its kinds of ways and surfaces, within a tenth of it.
  double const total = planned.GetTotalMeters();
  TEST_ALMOST_EQUAL_ABS(walked.GetTotalMeters(), total, total * 0.1, ());
  double wayDifference = 0;
  double surfaceDifference = 0;
  for (size_t i = 0; i < planned.m_wayMeters.size(); ++i)
    wayDifference += std::abs(planned.m_wayMeters[i] - walked.m_wayMeters[i]);
  for (size_t i = 0; i < planned.m_surfaceMeters.size(); ++i)
    surfaceDifference += std::abs(planned.m_surfaceMeters[i] - walked.m_surfaceMeters[i]);
  LOG(LINFO, ("Differences of ways", wayDifference / total, "surfaces", surfaceDifference / total));
  TEST_LESS(wayDifference, total * 0.2, ());
  TEST_LESS(surfaceDifference, total * 0.2, ());
}
// Before a route is built, the maps it needs that are not on the watch, as the phone's router tells them.
UNIT_TEST(RouteBuilder_MissingMaps)
{
  m2::PointD const klagenfurt = mercator::FromLatLon(46.6247, 14.3053);
  m2::PointD const salzburg = mercator::FromLatLon(47.8095, 13.0550);
  auto const contains = [](std::vector<std::string> const & ids, std::string const & id)
  { return std::find(ids.begin(), ids.end(), id) != ids.end(); };

  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  auto missing = builder.FindMissingMaps({klagenfurt, salzburg});
  LOG(LINFO, ("Missing between Klagenfurt and Salzburg", missing));
  TEST(contains(missing, "Austria_Carinthia") && contains(missing, "Austria_Salzburg"), (missing));

  builder.SetCountries({"Austria_Carinthia"});
  missing = builder.FindMissingMaps({klagenfurt, salzburg});
  TEST(!contains(missing, "Austria_Carinthia") && contains(missing, "Austria_Salzburg"), (missing));

  // Within the maps there: none.
  builder.SetCountries({"Austria_Carinthia", "Austria_Salzburg"});
  TEST(builder.FindMissingMaps({klagenfurt, mercator::FromLatLon(46.61, 13.85)}).empty(), ());

  // With the map of Carinthia only, a route into Salzburg is not built for want of its map, whatever the router
  // says.
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  TEST(framework.RegisterMap(path), ());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  std::shared_ptr<routing::Route> route;
  TEST_EQUAL(builder.Build(routing::VehicleType::Pedestrian, klagenfurt, salzburg, route),
             routing::RouterResultCode::NeedMoreMaps, ());
  TEST(!route, ());
}

// A track's maps: those under it, in the order the track reaches them.
UNIT_TEST(RouteBuilder_MissingMapsAlong)
{
  std::vector<m2::PointD> const track = {mercator::FromLatLon(46.6247, 14.3053),
                                         mercator::FromLatLon(47.8095, 13.0550)};
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  auto missing = builder.FindMissingMapsAlong(track);
  LOG(LINFO, ("Under the line", missing));
  TEST_GREATER_OR_EQUAL(missing.size(), 2, ());
  TEST_EQUAL(missing.front(), "Austria_Carinthia", ());
  TEST_EQUAL(missing.back(), "Austria_Salzburg", ());

  builder.SetCountries({"Austria_Carinthia"});
  missing = builder.FindMissingMapsAlong(track);
  TEST(std::find(missing.begin(), missing.end(), "Austria_Carinthia") == missing.end(), (missing));
  TEST_EQUAL(missing.back(), "Austria_Salzburg", ());

  // Dense points are not each looked up, and nothing is missed: a short track within one map.
  std::vector<m2::PointD> dense;
  for (int i = 0; i <= 1000; ++i)
    dense.push_back(mercator::FromLatLon(46.62 + i * 1e-5, 14.30));
  TEST(builder.FindMissingMapsAlong(dense).empty(), ());
}
namespace
{
double GetMetersTo(routing::Route const & route, ms::LatLon const & place)
{
  m2::PointD const point = mercator::FromLatLon(place);
  auto const & points = route.GetPoly().GetPoints();
  double nearest = std::numeric_limits<double>::max();
  for (size_t i = 1; i < points.size(); ++i)
  {
    auto const closest = m2::ParametrizedSegment<m2::PointD>(points[i - 1], points[i]).ClosestPointTo(point);
    nearest = std::min(nearest, mercator::DistanceOnEarth(point, closest));
  }
  return nearest;
}

struct Start
{
  routing::VehicleType m_type;
  // On the way, and where the GPS puts the user: 8 m from it, to the other way 20-40 m aside.
  ms::LatLon m_onWay;
  ms::LatLon m_gps;
  ms::LatLon m_finish;
};
}  // namespace

// On a path with a road beside it, or on a road by a path, the route goes from the one the user is on, not over the
// ground to the other, slightly shorter.
UNIT_TEST(RouteBuilder_StartsOnTheWayUnderTheUserRealMap)
{
  using enum routing::VehicleType;
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  for (auto const & [type, onWay, gps, finish] : {
           // A track 37 m from a road, a path 27 m from one.
           Start{Pedestrian, {46.520645, 14.2009155}, {46.5206257, 14.2010161}, {46.488, 14.238}},
           Start{Pedestrian, {46.6482857, 14.3018497}, {46.6483568, 14.301864}, {46.644, 14.285}},
           // A path 27 m from a road, a track 28 m from one.
           Start{Bicycle, {46.4903575, 14.2453798}, {46.4904264, 14.2454096}, {46.488, 14.238}},
           Start{Bicycle, {46.5278138, 14.251848}, {46.5278811, 14.2518113}, {46.512, 14.26}},
           // On a service road at a path's beginning, on a road by a track.
           Start{Pedestrian, {46.5256805, 14.2114177}, {46.5257219, 14.2113324}, {46.488, 14.238}},
           Start{Pedestrian, {46.5104886, 14.2915031}, {46.5104993, 14.2913998}, {46.488, 14.238}},
       })
  {
    for (auto const & from : {onWay, gps})
    {
      std::shared_ptr<routing::Route> route;
      TEST_EQUAL(builder.Build(type, mercator::FromLatLon(from), mercator::FromLatLon(finish), route),
                 routing::RouterResultCode::NoError, (onWay));
      TEST_LESS(GetMetersTo(*route, onWay), 5.0, (type, from));
    }
  }
}

// A finish and a stop tapped 6 m off a trail, to the road beside it, are on the trail: the route comes along it, not
// along the road and over the ground.
UNIT_TEST(RouteBuilder_EndsOnTheWayUnderTheTapRealMap)
{
  using enum routing::VehicleType;
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  struct Tap
  {
    routing::VehicleType m_type;
    ms::LatLon m_start;
    ms::LatLon m_tap;
    ms::LatLon m_onTrail;
    // The trail's points on both sides of it.
    ms::LatLon m_trailPoints[2];
  };
  Tap const taps[] = {
      {Pedestrian,
       {46.64429, 14.27675},
       {46.63948, 14.26603},
       {46.639424, 14.266027},
       {{46.639418, 14.266231}, {46.639437, 14.265601}}},
      {Pedestrian,
       {46.63364, 14.30743},
       {46.63781, 14.29205},
       {46.637803, 14.291978},
       {{46.637741, 14.291991}, {46.637816, 14.291975}}},
      {Pedestrian,
       {46.59068, 14.13838},
       {46.60230, 14.14786},
       {46.602350, 14.147867},
       {{46.602377, 14.147479}, {46.602331, 14.148147}}},
      {Bicycle,
       {46.58866, 14.14406},
       {46.59367, 14.15740},
       {46.593633, 14.157349},
       {{46.593647, 14.157328}, {46.593560, 14.157460}}},
      {Bicycle,
       {46.62216, 14.11824},
       {46.61855, 14.12754},
       {46.618563, 14.127469},
       {{46.618407, 14.127411}, {46.618824, 14.127566}}},
      {Bicycle,
       {46.63684, 14.14730},
       {46.63540, 14.16550},
       {46.635449, 14.165522},
       {{46.635446, 14.165539}, {46.635545, 14.165072}}},
  };
  for (auto const & [type, start, tap, onTrail, trailPoints] : taps)
  {
    m2::PointD const from = mercator::FromLatLon(start);
    m2::PointD const to = mercator::FromLatLon(tap);
    std::shared_ptr<routing::Route> route;
    TEST_EQUAL(builder.Build(type, from, to, route), routing::RouterResultCode::NoError, (tap));
    TEST_LESS(mercator::DistanceOnEarth(route->GetPoly().GetPoints().back(), mercator::FromLatLon(onTrail)), 1.0,
              (tap));
    TEST_LESS(std::min(GetMetersTo(*route, trailPoints[0]), GetMetersTo(*route, trailPoints[1])), 1.0, (tap));

    // There and back through the same point: as far there as to it as a finish, and on from it, not from the tap.
    std::shared_ptr<routing::Route> through;
    TEST_EQUAL(builder.Build(type, {from, to, from}, through), routing::RouterResultCode::NoError, (tap));
    TEST_LESS(GetMetersTo(*through, onTrail), 1.0, (tap));
    TEST_EQUAL(through->GetSubrouteCount(), 2, ());
    TEST_LESS(mercator::DistanceOnEarth(through->GetSubrouteAttrs(0).GetFinish().GetPoint(),
                                        through->GetSubrouteAttrs(1).GetStart().GetPoint()),
              0.1, (tap));
  }
}

// A stop tapped on a bad trail beside a road takes the route along the trail, no longer to the stop and back over the
// ground from the road.
UNIT_TEST(RouteBuilder_StopTakesTheTrailRealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  std::shared_ptr<routing::Route> route;
  TEST_EQUAL(builder.Build(routing::VehicleType::Pedestrian,
                           {mercator::FromLatLon(46.63929, 14.27238), mercator::FromLatLon(46.63942, 14.26623),
                            mercator::FromLatLon(46.63959, 14.26174)},
                           route),
             routing::RouterResultCode::NoError, ());
  // Points of the trail before the stop and after it.
  TEST_LESS(GetMetersTo(*route, {46.63906, 14.26821}), 2.0, ());
  TEST_LESS(GetMetersTo(*route, {46.639437, 14.265601}), 2.0, ());
}

// Two points or more at one place: the same way, each leg of no length has its part of the progress.
UNIT_TEST(RouteBuilder_PointsAtOnePlaceRealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  auto const getLength = [&](std::vector<m2::PointD> const & points)
  {
    std::shared_ptr<routing::Route> route;
    TEST_EQUAL(builder.Build(routing::VehicleType::Pedestrian, points, route), routing::RouterResultCode::NoError, ());
    return route->GetTotalDistanceMeters();
  };
  auto const a = mercator::FromLatLon(46.63929, 14.27238);
  auto const b = mercator::FromLatLon(46.63942, 14.26623);
  auto const c = mercator::FromLatLon(46.63959, 14.26174);
  double const length = getLength({a, b, c});
  TEST_ALMOST_EQUAL_ABS(getLength({a, a, b, c}), length, 1.0, ());
  TEST_ALMOST_EQUAL_ABS(getLength({a, b, b, c}), length, 1.0, ());
  TEST_ALMOST_EQUAL_ABS(getLength({a, b, c, c}), length, 1.0, ());
  // As many as a route by points has.
  std::vector<m2::PointD> points(24, b);
  points.insert(points.begin(), a);
  points.push_back(c);
  TEST_ALMOST_EQUAL_ABS(getLength(points), length, 1.0, ());
}

// The point stays where it is, and the route goes to it from a near way over the ground: far from any way, on a way not
// for this vehicle or avoided, on one cut off from the others.
UNIT_TEST(RouteBuilder_EndsAtThePointOffItsWaysRealMap)
{
  using enum routing::VehicleType;
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  auto const metersFromEnd = [&](routing::VehicleType type, ms::LatLon const & start, ms::LatLon const & finish)
  {
    std::shared_ptr<routing::Route> route;
    TEST_EQUAL(builder.Build(type, mercator::FromLatLon(start), mercator::FromLatLon(finish), route),
               routing::RouterResultCode::NoError, (finish));
    return mercator::DistanceOnEarth(route->GetPoly().GetPoints().back(), mercator::FromLatLon(finish));
  };
  // 57 m from the nearest way.
  TEST_LESS(metersFromEnd(Pedestrian, {46.63563, 14.26759}, {46.64207, 14.26549}), 0.1, ());
  // Only that is over the ground, of the finish and of a stop there and back.
  m2::PointD const from = mercator::FromLatLon(46.63563, 14.26759);
  m2::PointD const far = mercator::FromLatLon(46.64207, 14.26549);
  for (bool const isStop : {false, true})
  {
    std::shared_ptr<routing::Route> route;
    std::vector<m2::PointD> points = {from, far};
    if (isStop)
      points.push_back(from);
    TEST_EQUAL(builder.Build(Pedestrian, points, route), routing::RouterResultCode::NoError, (isStop));
    auto const ground = GetGroundSegments(*route);
    TEST_EQUAL(ground.size(), isStop ? 2 : 1, ());
    auto const & line = route->GetPoly().GetPoints();
    TEST_EQUAL(line.size(), route->GetRouteSegments().size() + 1, ());
    for (uint32_t const i : ground)
      TEST_GREATER(mercator::DistanceOnEarth(line[i], line[i + 1]), 55.0, (isStop));
    TEST_LESS(mercator::DistanceOnEarth(line[ground.front() + 1], far), 0.1, (isStop));
  }
  // 2 m from a path not for bicycles.
  TEST_LESS(metersFromEnd(Bicycle, {46.63950, 14.29301}, {46.63222, 14.29240}), 0.1, ());
  TEST_GREATER(metersFromEnd(Pedestrian, {46.63950, 14.29301}, {46.63222, 14.29240}), 1.0, ());
  // By steps and in a bus station, their ways cut off.
  TEST_LESS(metersFromEnd(Pedestrian, {46.63699, 14.15841}, {46.63081, 14.15935}), 0.1, ());
  TEST_LESS(metersFromEnd(Bicycle, {46.61535, 14.30736}, {46.62453, 14.30477}), 0.1, ());

  // 6 m from a track, the unpaved roads avoided or not.
  ms::LatLon const start(46.63684, 14.14730);
  ms::LatLon const byTrack(46.63540, 14.16550);
  auto const saved = routing::RoutingOptions::LoadFromSettings(Bicycle);
  routing::RoutingOptions avoid;
  routing::RoutingOptions::SaveToSettings(Bicycle, avoid);
  double const usual = metersFromEnd(Bicycle, start, byTrack);
  avoid.Add(routing::RoutingOptions::Road::Dirty);
  routing::RoutingOptions::SaveToSettings(Bicycle, avoid);
  double const avoiding = metersFromEnd(Bicycle, start, byTrack);
  routing::RoutingOptions::SaveToSettings(Bicycle, saved);
  TEST_GREATER(usual, 1.0, ());
  TEST_LESS(avoiding, 0.1, ());
}

// Gone 45 m along another way at a fork: the new route goes on along it when that is not much longer, back otherwise.
UNIT_TEST(RouteBuilder_GoesOnAlongTheWayTakenRealMap)
{
  using enum routing::VehicleType;
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  m2::PointD const finish = mercator::FromLatLon(46.62, 14.263);
  struct Fork
  {
    routing::VehicleType m_type;
    ms::LatLon m_fork;
    ms::LatLon m_user;
    bool m_isAhead;
  };
  for (auto const & [type, fork, user, isAhead] : {
           Fork{Pedestrian, {46.6305615, 14.2969963}, {46.6306387, 14.2964184}, true},
           Fork{Pedestrian, {46.6202276, 14.2813912}, {46.6206316, 14.281411}, true},
           Fork{Bicycle, {46.6373428, 14.2953923}, {46.6370242, 14.2957546}, false},
           Fork{Bicycle, {46.6294176, 14.2957115}, {46.629403, 14.2962998}, true},
           Fork{Pedestrian, {46.6398419, 14.2924445}, {46.6398213, 14.2918596}, false},
       })
  {
    m2::PointD const from = mercator::FromLatLon(user);
    double const course = math::RadToDeg(ang::Azimuth(mercator::FromLatLon(fork), from));
    std::shared_ptr<routing::Route> back, route;
    TEST_EQUAL(builder.Build(type, {from, finish}, back), routing::RouterResultCode::NoError, ());
    TEST_EQUAL(builder.Build(type, {from, finish}, route, RouteBuilder::kBuildTimeoutSeconds, course),
               routing::RouterResultCode::NoError, ());
    // Back: over the fork.
    TEST_LESS(GetMetersTo(*back, fork), 5.0, (fork));
    TEST_EQUAL(route->GetTotalDistanceMeters() > back->GetTotalDistanceMeters() + 1, isAhead, (fork));
    if (isAhead)
      TEST_LESS(route->GetTotalTimeSec(), 1.1 * back->GetTotalTimeSec(), (fork));
  }
}
}  // namespace route_builder_tests
