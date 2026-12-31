#import "MWMWatchRouter.h"

#import "MWMWatchMap+Core.h"
#import "MWMWatchRouteDraft+Core.h"
#import "MWMWatchWorkout+Core.h"

#include "wearable/daylight.hpp"
#include "wearable/elevation_profile.hpp"
#include "wearable/guidance.hpp"
#include "wearable/map_matching.hpp"
#include "wearable/missed_stop.hpp"
#include "wearable/other_ways.hpp"
#include "wearable/phone_route.hpp"
#include "wearable/place_search.hpp"
#include "wearable/route_ahead.hpp"
#include "wearable/route_aside.hpp"
#include "wearable/route_rebuild.hpp"
#include "wearable/start_countdown.hpp"
#include "wearable/voice_notices.hpp"
#include "wearable/way_back.hpp"
#include "wearable/workout_events.hpp"

#include "platform/preferred_languages.hpp"

#include "coding/string_utf8_multilang.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_follower.hpp"
#include "wearable/route_generator.hpp"
#include "wearable/workout_analysis.hpp"
#include "wearable/workout_energy.hpp"
#include "wearable/workout_metrics.hpp"
#include "wearable/workout_route.hpp"
#include "wearable/workout_session.hpp"

#include "routing/routing_options.hpp"

#include "indexer/data_source.hpp"

#include "geometry/mercator.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <optional>
#include <set>

#include <time.h>
#include <vector>

namespace
{
using routing::RouterResultCode;
using routing::turns::CarDirection;
using routing::turns::PedestrianDirection;

// Points of an elevation chart: a few per pixel of the watch screen width.
size_t constexpr kChartPoints = 120;
// The pace's stretches: a profile finer than the chart's, some 40 m apart on a 40 km route.
size_t constexpr kPacePoints = 1000;

// Raw values of WatchTurn in the phone protocol, the same as RouteTurnDirection of the iPhone app.
enum WatchTurn : NSInteger
{
  None,
  Straight,
  Right,
  SharpRight,
  SlightRight,
  Left,
  SharpLeft,
  SlightLeft,
  UTurnLeft,
  UTurnRight,
  EnterRoundabout,
  LeaveRoundabout,
  StayOnRoundabout,
  StartAtEndOfStreet,
  Destination,
  ExitHighwayLeft,
  ExitHighwayRight,
};

NSInteger ToWatchTurn(CarDirection turn)
{
  switch (turn)
  {
  case CarDirection::None:
  case CarDirection::Count: return None;
  case CarDirection::GoStraight: return Straight;
  case CarDirection::TurnRight: return Right;
  case CarDirection::TurnSharpRight: return SharpRight;
  case CarDirection::TurnSlightRight: return SlightRight;
  case CarDirection::TurnLeft: return Left;
  case CarDirection::TurnSharpLeft: return SharpLeft;
  case CarDirection::TurnSlightLeft: return SlightLeft;
  case CarDirection::UTurnLeft: return UTurnLeft;
  case CarDirection::UTurnRight: return UTurnRight;
  case CarDirection::EnterRoundAbout: return EnterRoundabout;
  case CarDirection::LeaveRoundAbout: return LeaveRoundabout;
  case CarDirection::StayOnRoundAbout: return StayOnRoundabout;
  case CarDirection::StartAtEndOfStreet: return StartAtEndOfStreet;
  case CarDirection::ReachedYourDestination: return Destination;
  case CarDirection::ExitHighwayToLeft: return ExitHighwayLeft;
  case CarDirection::ExitHighwayToRight: return ExitHighwayRight;
  }
  return None;
}

NSInteger ToWatchTurn(PedestrianDirection turn)
{
  switch (turn)
  {
  case PedestrianDirection::None:
  case PedestrianDirection::Count: return None;
  case PedestrianDirection::GoStraight: return Straight;
  case PedestrianDirection::TurnRight: return Right;
  case PedestrianDirection::TurnLeft: return Left;
  case PedestrianDirection::ReachedYourDestination: return Destination;
  }
  return None;
}

// The one of the two that is set (RouteFollower::State).
NSInteger ToWatchTurn(CarDirection turn, PedestrianDirection pedestrianTurn)
{
  return turn == CarDirection::None ? ToWatchTurn(pedestrianTurn) : ToWatchTurn(turn);
}

MWMWatchRouteResult ToResult(RouterResultCode code)
{
  switch (code)
  {
  case RouterResultCode::NoError:
  case RouterResultCode::HasWarnings: return MWMWatchRouteResultSuccess;
  case RouterResultCode::Cancelled: return MWMWatchRouteResultCancelled;
  case RouterResultCode::NeedMoreMaps:
  case RouterResultCode::FileTooOld:
  case RouterResultCode::PointsInDifferentMWM: return MWMWatchRouteResultNeedMoreMaps;
  case RouterResultCode::StartPointNotFound:
  case RouterResultCode::NoCurrentPosition: return MWMWatchRouteResultStartNotFound;
  case RouterResultCode::EndPointNotFound:
  case RouterResultCode::IntermediatePointNotFound: return MWMWatchRouteResultEndNotFound;
  case RouterResultCode::RouteNotFound:
  case RouterResultCode::RouteNotFoundRedressRouteError:
  case RouterResultCode::TransitRouteNotFoundNoNetwork:
  case RouterResultCode::TransitRouteNotFoundTooLongPedestrian: return MWMWatchRouteResultRouteNotFound;
  case RouterResultCode::InternalError: return MWMWatchRouteResultError;
  }
  return MWMWatchRouteResultError;
}

NSData * ToLatLons(std::vector<m2::PointD> const & points)
{
  std::vector<float> latLons;
  latLons.reserve(points.size() * 2);
  for (auto const & point : points)
  {
    ms::LatLon const latLon = mercator::ToLatLon(point);
    latLons.push_back(static_cast<float>(latLon.m_lat));
    latLons.push_back(static_cast<float>(latLon.m_lon));
  }
  return [NSData dataWithBytes:latLons.data() length:latLons.size() * sizeof(float)];
}

std::vector<m2::PointD> FromLatLons(NSData * latLons)
{
  auto const * floats = static_cast<float const *>(latLons.bytes);
  size_t const count = latLons.length / sizeof(float) / 2;
  std::vector<m2::PointD> points;
  points.reserve(count);
  for (size_t i = 0; i < count; ++i)
    points.push_back(mercator::FromLatLon(floats[2 * i], floats[2 * i + 1]));
  return points;
}

NSArray<NSString *> * ToStrings(std::vector<std::string> const & strings)
{
  NSMutableArray<NSString *> * result = [NSMutableArray arrayWithCapacity:strings.size()];
  for (auto const & string : strings)
    [result addObject:@(string.c_str())];
  return result;
}

std::vector<m2::PointD> ToPoints(std::vector<geometry::PointWithAltitude> const & line)
{
  std::vector<m2::PointD> points;
  points.reserve(line.size());
  for (auto const & point : line)
    points.push_back(point.GetPoint());
  return points;
}

using routing::RoutingOptions;
std::pair<MWMWatchRoads, RoutingOptions::Road> const kRoads[] = {
    {MWMWatchRoadsFerry, RoutingOptions::Road::Ferry},
    {MWMWatchRoadsUnpaved, RoutingOptions::Road::Dirty},
    {MWMWatchRoadsSteps, RoutingOptions::Road::Steps},
    {MWMWatchRoadsDifficultTrails, RoutingOptions::Road::DifficultTrail},
};

MWMWatchRoads ToRoads(RoutingOptions::RoadType mask)
{
  MWMWatchRoads roads = 0;
  for (auto const & [watchRoad, road] : kRoads)
    if (mask & road)
      roads |= watchRoad;
  return roads;
}

routing::VehicleType ToVehicle(MWMWatchRouteType type)
{
  switch (type)
  {
  case MWMWatchRouteTypePedestrian: return routing::VehicleType::Pedestrian;
  case MWMWatchRouteTypeBicycle: return routing::VehicleType::Bicycle;
  // Its distance and time are a walk's, as on the phone.
  case MWMWatchRouteTypeRuler: return routing::VehicleType::Pedestrian;
  }
  return routing::VehicleType::Pedestrian;
}

}  // namespace

@interface MWMWatchTrail ()
@property(nonatomic, readonly) FeatureID const & relation;
@end

@implementation MWMWatchTrail
{
  FeatureID _relation;
}

- (instancetype)initWithTrail:(wearable::Trail const &)trail
{
  self = [super init];
  if (self)
  {
    using Type = feature::RouteRelationBase::Type;
    _relation = trail.m_relation;
    _name = @(trail.m_name.c_str());
    switch (trail.m_type)
    {
    case Type::Foot: _kind = MWMWatchTrailKindFoot; break;
    case Type::Bicycle: _kind = MWMWatchTrailKindBicycle; break;
    case Type::MTB: _kind = MWMWatchTrailKindMountainBike; break;
    default: _kind = MWMWatchTrailKindHiking; break;
    }
    _argb = trail.m_color;
    _distanceMeters = trail.m_distanceMeters;
  }
  return self;
}

- (FeatureID const &)relation
{
  return _relation;
}

@end

@implementation MWMWatchTrailPoint

- (instancetype)initWithPoint:(wearable::TrailPoint const &)point
{
  self = [super init];
  if (self)
  {
    auto const latLon = mercator::ToLatLon(point.m_point);
    _coordinate = CLLocationCoordinate2DMake(latLon.m_lat, latLon.m_lon);
    _isOnTrail = point.IsOnTrail();
  }
  return self;
}

@end

@interface MWMWatchElevation ()
@property(nonatomic, nullable) NSNumber * entryDistance;
@end

@implementation MWMWatchElevation

- (instancetype)initWithProfile:(wearable::ElevationProfile const &)profile
{
  self = [super init];
  if (self)
  {
    NSMutableArray<NSNumber *> * distances = [NSMutableArray arrayWithCapacity:profile.m_distancesMeters.size()];
    NSMutableArray<NSNumber *> * altitudes = [NSMutableArray arrayWithCapacity:profile.m_altitudes.size()];
    NSMutableArray<NSNumber *> * cumAscents = [NSMutableArray arrayWithCapacity:profile.m_altitudes.size()];
    for (size_t i = 0; i < profile.m_altitudes.size(); ++i)
    {
      [distances addObject:@(profile.m_distancesMeters[i])];
      [altitudes addObject:@(profile.m_altitudes[i])];
      [cumAscents addObject:@(profile.m_cumAscentMeters[i])];
    }
    _distances = distances;
    _altitudes = altitudes;
    _cumAscents = cumAscents;
    _ascent = profile.m_ascentMeters;
    _descent = profile.m_descentMeters;
    _minAltitude = profile.m_minAltitude;
    _maxAltitude = profile.m_maxAltitude;
    double const length = profile.m_distancesMeters.empty() ? 0 : profile.m_distancesMeters.back();
    _hikingGrade = wearable::GetHikingGrade(length, profile.m_ascentMeters);
    _cyclingGrade = wearable::GetCyclingGrade(length, profile.m_ascentMeters);
  }
  return self;
}

+ (NSInteger)hikingSlopeGrade:(double)grade
{
  return wearable::GetHikingSlopeGrade(grade);
}

+ (NSInteger)cyclingSlopeGrade:(double)grade
{
  return wearable::GetCyclingSlopeGrade(grade);
}

+ (nullable instancetype)elevationWithProfile:(wearable::ElevationProfile const &)profile
{
  return profile.IsEmpty() ? nil : [[MWMWatchElevation alloc] initWithProfile:profile];
}

@end

@interface MWMWatchNavigationState ()
@property(nonatomic, readwrite) NSString * voiceText;
@end

@implementation MWMWatchNavigationState

- (instancetype)initWithState:(wearable::RouteFollower::State const &)state offRouteCount:(NSInteger)offRouteCount
{
  self = [super init];
  if (self)
  {
    _onRoute = state.m_onRoute || state.m_isWander;
    _offRouteCount = offRouteCount;
    _voiceText = @"";
    _finished = state.m_finished;
    _turn = ToWatchTurn(state.m_turn, state.m_pedestrianTurn);
    _roundaboutExit = state.m_exitNum;
    _distanceToTurnMeters = state.m_distanceToTurnMeters;
    _nextStreet = @(state.m_nextStreet.c_str());
    _thenTurn = ToWatchTurn(state.m_thenTurn, state.m_thenPedestrianTurn);
    _completion = state.m_completion;
    _stopReached = state.m_stopReached;
    _distanceToRouteMeters = state.m_distanceToRouteMeters;
    switch (state.m_notice)
    {
    case wearable::RouteFollower::Notice::None: _notice = MWMWatchTurnNoticeNone; break;
    case wearable::RouteFollower::Notice::Approaching: _notice = MWMWatchTurnNoticeApproaching; break;
    case wearable::RouteFollower::Notice::Turn: _notice = MWMWatchTurnNoticeTurn; break;
    case wearable::RouteFollower::Notice::TurnAround: _notice = MWMWatchTurnNoticeTurnAround; break;
    case wearable::RouteFollower::Notice::OffRoute: _notice = MWMWatchTurnNoticeOffRoute; break;
    case wearable::RouteFollower::Notice::BackOnRoute: _notice = MWMWatchTurnNoticeBackOnRoute; break;
    case wearable::RouteFollower::Notice::RouteStart: _notice = MWMWatchTurnNoticeRouteStart; break;
    }
    _offRoute = state.m_isOffRouteShown;
    _onApproach = state.m_onApproach;
    _routeStarted = state.m_routeStarted;
    _rebuilds = state.m_rebuilds;
    _inBreak = state.m_isInBreak;
    _hasMapHere = state.m_hasMapHere;
    _brief = state.m_isBrief;
    _turnPanelDue = state.m_isTurnPanelDue;
    _leftMeters = state.m_leftMeters;
    _leftSeconds = state.m_leftSeconds;
    _arrivalSeconds = state.m_arrivalSeconds;
    ms::LatLon const rejoin = mercator::ToLatLon(state.m_rejoinPoint);
    _rejoinCoordinate = CLLocationCoordinate2DMake(rejoin.m_lat, rejoin.m_lon);
    _rejoinDistanceMeters = state.m_rejoinDistanceMeters;
    _rejoinCourse = state.m_rejoinBearing;
    _metersToRoute = state.m_metersToRouteShown ? @(*state.m_metersToRouteShown) : nil;
    _metersToStop = state.m_metersToStop ? @(*state.m_metersToStop) : nil;
    _wrongWay = state.m_wrongWay;
    _snapped = state.m_snapped;
    ms::LatLon const shown = mercator::ToLatLon(state.m_shownPoint);
    _shownCoordinate = CLLocationCoordinate2DMake(shown.m_lat, shown.m_lon);
    _routeCourse = state.m_routeBearing;
    _distanceToEndMeters = state.m_distanceToEndMeters;
    _timeToEndSeconds = state.m_timeToEndSeconds;
  }
  return self;
}

@end

#define SAME_NUMBER(objc, core, entry) static_assert(static_cast<NSInteger>(core::entry) == objc##entry)
SAME_NUMBER(MWMWatchLoopClimb, wearable::LoopClimb, Any);
SAME_NUMBER(MWMWatchLoopClimb, wearable::LoopClimb, Flatter);
SAME_NUMBER(MWMWatchLoopClimb, wearable::LoopClimb, Hilly);
SAME_NUMBER(MWMWatchLoopSurface, wearable::LoopSurface, Any);
SAME_NUMBER(MWMWatchLoopSurface, wearable::LoopSurface, Trails);
SAME_NUMBER(MWMWatchLoopSurface, wearable::LoopSurface, Paved);
#undef SAME_NUMBER

@implementation MWMWatchLoopRequest

- (instancetype)init
{
  self = [super init];
  if (self)
    _side = -1;
  return self;
}

- (wearable::LoopRequest)coreRequest
{
  wearable::LoopRequest request;
  request.m_type = ToVehicle(_type);
  request.m_start = mercator::FromLatLon(_start.latitude, _start.longitude);
  request.m_lengthMeters = _lengthMeters;
  request.m_climb = static_cast<wearable::LoopClimb>(_climb);
  request.m_surface = static_cast<wearable::LoopSurface>(_surface);
  if (_side >= 0)
    request.m_side = static_cast<int>(_side);
  if (_towards)
    request.m_towards = mercator::FromLatLon(_towards.coordinate.latitude, _towards.coordinate.longitude);
  return request;
}

@end

@implementation MWMWatchLoop

- (instancetype)initWithLoop:(wearable::LoopRoute const &)loop dataSource:(DataSource &)dataSource
{
  self = [super init];
  if (self)
  {
    NSMutableArray<CLLocation *> * waypoints = [NSMutableArray arrayWithCapacity:loop.m_waypoints.size()];
    NSMutableArray<NSString *> * names = [NSMutableArray arrayWithCapacity:loop.m_waypoints.size()];
    for (size_t i = 0; i < loop.m_waypoints.size(); ++i)
    {
      auto const & point = loop.m_waypoints[i];
      ms::LatLon const latLon = mercator::ToLatLon(point);
      [waypoints addObject:[[CLLocation alloc] initWithLatitude:latLon.m_lat longitude:latLon.m_lon]];
      // The road taken there, or what is around the point.
      auto name = loop.m_waypointNames[i];
      if (name.empty())
        name = wearable::GetNameNear(dataSource, point);
      [names addObject:@(name.c_str())];
    }
    _waypoints = waypoints;
    _waypointNames = names;
    _lengthMeters = loop.m_lengthMeters;
    _ascentMeters = static_cast<NSInteger>(loop.m_ascentMeters);
    _grade = loop.m_grade;
    _bearing = math::RadToDeg(loop.m_bearing);
    NSMutableArray<CLLocation *> * outline = [NSMutableArray arrayWithCapacity:loop.m_outline.size()];
    for (auto const & point : loop.m_outline)
    {
      ms::LatLon const latLon = mercator::ToLatLon(point);
      [outline addObject:[[CLLocation alloc] initWithLatitude:latLon.m_lat longitude:latLon.m_lon]];
    }
    _outline = outline;
  }
  return self;
}

@end

@interface MWMWatchRouteComposition ()
- (instancetype)initWithComposition:(wearable::RouteComposition const &)composition;
@end

@interface MWMWatchAheadPoint ()
- (instancetype)initWithPoint:(wearable::AheadPoint const &)point seconds:(double)seconds;
@end

namespace
{
// A profile's distances and climbs, of the same count.
std::pair<std::vector<double>, std::vector<double>> ToProfile(NSArray<NSNumber *> * distances,
                                                              NSArray<NSNumber *> * cumAscents)
{
  std::vector<double> d, c;
  for (NSNumber * value in distances)
    d.push_back(value.doubleValue);
  for (NSNumber * value in cumAscents)
    c.push_back(value.doubleValue);
  d.resize(std::min(d.size(), c.size()));
  c.resize(d.size());
  return {d, c};
}
}  // namespace

@interface MWMWatchWayBack ()
- (instancetype)initWithWayBack:(wearable::WayBack)wayBack;
@property(nonatomic, readonly) wearable::WayBack const & coreWayBack;
@end

@interface MWMWatchOuting ()
- (instancetype)initWithOuting:(wearable::RestRatio::Outing const &)outing;
@property(nonatomic, readonly) wearable::RestRatio::Outing coreOuting;
@end

@implementation MWMWatchOuting

- (instancetype)initWithOuting:(wearable::RestRatio::Outing const &)outing
{
  self = [super init];
  if (self)
  {
    _outingId = outing.m_id;
    _movingSeconds = outing.m_movingSeconds;
    _restSeconds = outing.m_restSeconds;
    _doneMeters = outing.m_doneMeters;
  }
  return self;
}

- (wearable::RestRatio::Outing)coreOuting
{
  return {_outingId, _movingSeconds, _restSeconds, _doneMeters};
}

@end

@implementation MWMWatchOtherWay

- (instancetype)initWithShown:(wearable::OtherWays::Shown const &)way
{
  self = [super init];
  if (self)
  {
    _latLons = ToLatLons(way.m_line);
    NSMutableArray<NSData *> * parts = [NSMutableArray arrayWithCapacity:way.m_ownParts.size()];
    for (auto const & part : way.m_ownParts)
      [parts addObject:ToLatLons(part)];
    _ownParts = parts;
    _moreMinutes = way.m_moreMinutes;
  }
  return self;
}

@end

/// The route planned while another is built.
struct PlannedRoute
{
  wearable::Guidance m_guidance;
  MWMWatchRouteType m_type;
  wearable::OtherWays m_otherWays;
};

@implementation MWMWatchRouter
{
  std::unique_ptr<wearable::RouteBuilder> _builder;
  /// The maps' data, read on the router's queue too.
  DataSource * _dataSource;
  /// The terrain files of the maps, read on the router's queue as the maps' data.
  wearable::WearableFramework const * _framework;
  std::optional<wearable::Guidance> _guidance;
  MWMWatchRouteType _type;
  /// Changed under the guidance's lock.
  wearable::OtherWays _otherWays;
  wearable::RouteAside<PlannedRoute> _aside;
  // The guidance's pace is read from the main thread while the router's queue learns it.
  std::mutex _paceMutex;
  wearable::PersonalPace::Bands _footPace;
  wearable::PersonalPace::Bands _bicyclePace;
  // The rests on foot and by bicycle, under the same lock.
  wearable::RestRatio _footRests;
  wearable::RestRatio _bicycleRests;
  wearable::VoiceNotices _voice;
}

+ (BOOL)isPositionFreshForStart:(NSTimeInterval)age
{
  return wearable::Guidance::IsFreshForStart(age);
}

+ (nullable NSNumber *)phoneRouteTypeOfRouter:(NSInteger)router
{
  auto const vehicle = wearable::phone_route::GetWatchVehicle(static_cast<routing::RouterType>(router));
  if (!vehicle)
    return nil;
  return @(*vehicle == routing::VehicleType::Bicycle ? MWMWatchRouteTypeBicycle : MWMWatchRouteTypePedestrian);
}

+ (MWMWatchRoads)supportedRoadsFor:(MWMWatchRouteType)type
{
  return ToRoads(RoutingOptions::GetSupportedOptions(ToVehicle(type)));
}

+ (MWMWatchRoads)avoidedRoadsFor:(MWMWatchRouteType)type
{
  return ToRoads(RoutingOptions::LoadFromSettings(ToVehicle(type)).GetOptions());
}

+ (void)setAvoidedRoads:(MWMWatchRoads)roads for:(MWMWatchRouteType)type
{
  RoutingOptions::RoadType mask = 0;
  for (auto const & [watchRoad, road] : kRoads)
    if (roads & watchRoad)
      mask |= road;
  RoutingOptions::SaveToSettings(ToVehicle(type), RoutingOptions(mask));
}

+ (BOOL)prefersFlatFor:(MWMWatchRouteType)type
{
  return routing::RoutePreferences::LoadFromSettings(ToVehicle(type)).m_preferFlat;
}

+ (void)setPrefersFlat:(BOOL)prefers for:(MWMWatchRouteType)type
{
  auto preferences = routing::RoutePreferences::LoadFromSettings(ToVehicle(type));
  preferences.m_preferFlat = prefers;
  routing::RoutePreferences::SaveToSettings(ToVehicle(type), preferences);
}

+ (BOOL)prefersPavedFor:(MWMWatchRouteType)type
{
  return routing::RoutePreferences::LoadFromSettings(ToVehicle(type)).m_preferPaved;
}

+ (void)setPrefersPaved:(BOOL)prefers for:(MWMWatchRouteType)type
{
  auto preferences = routing::RoutePreferences::LoadFromSettings(ToVehicle(type));
  preferences.m_preferPaved = prefers;
  routing::RoutePreferences::SaveToSettings(ToVehicle(type), preferences);
}

- (instancetype)initWithMap:(MWMWatchMap *)map
{
  self = [super init];
  if (self)
  {
    _dataSource = &map.framework.GetDataSource();
    _framework = &map.framework;
  }
  _builder = std::make_unique<wearable::RouteBuilder>(*_dataSource);
  return self;
}

- (nullable NSNumber *)elevationAt:(CLLocationCoordinate2D)coordinate
{
  auto const elevation = _framework->GetElevation(mercator::FromLatLon(coordinate.latitude, coordinate.longitude));
  return elevation ? @(*elevation) : nil;
}

- (void)setCountries:(NSArray<NSString *> *)countries
{
  std::vector<std::string> ids;
  ids.reserve(countries.count);
  for (NSString * country in countries)
    ids.emplace_back(country.UTF8String);
  _builder->SetCountries(std::move(ids));
}

- (MWMWatchRouteResult)buildRouteFrom:(CLLocationCoordinate2D)start
                                   to:(CLLocationCoordinate2D)finish
                                 type:(MWMWatchRouteType)type
{
  std::vector<m2::PointD> checkpoints = {mercator::FromLatLon(start.latitude, start.longitude),
                                         mercator::FromLatLon(finish.latitude, finish.longitude)};
  std::shared_ptr<routing::Route> route;
  RouterResultCode const code = type == MWMWatchRouteTypeRuler ? _builder->BuildRuler(checkpoints, route)
                                                               : _builder->Build(ToVehicle(type), checkpoints, route);
  [self keepRoute:std::move(route) through:std::move(checkpoints) type:type knownRoads:{}];
  return ToResult(code);
}

- (MWMWatchRouteResult)buildRouteFrom:(CLLocationCoordinate2D)start
                                  via:(NSArray<CLLocation *> *)stops
                                   to:(CLLocationCoordinate2D)finish
                                 type:(MWMWatchRouteType)type
                              goingOn:(BOOL)isGoingOn
                           knownRoads:(nullable NSString *)knownRoads
{
  std::vector<m2::PointD> checkpoints = {mercator::FromLatLon(start.latitude, start.longitude)};
  for (CLLocation * stop in stops)
    checkpoints.push_back(mercator::FromLatLon(stop.coordinate.latitude, stop.coordinate.longitude));
  checkpoints.push_back(mercator::FromLatLon(finish.latitude, finish.longitude));
  std::optional<double> course;
  if (_guidance)
    course = isGoingOn ? _guidance->GetLastCourse() : _guidance->GetOffRouteCourse();
  // A route planned finds none: the one before it is cleared or put aside.
  std::string const known = _guidance ? _guidance->GetKnownRoads() : knownRoads ? knownRoads.UTF8String : "";
  std::shared_ptr<routing::Route> route;
  MWMWatchRouteResult const result = ToResult(
      type == MWMWatchRouteTypeRuler ? _builder->BuildRuler(checkpoints, route)
                                     : _builder->Build(ToVehicle(type), checkpoints, route,
                                                       wearable::RouteBuilder::kBuildTimeoutSeconds, course, known));
  [self keepRoute:std::move(route) through:std::move(checkpoints) type:type knownRoads:known];
  return result;
}

/// By the roads: it may have other ways.
- (void)keepRoute:(std::shared_ptr<routing::Route>)route
          through:(std::vector<m2::PointD>)checkpoints
             type:(MWMWatchRouteType)type
       knownRoads:(std::string const &)knownRoads
{
  if (!route)
    return;
  [self keepRoute:std::move(route) type:type];
  if (type == MWMWatchRouteTypeRuler)
    return;
  std::lock_guard lock(_paceMutex);
  _otherWays.SetRoute(ToVehicle(type), std::move(checkpoints));
  _guidance->SetKnownRoads(knownRoads);
}

- (void)keepRoute:(std::shared_ptr<routing::Route>)route type:(MWMWatchRouteType)type
{
  [self keepRoute:std::move(route) approach:nullptr type:type];
}

- (void)keepRoute:(std::shared_ptr<routing::Route>)route
         approach:(std::shared_ptr<routing::Route>)approach
             type:(MWMWatchRouteType)type
{
  if (!route)
    return;
  auto pace = [self paceOfRoute:*route type:type];
  std::lock_guard lock(_paceMutex);
  _guidance.emplace([self guidanceOfRoute:std::move(route)
                                 approach:std::move(approach)
                                     pace:std::move(pace)
                                     type:type]);
  _otherWays.Reset();
  _type = type;
  _entersAtNearest = NO;
}

/// None without heights or for the ruler.
- (std::optional<wearable::PersonalPace>)paceOfRoute:(routing::Route const &)route type:(MWMWatchRouteType)type
{
  auto const * bands = [self paceBandsFor:type];
  if (!bands)
    return {};
  // On a profile finer than the chart's, straight over bridges and through tunnels as it.
  auto const profile = wearable::MakeElevationProfile(route, kPacePoints, _builder->GetBridgesAndTunnels(route));
  if (profile.IsEmpty())
    return {};
  std::vector<double> const altitudes(profile.m_altitudes.begin(), profile.m_altitudes.end());
  std::vector<double> seconds;
  seconds.reserve(profile.m_distancesMeters.size());
  for (double const distance : profile.m_distancesMeters)
    seconds.push_back(wearable::route_ahead::GetTimeAt(route, distance));
  std::optional<wearable::PersonalPace> pace(std::in_place);
  pace->SetRoute(profile.m_distancesMeters, altitudes, seconds);
  pace->SetBands(*bands);
  return pace;
}

/// Under the lock, for the rests.
- (wearable::Guidance)guidanceOfRoute:(std::shared_ptr<routing::Route>)route
                             approach:(std::shared_ptr<routing::Route>)approach
                                 pace:(std::optional<wearable::PersonalPace>)pace
                                 type:(MWMWatchRouteType)type
{
  wearable::Guidance guidance(std::move(route), ToVehicle(type), std::move(approach));
  if (pace)
    guidance.SetPace(std::move(*pace));
  auto const * rests = [self restsFor:type];
  guidance.SetRestRatio(rests ? rests->Get() : 0);
  return guidance;
}

- (BOOL)mayHaveOtherWays
{
  return _guidance && _otherWays.MayHaveWays();
}

- (BOOL)findOtherWay
{
  if (!_guidance)
    return NO;
  auto route = _otherWays.Find(*_builder, *_guidance);
  if (!route)
    return NO;
  auto pace = [self paceOfRoute:*route type:_type];
  std::lock_guard lock(_paceMutex);
  _otherWays.Add([self guidanceOfRoute:std::move(route) approach:nullptr pace:std::move(pace) type:_type]);
  return YES;
}

- (NSArray<MWMWatchOtherWay *> *)otherWays
{
  NSMutableArray<MWMWatchOtherWay *> * ways = [NSMutableArray array];
  if (_guidance)
    for (auto const & way : _otherWays.GetShown(*_guidance))
      [ways addObject:[[MWMWatchOtherWay alloc] initWithShown:way]];
  return ways;
}

- (void)chooseOtherWay:(NSInteger)index
{
  std::lock_guard lock(_paceMutex);
  if (_guidance)
    _otherWays.Choose(static_cast<size_t>(index), *_guidance);
}

- (NSString *)knownRoads
{
  return _guidance ? @(_guidance->GetKnownRoads().c_str()) : @"";
}

- (void)clearOtherWays
{
  std::lock_guard lock(_paceMutex);
  _otherWays.Clear();
}

/// The rests of a way of travel: on foot or by bicycle; none for the ruler.
- (wearable::RestRatio *)restsFor:(MWMWatchRouteType)type
{
  switch (type)
  {
  case MWMWatchRouteTypePedestrian: return &_footRests;
  case MWMWatchRouteTypeBicycle: return &_bicycleRests;
  default: return nullptr;
  }
}

- (void)setOuting:(MWMWatchOuting *)outing
{
  std::lock_guard lock(_paceMutex);
  [self applyOuting:outing];
}

- (double)arrivalSecondsWithOuting:(MWMWatchOuting *)outing
{
  std::lock_guard lock(_paceMutex);
  [self applyOuting:outing];
  return _guidance ? _guidance->GetArrivalSeconds() : 0;
}

/// Under the lock.
- (void)applyOuting:(MWMWatchOuting *)outing
{
  auto * rests = [self restsFor:_type];
  if (!rests)
    return;
  if (outing)
    rests->SetOuting(outing.coreOuting);
  if (!_guidance)
    return;
  _guidance->SetRestRatio(rests->Get());
  if (outing)
    _guidance->SetDoneMeters(outing.doneMeters);
}

- (double)plannedArrivalSeconds
{
  std::lock_guard lock(_paceMutex);
  return _guidance ? _guidance->GetPlannedArrivalSeconds() : 0;
}

/// The kept pace of a way of travel: on foot or by bicycle; none for the ruler.
- (wearable::PersonalPace::Bands *)paceBandsFor:(MWMWatchRouteType)type
{
  switch (type)
  {
  case MWMWatchRouteTypePedestrian: return &_footPace;
  case MWMWatchRouteTypeBicycle: return &_bicyclePace;
  default: return nullptr;
  }
}

- (void)setVoiceLocale:(NSString *)locale
{
  _voice.SetLocale(locale.UTF8String);
}

+ (NSString *)textOfTurn:(NSInteger)turn roundaboutExit:(NSInteger)exit locale:(NSString *)locale
{
  for (uint8_t i = 0; i < static_cast<uint8_t>(CarDirection::Count); ++i)
  {
    auto const direction = static_cast<CarDirection>(i);
    if (ToWatchTurn(direction) == turn)
      return
          @(wearable::VoiceNotices::GetDirectionText(locale.UTF8String, direction, static_cast<uint8_t>(exit)).c_str());
  }
  return @"";
}

- (NSString *)recalculatingVoiceText
{
  return @(_voice.GetRecalculatingText().c_str());
}

- (NSString *)arrivedVoiceText
{
  return @(_voice.GetArrivedText().c_str());
}

- (void)setPace:(NSString *)pace bicycle:(BOOL)bicycle
{
  if (auto const kept = wearable::FromKeptText(pace.UTF8String))
  {
    std::lock_guard lock(_paceMutex);
    (bicycle ? _bicyclePace : _footPace) = kept->first;
    (bicycle ? _bicycleRests : _footRests) = kept->second;
  }
}

- (NSString *)paceByBicycle:(BOOL)bicycle
{
  std::lock_guard lock(_paceMutex);
  return @(wearable::ToKeptText(bicycle ? _bicyclePace : _footPace, bicycle ? _bicycleRests : _footRests).c_str());
}

- (double)personalSecondsFrom:(double)fromMeters to:(double)toMeters
{
  std::lock_guard lock(_paceMutex);
  return _guidance ? _guidance->GetSeconds(fromMeters, toMeters) : 0;
}

- (MWMWatchWay)wayTo:(double)routeMeters
{
  std::lock_guard lock(_paceMutex);
  if (!_guidance)
    return {};
  auto const way = _guidance->GetWayTo(routeMeters);
  return {.meters = way.m_meters, .seconds = way.m_seconds};
}

- (NSArray<NSString *> *)missingMapsFrom:(CLLocationCoordinate2D)start
                                     via:(NSArray<CLLocation *> *)stops
                                      to:(CLLocationCoordinate2D)finish
{
  std::vector<m2::PointD> checkpoints = {mercator::FromLatLon(start.latitude, start.longitude)};
  for (CLLocation * stop in stops)
    checkpoints.push_back(mercator::FromLatLon(stop.coordinate.latitude, stop.coordinate.longitude));
  checkpoints.push_back(mercator::FromLatLon(finish.latitude, finish.longitude));
  return ToStrings(_builder->FindMissingMaps(checkpoints));
}

- (NSArray<NSString *> *)missingMapsAlongLatLons:(NSData *)latLons
{
  return ToStrings(_builder->FindMissingMapsAlong(FromLatLons(latLons)));
}

- (NSArray<NSString *> *)missingMapsAlongRoute
{
  if (!_guidance)
    return @[];
  std::vector<m2::PointD> line;
  if (auto const * approach = _guidance->GetApproach())
    line = approach->GetPoly().GetPoints();
  auto const & route = _guidance->GetRoute().GetPoly().GetPoints();
  line.insert(line.end(), route.begin(), route.end());
  return ToStrings(_builder->FindMissingMapsAlong(line));
}

- (NSArray<MWMWatchAheadPoint *> *)aheadWithMarkLatLons:(NSData *)markLatLons
                                              markNames:(NSArray<NSString *> *)markNames
                                                  stops:(NSArray<CLLocation *> *)stops
{
  if (!_guidance)
    return @[];
  auto const & route = _guidance->GetRoute();
  std::vector<wearable::AheadMark> marks;
  auto const markPoints = FromLatLons(markLatLons);
  for (size_t i = 0; i < markPoints.size() && i < markNames.count; ++i)
    marks.push_back({markPoints[i], markNames[i].UTF8String});
  std::vector<m2::PointD> stopPoints;
  for (CLLocation * stop in stops)
    stopPoints.push_back(mercator::FromLatLon(stop.coordinate.latitude, stop.coordinate.longitude));
  int8_t lang = StringUtf8Multilang::GetLangIndex(languages::GetCurrentMapLanguage());
  if (lang == StringUtf8Multilang::kUnsupportedLanguageCode)
    lang = StringUtf8Multilang::kDefaultCode;
  auto const points =
      wearable::route_ahead::FindAhead(*_dataSource, route.GetPoly().GetPoints(), marks, stopPoints, lang);
  NSMutableArray<MWMWatchAheadPoint *> * result = [NSMutableArray arrayWithCapacity:points.size()];
  for (auto const & point : points)
    [result addObject:[[MWMWatchAheadPoint alloc]
                          initWithPoint:point
                                seconds:wearable::route_ahead::GetTimeAt(route, point.m_routeMeters)]];
  return result;
}

+ (double)ascentWithDistances:(NSArray<NSNumber *> *)distances
                   cumAscents:(NSArray<NSNumber *> *)cumAscents
                         from:(double)from
                           to:(double)to
{
  auto const [d, c] = ToProfile(distances, cumAscents);
  return wearable::GetAscentBetween(d, c, from, to);
}

+ (NSNumber *)nearPlaceOf:(NSArray<NSNumber *> *)routeMeters first:(NSInteger)first passed:(double)passed
{
  std::vector<double> meters;
  meters.reserve(routeMeters.count);
  for (NSNumber * place in routeMeters)
    meters.push_back(place.doubleValue);
  auto const near = wearable::route_ahead::GetNearPlace(meters, static_cast<size_t>(first), passed);
  return near ? @(*near) : nil;
}

+ (double)ascentLeftWithDistances:(NSArray<NSNumber *> *)distances
                       cumAscents:(NSArray<NSNumber *> *)cumAscents
                           passed:(double)passed
{
  auto const [d, c] = ToProfile(distances, cumAscents);
  return wearable::GetAscentLeft(d, c, passed);
}

- (MWMWatchRouteResult)buildApproachFrom:(CLLocationCoordinate2D)user
{
  if (!_guidance)
    return MWMWatchRouteResultError;
  std::shared_ptr<routing::Route> approach;
  auto const code = _builder->BuildApproach(ToVehicle(_type), mercator::FromLatLon(user.latitude, user.longitude),
                                            _guidance->GetRoute().GetPoly().GetPoints().front(), approach,
                                            _guidance->GetOffRouteCourse());
  _guidance->OnApproachBuilt(code, std::move(approach));
  return ToResult(code);
}

- (NSData *)approachLatLons
{
  auto const * approach = _guidance ? _guidance->GetApproach() : nullptr;
  return approach ? ToLatLons(approach->GetPoly().GetPoints()) : nil;
}

- (double)approachDistanceMeters
{
  auto const * approach = _guidance ? _guidance->GetApproach() : nullptr;
  return approach ? approach->GetTotalDistanceMeters() : 0;
}

- (double)approachTimeSeconds
{
  auto const * approach = _guidance ? _guidance->GetApproach() : nullptr;
  return approach ? approach->GetTotalTimeSec() : 0;
}

- (MWMWatchRouteResult)followTrackLatLons:(NSData *)latLons
                                     from:(CLLocationCoordinate2D)start
                                     type:(MWMWatchRouteType)type
                                 approach:(BOOL)approach
                                fromStart:(BOOL)fromStart
{
  auto const * floats = static_cast<float const *>(latLons.bytes);
  size_t const count = latLons.length / sizeof(float) / 2;
  kml::TrackGeometry track;
  track.reserve(count);
  for (size_t i = 0; i < count; ++i)
    track.emplace_back(mercator::FromLatLon(floats[2 * i], floats[2 * i + 1]), geometry::kInvalidAltitude);
  auto const user = mercator::FromLatLon(start.latitude, start.longitude);
  std::shared_ptr<routing::Route> route;
  std::shared_ptr<routing::Route> way;
  if (!approach)
  {
    auto const code = _builder->BuildTrack(ToVehicle(type), user, track, route);
    [self keepRoute:std::move(route) approach:nullptr type:type];
    return ToResult(code);
  }
  // Where it is entered, chosen before the approach is built (wearable::ChooseTrackEntry); not for a recovered line
  // (no approach).
  auto const chosen = wearable::ChooseTrackEntry(track, user, fromStart);
  auto const code = _builder->BuildTrackWithApproach(ToVehicle(type), user, chosen.m_track, route, way);
  [self keepRoute:std::move(route) approach:std::move(way) type:type];
  _entersAtNearest = chosen.m_entersAtNearest && code == routing::RouterResultCode::NoError;
  return ToResult(code);
}

- (void)keepWayBack:(std::shared_ptr<routing::Route>)route
             breaks:(std::vector<wearable::RouteBreak>)breaks
               type:(MWMWatchRouteType)type
{
  if (!route)
    return;
  [self keepRoute:std::move(route) type:type];
  _guidance->SetBreaks(std::move(breaks));
}

- (MWMWatchRouteResult)followWayBack:(MWMWatchWayBack *)wayBack
                                from:(CLLocationCoordinate2D)user
                                type:(MWMWatchRouteType)type
{
  auto const & back = wayBack.coreWayBack;
  std::vector<m2::PointD> line;
  line.reserve(back.m_line.size());
  for (auto const & point : back.m_line)
    line.push_back(mercator::FromLatLon(point));
  std::shared_ptr<routing::Route> route;
  std::vector<wearable::RouteBreak> breaks;
  auto const code = _builder->BuildWayBack(ToVehicle(type), mercator::FromLatLon(user.latitude, user.longitude), line,
                                           back.m_breaks, route, breaks);
  [self keepWayBack:std::move(route) breaks:std::move(breaks) type:type];
  return ToResult(code);
}

- (MWMWatchRouteResult)rebuildWayBackFrom:(CLLocationCoordinate2D)user
{
  if (!_guidance)
    return MWMWatchRouteResultError;
  std::shared_ptr<routing::Route> route;
  std::vector<wearable::RouteBreak> breaks;
  auto const code = _builder->RebuildWayBack(ToVehicle(_type), mercator::FromLatLon(user.latitude, user.longitude),
                                             *_guidance, route, breaks);
  [self keepWayBack:std::move(route) breaks:std::move(breaks) type:_type];
  return ToResult(code);
}

- (NSArray<NSNumber *> *)wayBackBreaks
{
  NSMutableArray<NSNumber *> * breaks = [NSMutableArray array];
  if (_guidance)
    for (auto const & b : _guidance->GetBreaks())
      [breaks addObjectsFromArray:@[@(b.m_fromMeters), @(b.m_toMeters)]];
  return breaks;
}

- (NSArray<NSNumber *> *)groundSegments
{
  NSMutableArray<NSNumber *> * segments = [NSMutableArray array];
  if (_guidance)
    for (uint32_t const i : wearable::GetGroundSegments(_guidance->GetRoute()))
      [segments addObject:@(i)];
  return segments;
}

- (MWMWatchRouteResult)followTrail:(MWMWatchTrail *)trail
                              from:(CLLocationCoordinate2D)start
                             entry:(CLLocationCoordinate2D)entry
                           reverse:(BOOL)reverse
                         fromStart:(BOOL)fromStart
                              type:(MWMWatchRouteType)type
{
  std::optional<m2::PointD> entryPoint;
  if (CLLocationCoordinate2DIsValid(entry))
    entryPoint = mercator::FromLatLon(entry.latitude, entry.longitude);
  std::shared_ptr<routing::Route> route;
  std::shared_ptr<routing::Route> approach;
  auto const user = mercator::FromLatLon(start.latitude, start.longitude);
  auto const vehicle = ToVehicle(type);
  if (entryPoint)
  {
    auto const code = _builder->BuildTrailRoute(vehicle, user, trail.relation, entryPoint, reverse, route, &approach);
    [self keepRoute:std::move(route) approach:std::move(approach) type:type];
    return ToResult(code);
  }
  // Where it is entered, chosen before any approach is built (wearable::ChooseTrailEntry), as WearRouter::FollowTrail.
  auto lines = _builder->BuildTrail(trail.relation);
  std::erase_if(lines, [](auto const & line) { return line.size() < 2; });
  if (lines.empty())
    return ToResult(routing::RouterResultCode::RouteNotFound);
  auto const line = wearable::ChooseTrailEntry(std::move(lines), user, fromStart, reverse);
  auto const code = _builder->BuildTrackWithApproach(vehicle, user, line.m_track, route, approach);
  [self keepRoute:std::move(route) approach:std::move(approach) type:type];
  _entersAtNearest = line.m_entersAtNearest && code == routing::RouterResultCode::NoError;
  return ToResult(code);
}

- (void)cancel
{
  _builder->Cancel();
}

- (NSArray<MWMWatchLoop *> *)loops:(MWMWatchLoopRequest *)request
                          maxCount:(NSInteger)maxCount
                          progress:(void (^)(double))progress
{
  auto const loops = wearable::LoopGenerator(*_builder).Generate(request.coreRequest, static_cast<size_t>(maxCount),
                                                                 [progress](double share) { progress(share); });
  NSMutableArray<MWMWatchLoop *> * result = [NSMutableArray arrayWithCapacity:loops.size()];
  for (auto const & loop : loops)
    [result addObject:[[MWMWatchLoop alloc] initWithLoop:loop dataSource:*_dataSource]];
  return result;
}

- (MWMWatchDraftLeg *)draftLegFrom:(CLLocationCoordinate2D)from
                                to:(CLLocationCoordinate2D)to
                              type:(MWMWatchRouteType)type
{
  auto const vehicle = type == MWMWatchRouteTypeRuler ? std::nullopt : std::optional(ToVehicle(type));
  auto leg = wearable::FindDraftLeg(*_builder, vehicle, mercator::FromLatLon(from.latitude, from.longitude),
                                    mercator::FromLatLon(to.latitude, to.longitude));
  return leg ? [[MWMWatchDraftLeg alloc] initWithLeg:std::move(*leg)] : nil;
}

- (void)clearRoute
{
  std::lock_guard lock(_paceMutex);
  _guidance.reset();
  _otherWays.Reset();
  _aside.Drop();
}

- (void)putRouteAside
{
  std::lock_guard lock(_paceMutex);
  _otherWays.Clear();
  if (_guidance)
    _aside.Put(PlannedRoute{std::move(*_guidance), _type, _otherWays});
  _guidance.reset();
  _otherWays.Reset();
}

- (void)dropRouteAside
{
  _aside.Drop();
}

- (void)takeRouteBack
{
  auto planned = _aside.TakeBack();
  if (!planned)
    return;
  std::lock_guard lock(_paceMutex);
  _guidance.emplace(std::move(planned->m_guidance));
  _type = planned->m_type;
  _otherWays = std::move(planned->m_otherWays);
}

- (NSData *)routeLatLons
{
  return _guidance ? ToLatLons(_guidance->GetRoute().GetPoly().GetPoints()) : nil;
}

- (NSArray<MWMWatchTrail *> *)trailsNear:(CLLocationCoordinate2D)center radiusMeters:(double)radiusMeters
{
  // A list to scroll on a watch.
  size_t constexpr kMaxTrails = 30;
  NSMutableArray<MWMWatchTrail *> * trails = [NSMutableArray array];
  auto const found =
      _builder->FindTrails(mercator::FromLatLon(center.latitude, center.longitude), radiusMeters, kMaxTrails);
  for (auto const & trail : found)
    [trails addObject:[[MWMWatchTrail alloc] initWithTrail:trail]];
  return trails;
}

- (MWMWatchTrailPoint *)pointOfTrail:(MWMWatchTrail *)trail nearestTo:(CLLocationCoordinate2D)user
{
  auto const nearest = wearable::GetNearestTrailPoint(_builder->BuildTrail(trail.relation),
                                                      mercator::FromLatLon(user.latitude, user.longitude));
  return nearest ? [[MWMWatchTrailPoint alloc] initWithPoint:*nearest] : nil;
}

- (NSArray<NSData *> *)linesOfTrail:(MWMWatchTrail *)trail
{
  NSMutableArray<NSData *> * lines = [NSMutableArray array];
  for (auto const & line : _builder->BuildTrail(trail.relation))
    [lines addObject:ToLatLons(ToPoints(line))];
  return lines;
}

- (MWMWatchElevation *)elevationOfTrail:(MWMWatchTrail *)trail entry:(CLLocationCoordinate2D)entry
{
  auto const lines = _builder->BuildTrail(trail.relation);
  auto const longest =
      std::max_element(lines.begin(), lines.end(), [](auto const & l, auto const & r) { return l.size() < r.size(); });
  if (longest == lines.end())
    return nil;
  MWMWatchElevation * elevation =
      [MWMWatchElevation elevationWithProfile:wearable::MakeElevationProfile(*longest, kChartPoints)];
  if (elevation && CLLocationCoordinate2DIsValid(entry))
  {
    elevation.entryDistance =
        @(wearable::GetDistanceAlong(*longest, mercator::FromLatLon(entry.latitude, entry.longitude)));
  }
  return elevation;
}

- (MWMWatchElevation *)routeElevation
{
  if (!_guidance)
    return nil;
  // Straight over bridges and through tunnels, not along the terrain under or over them.
  auto const & route = _guidance->GetRoute();
  return [MWMWatchElevation
      elevationWithProfile:wearable::MakeElevationProfile(route, kChartPoints, _builder->GetBridgesAndTunnels(route))];
}

- (MWMWatchRouteComposition *)compositionOfTrack:(NSData *)latLons
{
  auto const * floats = static_cast<float const *>(latLons.bytes);
  std::vector<m2::PointD> track;
  track.reserve(latLons.length / sizeof(float) / 2);
  for (size_t i = 0; i + 1 < latLons.length / sizeof(float); i += 2)
    track.push_back(mercator::FromLatLon(floats[i], floats[i + 1]));
  auto const composition = wearable::GetTrackComposition(track, *_dataSource);
  if (composition.GetTotalMeters() <= 0)
    return nil;
  return [[MWMWatchRouteComposition alloc] initWithComposition:composition];
}

- (MWMWatchRouteComposition *)compositionOfWay:(NSData *)latLons stretchStarts:(NSArray<NSNumber *> *)stretchStarts
{
  auto const * floats = static_cast<float const *>(latLons.bytes);
  size_t const count = latLons.length / sizeof(float) / 2;
  std::set<size_t> starts;
  for (NSNumber * start in stretchStarts)
    starts.insert(start.unsignedIntegerValue);
  std::vector<std::vector<m2::PointD>> stretches;
  for (size_t i = 0; i < count; ++i)
  {
    if (stretches.empty() || starts.count(i))
      stretches.emplace_back();
    stretches.back().push_back(mercator::FromLatLon(floats[2 * i], floats[2 * i + 1]));
  }
  auto const composition = wearable::GetWayComposition(stretches, *_dataSource);
  if (composition.GetTotalMeters() <= 0)
    return nil;
  return [[MWMWatchRouteComposition alloc] initWithComposition:composition];
}

- (MWMWatchRouteComposition *)routeComposition
{
  if (!_guidance)
    return nil;
  auto const composition = _builder->GetComposition(_guidance->GetRoute());
  double const total = composition.GetTotalMeters();
  double const other = composition.m_wayMeters[static_cast<size_t>(wearable::RouteComposition::Way::Other)];
  // A track's or the ruler's lines go along no roads the maps know.
  if (total <= 0 || other > total * 0.9)
    return nil;
  return [[MWMWatchRouteComposition alloc] initWithComposition:composition];
}

- (double)routeDistanceMeters
{
  return _guidance ? _guidance->GetRoute().GetTotalDistanceMeters() : 0;
}

- (double)routeTimeSeconds
{
  std::lock_guard lock(_paceMutex);
  return _guidance ? _guidance->GetSeconds(0, _guidance->GetRoute().GetTotalDistanceMeters()) : 0;
}

- (MWMWatchNavigationState *)updateWithLocation:(CLLocation *)location
{
  if (!_guidance)
    return nil;
  location::GpsInfo info;
  info.m_source = location::EAppleNative;
  info.m_timestamp = location.timestamp.timeIntervalSince1970;
  info.m_latitude = location.coordinate.latitude;
  info.m_longitude = location.coordinate.longitude;
  info.m_horizontalAccuracy = location.horizontalAccuracy;
  if (location.speed >= 0)
    info.m_speed = location.speed;
  if (location.course >= 0)
    info.m_bearing = location.course;
  std::lock_guard lock(_paceMutex);
  auto state = _guidance->Update(info);
  if (state.m_rebuilds)
    state.m_hasMapHere = _builder->HasMapAt(mercator::FromLatLon(info.m_latitude, info.m_longitude));
  // The pace learned is kept for the next routes of the way of travel.
  if (auto const * pace = _guidance->GetPace(); pace)
    if (auto * bands = [self paceBandsFor:_type])
      *bands = pace->GetBands();
  auto * result = [[MWMWatchNavigationState alloc] initWithState:state offRouteCount:_guidance->GetOffRouteCount()];
  _voice.SetUnits(measurement_utils::GetMeasurementUnits());
  result.voiceText = @(_voice.GetText(state, _followsTrack).c_str());
  return result;
}

@end

@implementation MWMWatchEnergy

+ (nullable NSNumber *)activeKcalForType:(MWMWatchRouteType)type
                                weightKg:(double)weightKg
                                ageYears:(double)ageYears
                                     sex:(MWMWatchSex)sex
                                   times:(NSArray<NSNumber *> *)times
                               distances:(NSArray<NSNumber *> *)distances
                               altitudes:(NSArray<NSNumber *> *)altitudes
                              heartRates:(NSArray<NSNumber *> *)heartRates
{
  using wearable::WorkoutEnergy;
  WorkoutEnergy::Activity activity = WorkoutEnergy::Activity::OnFoot;
  if (type == MWMWatchRouteTypeBicycle)
    activity = WorkoutEnergy::Activity::Cycling;
  WorkoutEnergy::Sex const coreSex = sex == MWMWatchSexMale   ? WorkoutEnergy::Sex::Male
                                   : sex == MWMWatchSexFemale ? WorkoutEnergy::Sex::Female
                                                              : WorkoutEnergy::Sex::Unknown;

  NSUInteger const count = std::min({times.count, distances.count, altitudes.count, heartRates.count});
  std::vector<WorkoutEnergy::Segment> segments;
  for (NSUInteger i = 1; i < count; ++i)
  {
    double const from = altitudes[i - 1].doubleValue, to = altitudes[i].doubleValue;
    segments.push_back({times[i].doubleValue - times[i - 1].doubleValue,
                        distances[i].doubleValue - distances[i - 1].doubleValue,
                        std::isnan(from) || std::isnan(to) ? 0 : to - from, heartRates[i].doubleValue});
  }
  auto const kcal = WorkoutEnergy::GetActiveKcal(activity, {weightKg, ageYears, coreSex}, segments);
  return kcal ? @(*kcal) : nil;
}

@end

@implementation MWMWatchSplit

- (instancetype)initWithSplit:(wearable::workout_analysis::Split const &)split isFastest:(BOOL)isFastest
{
  self = [super init];
  if (self)
  {
    _meters = split.m_meters;
    _seconds = split.m_seconds;
    if (split.m_averageHeartRate)
      _averageHeartRate = @(*split.m_averageHeartRate);
    _isFastest = isFastest;
  }
  return self;
}

@end

@implementation MWMWatchWorkoutAnalysis

+ (double)maxHeartRateForAge:(double)ageYears
{
  return wearable::workout_analysis::GetMaxHeartRate(ageYears);
}

+ (NSArray<NSNumber *> *)zoneBounds
{
  NSMutableArray<NSNumber *> * bounds = [NSMutableArray array];
  for (double const bound : wearable::workout_analysis::kZoneBounds)
    [bounds addObject:@(bound)];
  return bounds;
}

- (instancetype)initWithTimes:(NSArray<NSNumber *> *)times
                    distances:(NSArray<NSNumber *> *)distances
                    altitudes:(NSArray<NSNumber *> *)altitudes
                   heartRates:(NSArray<NSNumber *> *)heartRates
                   unitMeters:(double)unitMeters
                 maxHeartRate:(double)maxHeartRate
{
  self = [super init];
  if (!self)
    return nil;
  namespace analysis = wearable::workout_analysis;
  NSUInteger const count = std::min({times.count, distances.count, altitudes.count, heartRates.count});
  std::vector<wearable::WorkoutPoint> points;
  points.reserve(count);
  for (NSUInteger i = 0; i < count; ++i)
  {
    wearable::WorkoutPoint point{times[i].doubleValue, distances[i].doubleValue, {}, {}};
    if (double const altitude = altitudes[i].doubleValue; !std::isnan(altitude))
      point.m_altitude = altitude;
    if (double const rate = heartRates[i].doubleValue; rate > 0)
      point.m_heartRate = rate;
    points.push_back(point);
  }

  NSMutableArray<NSNumber *> * zones = [NSMutableArray array];
  for (double const seconds : analysis::GetZoneSeconds(points, maxHeartRate))
    [zones addObject:@(seconds)];
  _zoneSeconds = zones;

  auto const terrain = analysis::GetTerrain(points);
  _uphillMeters = terrain.m_uphillMeters;
  _downhillMeters = terrain.m_downhillMeters;
  if (terrain.m_minAltitude)
    _minAltitude = @(*terrain.m_minAltitude);
  if (terrain.m_maxAltitude)
    _maxAltitude = @(*terrain.m_maxAltitude);
  _maxSpeed = analysis::GetMaxSpeed(points);

  auto const splits = analysis::GetSplits(points, unitMeters);
  auto const fastest = analysis::GetFastestSplit(splits, unitMeters);
  NSMutableArray<MWMWatchSplit *> * result = [NSMutableArray arrayWithCapacity:splits.size()];
  for (size_t i = 0; i < splits.size(); ++i)
    [result addObject:[[MWMWatchSplit alloc] initWithSplit:splits[i] isFastest:fastest == i]];
  _splits = result;
  return self;
}

@end

@implementation MWMWatchRouteComposition

- (instancetype)initWithComposition:(wearable::RouteComposition const &)composition
{
  self = [super init];
  if (self)
  {
    NSMutableArray<NSNumber *> * surfaces = [NSMutableArray array];
    for (double const meters : composition.m_surfaceMeters)
      [surfaces addObject:@(meters)];
    _surfaceMeters = surfaces;
    NSMutableArray<NSNumber *> * ways = [NSMutableArray array];
    for (double const meters : composition.m_wayMeters)
      [ways addObject:@(meters)];
    _wayMeters = ways;
  }
  return self;
}

@end

namespace
{
NSArray<NSArray<NSNumber *> *> * ToNumbers(wearable::MetricPages const & pages)
{
  NSMutableArray<NSArray<NSNumber *> *> * result = [NSMutableArray arrayWithCapacity:pages.size()];
  for (auto const & page : pages)
  {
    NSMutableArray<NSNumber *> * fields = [NSMutableArray arrayWithCapacity:page.size()];
    for (auto const metric : page)
      [fields addObject:@(static_cast<NSInteger>(metric))];
    [result addObject:fields];
  }
  return result;
}

wearable::MetricPages FromNumbers(NSArray<NSArray<NSNumber *> *> * numbers)
{
  wearable::MetricPages pages;
  for (NSArray<NSNumber *> * fields in numbers)
  {
    auto & page = pages.emplace_back();
    for (NSNumber * field in fields)
      page.push_back(static_cast<wearable::Metric>(field.integerValue));
  }
  return pages;
}

wearable::WorkoutKind ToKind(MWMWatchWorkoutKind kind)
{
  return static_cast<wearable::WorkoutKind>(kind);
}
}  // namespace

@implementation MWMWatchAheadPoint

- (instancetype)initWithPoint:(wearable::AheadPoint const &)point seconds:(double)seconds
{
  self = [super init];
  if (self)
  {
    _kind = static_cast<MWMWatchAheadKind>(point.m_kind);
    _name = @(point.m_name.c_str());
    auto const latLon = mercator::ToLatLon(point.m_point);
    _coordinate = CLLocationCoordinate2DMake(latLon.m_lat, latLon.m_lon);
    _routeMeters = point.m_routeMeters;
    _routeSeconds = seconds;
    _offsetMeters = point.m_offsetMeters;
  }
  return self;
}

@end

@interface MWMWatchLap ()
- (instancetype)initWithLap:(wearable::workout_events::Lap const &)lap;
@end

@implementation MWMWatchLap

- (instancetype)initWithLap:(wearable::workout_events::Lap const &)lap
{
  self = [super init];
  if (self)
  {
    _number = lap.m_number;
    _meters = lap.m_meters;
    _seconds = lap.m_seconds;
  }
  return self;
}

@end

// The light is passed by its number: the same order as the core's.
static_assert(static_cast<NSInteger>(wearable::daylight::Light::NearSunset) == MWMWatchArrivalLightNearSunset);
static_assert(static_cast<NSInteger>(wearable::daylight::Light::AfterDark) == MWMWatchArrivalLightAfterDark);

@implementation MWMWatchDaylight

+ (NSNumber *)secondsToSunsetAt:(CLLocationCoordinate2D)coordinate now:(NSDate *)now
{
  auto const seconds = wearable::daylight::GetSecondsToSunset(static_cast<time_t>(now.timeIntervalSince1970),
                                                              coordinate.latitude, coordinate.longitude);
  return seconds ? @(*seconds) : nil;
}

+ (NSDate *)sunsetAt:(CLLocationCoordinate2D)coordinate now:(NSDate *)now
{
  auto const evening = wearable::daylight::GetEvening(static_cast<time_t>(now.timeIntervalSince1970),
                                                      coordinate.latitude, coordinate.longitude);
  return evening ? [NSDate dateWithTimeIntervalSince1970:evening->m_sunset] : nil;
}

+ (MWMWatchArrivalLight)arrivalLightAt:(CLLocationCoordinate2D)finish arrival:(NSDate *)arrival now:(NSDate *)now
{
  return static_cast<MWMWatchArrivalLight>(wearable::daylight::GetArrivalLight(
      static_cast<time_t>(now.timeIntervalSince1970), static_cast<time_t>(arrival.timeIntervalSince1970),
      finish.latitude, finish.longitude));
}

+ (NSInteger)daysAfterTodayOfArrival:(NSDate *)arrival now:(NSDate *)now
{
  NSTimeZone * zone = NSTimeZone.localTimeZone;
  return wearable::daylight::GetDaysAfter(
      static_cast<time_t>(now.timeIntervalSince1970), static_cast<int32_t>([zone secondsFromGMTForDate:now]),
      static_cast<time_t>(arrival.timeIntervalSince1970), static_cast<int32_t>([zone secondsFromGMTForDate:arrival]));
}

@end

@implementation MWMWatchMetrics

+ (NSArray<NSArray<NSNumber *> *> *)defaultPagesForKind:(MWMWatchWorkoutKind)kind navigating:(BOOL)navigating
{
  return ToNumbers(wearable::workout_metrics::GetDefaultPages(ToKind(kind), navigating));
}

+ (NSArray<NSNumber *> *)choicesForKind:(MWMWatchWorkoutKind)kind navigating:(BOOL)navigating
{
  return ToNumbers({wearable::workout_metrics::GetChoices(ToKind(kind), navigating)}).firstObject;
}

+ (NSArray<NSArray<NSNumber *> *> *)largeTypePages:(NSArray<NSArray<NSNumber *> *> *)pages
{
  return ToNumbers(wearable::workout_metrics::ToLargeType(FromNumbers(pages)));
}

+ (NSString *)stringFromPages:(NSArray<NSArray<NSNumber *> *> *)pages
{
  return @(wearable::workout_metrics::ToString(FromNumbers(pages)).c_str());
}

+ (NSArray<NSArray<NSNumber *> *> *)pagesFromString:(NSString *)text
                                               kind:(MWMWatchWorkoutKind)kind
                                         navigating:(BOOL)navigating
{
  auto const pages = wearable::workout_metrics::FromString(text.UTF8String, ToKind(kind), navigating);
  return pages ? ToNumbers(*pages) : nil;
}

+ (double)shortWorkoutMeters
{
  return wearable::workout_events::kShortWorkoutMeters;
}

+ (NSInteger)zoneOfHeartRate:(double)heartRate maxHeartRate:(double)maxHeartRate
{
  return static_cast<NSInteger>(wearable::workout_metrics::GetZone(heartRate, maxHeartRate).value_or(0));
}

@end

namespace
{
// The monotonic clock that counts in sleep: the session's times, which a time sync does not move.
double MonoNow()
{
  return clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1e9;
}

// A position's time on that clock: CLLocation has only a wall time, its age is taken from it (up to a few seconds).
double MonoOf(NSDate * date)
{
  // Fixes delivered late in a batch (the wrist down, a deferred delivery) keep their own times, as on Wear OS, which
  // dates each by its own clock: clamped to 5 s they all came at about now - 5 s and the route filter dropped them
  // (review 2). The session's floor keeps the order.
  double constexpr kMaxAgeSeconds = 600;
  return MonoNow() - std::clamp(-date.timeIntervalSinceNow, 0.0, kMaxAgeSeconds);
}

int64_t WallMsNow()
{
  return static_cast<int64_t>(std::llround(NSDate.date.timeIntervalSince1970 * 1000));
}

NSNumber * _Nullable ToNumber(std::optional<double> const & value)
{
  return value ? @(*value) : nil;
}

NSDate * ToDate(int64_t wallMs)
{
  return [NSDate dateWithTimeIntervalSince1970:wallMs / 1000.0];
}
}  // namespace

@implementation MWMWatchRouteRebuild
{
  wearable::RouteRebuild _rebuild;
}

- (MWMWatchRebuildAction)actionAt:(CLLocationCoordinate2D)position offRoute:(BOOL)offRoute hasMap:(BOOL)hasMap
{
  return static_cast<MWMWatchRebuildAction>(
      _rebuild.OnPosition(MonoNow(), ms::LatLon(position.latitude, position.longitude), offRoute, hasMap));
}

- (void)didBuild:(BOOL)success
{
  _rebuild.OnBuilt(MonoNow(), success);
}

- (void)reset
{
  _rebuild.Reset();
}

- (void)retry
{
  _rebuild.Retry();
}

- (BOOL)couldNotRebuild
{
  return _rebuild.CouldNotRebuild();
}

- (BOOL)noMap
{
  return _rebuild.GetReason() == wearable::RouteRebuild::Reason::NoMap;
}
@end

@implementation MWMWatchMissedStop
{
  wearable::MissedStop _missed;
}

- (BOOL)onLocation:(CLLocation *)location stop:(nullable CLLocation *)stop state:(MWMWatchNavigationState *)state
{
  wearable::MissedStop::Position position;
  position.m_latLon = {location.coordinate.latitude, location.coordinate.longitude};
  position.m_accuracyMeters = location.horizontalAccuracy;
  if (stop)
    position.m_stop = ms::LatLon(stop.coordinate.latitude, stop.coordinate.longitude);
  if (state.metersToStop)
    position.m_metersToStop = state.metersToStop.doubleValue;
  // By the roads, where alone there are stops, off the route for sure.
  position.m_offRoute = state.rebuilds;
  return _missed.OnPosition(position);
}

- (BOOL)isAsked
{
  return _missed.IsAsked();
}

- (void)close
{
  _missed.Close();
}

- (void)reset
{
  _missed.Reset();
}

- (BOOL)mutes:(MWMWatchTurnNotice)notice
{
  static_assert(MWMWatchTurnNoticeRouteStart == static_cast<NSInteger>(wearable::RouteFollower::Notice::RouteStart));
  return _missed.Mutes(static_cast<wearable::RouteFollower::Notice>(notice));
}
@end

@implementation MWMWatchWorkoutEvent

- (instancetype)initWithEvent:(wearable::WorkoutSession::Event const &)event
                      session:(wearable::WorkoutSession const &)session
{
  self = [super init];
  if (self)
  {
    _type = static_cast<MWMWatchWorkoutEventType>(event.m_type);
    _byUser = event.m_byUser;
    if (event.m_type == wearable::WorkoutSession::Event::Type::Lap)
      _lap = [[MWMWatchLap alloc] initWithLap:event.m_lap];
    _date = ToDate(session.ToWallMs(event.m_seconds));
    if (event.m_settledSince)
      _settledSince = ToDate(session.ToWallMs(*event.m_settledSince));
  }
  return self;
}

@end

namespace
{
std::vector<ms::LatLon> ToLatLons(NSArray<NSNumber *> * latLons)
{
  std::vector<ms::LatLon> line;
  line.reserve(latLons.count / 2);
  for (NSUInteger i = 0; i + 1 < latLons.count; i += 2)
    line.emplace_back(latLons[i].doubleValue, latLons[i + 1].doubleValue);
  return line;
}

NSArray<NSNumber *> * ToNumbers(std::vector<ms::LatLon> const & line)
{
  NSMutableArray<NSNumber *> * result = [NSMutableArray arrayWithCapacity:line.size() * 2];
  for (auto const & point : line)
  {
    [result addObject:@(point.m_lat)];
    [result addObject:@(point.m_lon)];
  }
  return result;
}
}  // namespace

@implementation MWMWatchResumeCourse

- (instancetype)initWithCourse:(wearable::ResumeCourse const &)course
{
  self = [super init];
  if (self)
  {
    _byRoads = course.m_byRoads;
    _start = course.m_start ? CLLocationCoordinate2DMake(course.m_start->m_lat, course.m_start->m_lon)
                            : kCLLocationCoordinate2DInvalid;
    _line = ToNumbers(course.m_line);
    _hasApproach = course.m_hasApproach;
  }
  return self;
}

@end

@implementation MWMWatchWorkoutSnapshot

- (instancetype)initWithSnapshot:(wearable::WorkoutSession::Snapshot const &)snapshot
{
  self = [super init];
  if (self)
  {
    _state = static_cast<MWMWatchWorkoutState>(snapshot.m_state);
    _movingSeconds = snapshot.m_movingSeconds;
    _shownMovingSeconds = snapshot.m_shownMovingSeconds;
    _totalSeconds = snapshot.m_totalSeconds;
    _meters = snapshot.m_meters;
    _currentSpeed = ToNumber(snapshot.m_currentSpeed);
    _averageSpeed = ToNumber(snapshot.m_averageSpeed);
    _positionLost = snapshot.m_positionLost;
    _isMoving = snapshot.m_isMoving;
    _altitude = ToNumber(snapshot.m_altitude);
    _ascent = ToNumber(snapshot.m_ascent);
    _descent = ToNumber(snapshot.m_descent);
  }
  return self;
}

@end

@implementation MWMWatchWorkoutSample

- (instancetype)initWithPoint:(wearable::WorkoutPoint const &)point
{
  self = [super init];
  if (self)
  {
    _time = point.m_time;
    _distance = point.m_distance;
    _altitude = ToNumber(point.m_altitude);
    _heartRate = ToNumber(point.m_heartRate);
  }
  return self;
}

@end

// The mode and the setting are passed by their numbers: the same order as the core's.
static_assert(static_cast<NSInteger>(wearable::BackMode::Shortest) == MWMWatchBackModeShortest);
static_assert(static_cast<NSInteger>(wearable::BackSetting::Shortest) == MWMWatchBackSettingShortest);
static_assert(static_cast<NSInteger>(wearable::BackSetting::Ask) == MWMWatchBackSettingAsk);

@implementation MWMWatchMark

- (instancetype)initWithMark:(wearable::WorkoutSession::Mark const &)mark
                     session:(wearable::WorkoutSession const &)session
                   isWaiting:(BOOL)isWaiting
{
  self = [super init];
  if (self)
  {
    _number = mark.m_number;
    _coordinate = CLLocationCoordinate2DMake(mark.m_position.m_lat, mark.m_position.m_lon);
    _date = ToDate(session.ToWallMs(mark.m_seconds));
    _isWaiting = isWaiting;
  }
  return self;
}

@end

@implementation MWMWatchBackChoice

- (instancetype)initWithMark:(NSInteger)mark mode:(MWMWatchBackMode)mode
{
  self = [super init];
  if (self)
  {
    _mark = mark;
    _mode = mode;
  }
  return self;
}

@end

@implementation MWMWatchWayBack
{
  wearable::WayBack _wayBack;
}

- (instancetype)initWithWayBack:(wearable::WayBack)wayBack
{
  self = [super init];
  if (self)
    _wayBack = std::move(wayBack);
  return self;
}

- (instancetype)initWithLine:(NSArray<NSNumber *> *)latLons
                      breaks:(NSArray<NSNumber *> *)breaks
                passedMeters:(double)passedMeters
                        user:(CLLocationCoordinate2D)user
{
  std::vector<wearable::RouteBreak> routeBreaks;
  for (NSUInteger i = 0; i + 1 < breaks.count; i += 2)
    routeBreaks.push_back({breaks[i].doubleValue, breaks[i + 1].doubleValue});
  return [self initWithWayBack:wearable::GetResumeWayBack(ToLatLons(latLons), routeBreaks, passedMeters,
                                                          ms::LatLon(user.latitude, user.longitude))];
}

- (wearable::WayBack const &)coreWayBack
{
  return _wayBack;
}

- (CLLocationCoordinate2D)target
{
  return CLLocationCoordinate2DMake(_wayBack.m_target.m_lat, _wayBack.m_target.m_lon);
}

- (NSArray<NSNumber *> *)line
{
  return ToNumbers(_wayBack.m_line);
}

- (NSArray<NSNumber *> *)breaks
{
  NSMutableArray<NSNumber *> * breaks = [NSMutableArray arrayWithCapacity:_wayBack.m_breaks.size()];
  for (size_t const at : _wayBack.m_breaks)
    [breaks addObject:@(at)];
  return breaks;
}

@end

static_assert(static_cast<NSInteger>(wearable::start_countdown::Tap::None) == MWMWatchCountdownTapNone);
static_assert(static_cast<NSInteger>(wearable::start_countdown::Tap::Light) == MWMWatchCountdownTapLight);
static_assert(static_cast<NSInteger>(wearable::start_countdown::Tap::Strong) == MWMWatchCountdownTapStrong);

@implementation MWMWatchCountdownStep

+ (BOOL)isNeededWhenOn:(BOOL)isOn byUser:(BOOL)isByUser outingRunning:(BOOL)isOutingRunning
{
  return wearable::start_countdown::IsNeeded(isOn, isByUser, isOutingRunning);
}

- (instancetype)initWithSeconds:(double)seconds shown:(NSInteger)shown
{
  self = [super init];
  if (self)
  {
    auto const step = wearable::start_countdown::GetStep(seconds, static_cast<int>(shown));
    _number = step.m_number;
    _ringShare = step.m_ringShare;
    _tap = static_cast<MWMWatchCountdownTap>(step.m_tap);
    _nextSeconds = step.m_nextSeconds;
  }
  return self;
}

@end

@implementation MWMWatchWorkout
{
  std::unique_ptr<wearable::WorkoutSession> _session;
}

- (instancetype)initWithSession:(std::unique_ptr<wearable::WorkoutSession>)session
{
  self = [super init];
  if (self)
    _session = std::move(session);
  return self;
}

- (instancetype)initWithKind:(MWMWatchWorkoutKind)kind
                        type:(MWMWatchRouteType)type
                   autoPause:(BOOL)autoPause
                      isFree:(BOOL)isFree
                   lapMeters:(double)lapMeters
        distanceFilterMeters:(double)distanceFilterMeters
                     routeId:(NSString *)routeId
                 journalPath:(NSString *)journalPath
{
  wearable::WorkoutSession::Config config;
  config.m_kind = static_cast<wearable::WorkoutKind>(kind);
  config.m_vehicle = ToVehicle(type);
  config.m_autoPause = autoPause;
  config.m_isFree = isFree;
  config.m_lapUnitMeters = lapMeters;
  config.m_distanceFilterMeters = distanceFilterMeters;
  config.m_routeId = routeId.UTF8String;
  return [self initWithSession:std::make_unique<wearable::WorkoutSession>(config, journalPath.UTF8String, MonoNow(),
                                                                          WallMsNow())];
}

- (wearable::WorkoutSession const &)session
{
  return *_session;
}

+ (MWMWatchWorkoutKind)kindForType:(MWMWatchRouteType)type
{
  return static_cast<MWMWatchWorkoutKind>(wearable::workout_session::GetKind(ToVehicle(type)));
}

+ (MWMWatchWorkoutKind)startKindWithLastChosen:(NSInteger)lastChosen
{
  return static_cast<MWMWatchWorkoutKind>(wearable::workout_session::GetStartKind(static_cast<int>(lastChosen)));
}

+ (BOOL)journalWaitingForKind:(MWMWatchWorkoutKind)kind
                         type:(MWMWatchRouteType)type
                      routeId:(NSString *)routeId
                  journalPath:(NSString *)journalPath
{
  wearable::WorkoutSession::Config config;
  config.m_kind = static_cast<wearable::WorkoutKind>(kind);
  config.m_vehicle = ToVehicle(type);
  config.m_routeId = routeId.UTF8String;
  return wearable::WorkoutSession::JournalWaiting(config, journalPath.UTF8String, WallMsNow());
}

+ (nullable instancetype)recoverFromJournal:(NSString *)journalPath
{
  auto session = wearable::WorkoutSession::Recover(journalPath.UTF8String, MonoNow(), WallMsNow());
  return session ? [[self alloc] initWithSession:std::move(session)] : nil;
}

- (NSString *)routeId
{
  return @(_session->GetHeader().m_routeId.c_str());
}

- (BOOL)waitsForRoute
{
  return _session->IsWaitingForRoute();
}

- (BOOL)isFree
{
  return _session->GetHeader().m_isFree;
}

- (BOOL)isNavigation
{
  return _session->IsNavigation();
}

- (double)lapMeters
{
  return _session->GetHeader().m_lapUnitMeters;
}

- (MWMWatchWorkoutKind)kind
{
  return static_cast<MWMWatchWorkoutKind>(_session->GetHeader().m_kind);
}

- (MWMWatchWorkoutState)state
{
  return static_cast<MWMWatchWorkoutState>(_session->GetState());
}

- (void)addLocation:(CLLocation *)location demAltitude:(double)demAltitude isEarlier:(BOOL)isEarlier
{
  wearable::activity_journal::Fix fix;
  fix.m_lat = location.coordinate.latitude;
  fix.m_lon = location.coordinate.longitude;
  if (location.verticalAccuracy > 0)
  {
    fix.m_altitude = location.altitude;
    fix.m_verticalAccuracy = location.verticalAccuracy;
  }
  if (location.horizontalAccuracy >= 0)
    fix.m_horizontalAccuracy = location.horizontalAccuracy;
  if (location.speed >= 0)
    fix.m_speed = location.speed;
  if (location.speedAccuracy >= 0)
    fix.m_speedAccuracy = location.speedAccuracy;
  if (location.course >= 0)
    fix.m_course = location.course;
  if (!std::isnan(demAltitude))
    fix.m_demAltitude = demAltitude;
  _session->OnFix(MonoOf(location.timestamp), fix, isEarlier);
}

- (void)addHeartRate:(double)bpm
{
  _session->OnHeartRate(MonoNow(), bpm);
}

- (void)addPressure:(double)pascals
{
  _session->OnPressure(MonoNow(), pascals);
}

- (BOOL)holdsWay
{
  return _session->IsHoldingWay();
}

- (BOOL)hasCountedWay
{
  return _session->HasCountedWay();
}

- (BOOL)wantsTerrain
{
  return _session->WantsTerrain(MonoNow());
}

- (void)addTerrain:(double)meters latitude:(double)latitude longitude:(double)longitude
{
  _session->OnTerrain(MonoNow(), latitude, longitude, meters);
}

- (void)setMotionStill:(nullable NSNumber *)isStill
{
  _session->OnMotion(MonoNow(), isStill ? std::optional<bool>(isStill.boolValue) : std::nullopt);
}

- (void)setProgress:(double)passedMeters
{
  _session->OnProgress(MonoNow(), passedMeters);
}

- (nullable NSNumber *)passedMeters
{
  return ToNumber(_session->GetPassedMeters());
}

- (BOOL)endsAtArrivalWithBackMark:(nullable NSNumber *)backMark
{
  return _session->OnArrival(MonoNow(), backMark ? std::optional<int>(backMark.intValue) : std::nullopt);
}

+ (MWMWatchResumeCourse *)resumeCourseOfLine:(NSArray<NSNumber *> *)latLons
                                     byRoads:(BOOL)byRoads
                               waitsForRoute:(BOOL)waitsForRoute
                                passedMeters:(double)passedMeters
                                        user:(CLLocationCoordinate2D)user
{
  return [[MWMWatchResumeCourse alloc]
      initWithCourse:wearable::GetResumeCourse(ToLatLons(latLons), byRoads, waitsForRoute, passedMeters,
                                               ms::LatLon(user.latitude, user.longitude))];
}

+ (NSArray<NSNumber *> *)handOverLineOfLine:(NSArray<NSNumber *> *)latLons
                                 metersLeft:(double)metersLeft
                                       user:(CLLocationCoordinate2D)user
{
  return ToNumbers(wearable::phone_route::GetHandOverLine(ToLatLons(latLons), metersLeft,
                                                          ms::LatLon(user.latitude, user.longitude)));
}

- (void)setDistanceFilter:(double)meters resting:(BOOL)resting
{
  wearable::PowerPlan plan;
  plan.m_distanceFilterMeters = meters;
  plan.m_location = resting ? wearable::LocationAccuracy::Coarse : wearable::LocationAccuracy::Precise;
  _session->OnPowerPlan(MonoNow(), plan);
}

- (void)setPaused:(BOOL)paused
{
  _session->SetPaused(MonoNow(), paused);
}

- (BOOL)pauseProvisional
{
  return _session->IsPauseProvisional();
}

- (NSDate *)pauseStartDate
{
  auto const start = _session->GetPauseStartSeconds();
  return start ? ToDate(_session->ToWallMs(*start)) : nil;
}

- (BOOL)pausedByUser
{
  return _session->IsPausedByUser();
}

- (MWMWatchLap *)markLap
{
  return [[MWMWatchLap alloc] initWithLap:_session->MarkLap(MonoNow())];
}

- (MWMWatchMark *)dropMarkAt:(CLLocationCoordinate2D)coordinate isNew:(BOOL *)isNew
{
  std::optional<ms::LatLon> position;
  if (CLLocationCoordinate2DIsValid(coordinate))
    position = ms::LatLon(coordinate.latitude, coordinate.longitude);
  auto const marked = _session->DropMark(MonoNow(), position);
  if (isNew)
    *isNew = marked && marked->m_isNew;
  return marked ? [[MWMWatchMark alloc] initWithMark:marked->m_mark session:*_session isWaiting:marked->m_isWaiting]
                : nil;
}

- (std::optional<double>)onMarkTold:(bool)isTold
{
  return _session->OnMarkTold(MonoNow(), isTold);
}

- (NSArray<MWMWatchMark *> *)marks
{
  NSMutableArray<MWMWatchMark *> * marks = [NSMutableArray array];
  for (auto const & mark : _session->GetMarks())
    [marks addObject:[[MWMWatchMark alloc] initWithMark:mark session:*_session isWaiting:NO]];
  return marks;
}

- (NSArray<MWMWatchBackChoice *> *)backChoicesFor:(MWMWatchBackSetting)setting
{
  NSMutableArray<MWMWatchBackChoice *> * choices = [NSMutableArray array];
  for (auto const & choice : wearable::GetBackChoices(*_session, static_cast<wearable::BackSetting>(setting)))
  {
    [choices addObject:[[MWMWatchBackChoice alloc] initWithMark:choice.m_mark
                                                           mode:static_cast<MWMWatchBackMode>(choice.m_mode)]];
  }
  return choices;
}

- (MWMWatchWayBack *)wayBackFor:(MWMWatchBackChoice *)choice
{
  auto back =
      wearable::GetWayBack(*_session, {static_cast<int>(choice.mark), static_cast<wearable::BackMode>(choice.mode)});
  return back ? [[MWMWatchWayBack alloc] initWithWayBack:std::move(*back)] : nil;
}

- (void)end
{
  _session->End(MonoNow(), WallMsNow());
}

- (void)tick
{
  _session->Tick(MonoNow(), WallMsNow());
}

- (NSTimeInterval)tickDelay
{
  return _session->GetTickDelay(MonoNow());
}

- (MWMWatchWorkoutSnapshot *)snapshotAt:(NSDate *)date
{
  // TimelineView draws ahead, a minute with the wrist down: that time is shown but not latched as shown now (a second
  // of the screen's own timing aside).
  NSTimeInterval const ahead = date.timeIntervalSinceNow;
  return [[MWMWatchWorkoutSnapshot alloc] initWithSnapshot:_session->GetSnapshot(MonoNow() + ahead, ahead <= 1)];
}

- (MWMWatchOuting *)outing
{
  return [[MWMWatchOuting alloc] initWithOuting:wearable::RestRatio::GetOuting(*_session, MonoNow())];
}

- (NSArray<MWMWatchWorkoutEvent *> *)takeEvents
{
  NSMutableArray<MWMWatchWorkoutEvent *> * events = [NSMutableArray array];
  for (auto const & event : _session->TakeEvents())
    [events addObject:[[MWMWatchWorkoutEvent alloc] initWithEvent:event session:*_session]];
  return events;
}

- (NSInteger)sampleCount
{
  return static_cast<NSInteger>(_session->GetSamples().size());
}

- (NSArray<MWMWatchWorkoutSample *> *)samples
{
  NSMutableArray<MWMWatchWorkoutSample *> * samples = [NSMutableArray array];
  for (auto const & point : _session->GetSamples())
    [samples addObject:[[MWMWatchWorkoutSample alloc] initWithPoint:point]];
  return samples;
}

- (NSInteger)trackCount
{
  return static_cast<NSInteger>(_session->GetTrack().size());
}

- (NSArray<NSNumber *> *)stretchStarts
{
  NSMutableArray<NSNumber *> * starts = [NSMutableArray array];
  auto const & track = _session->GetTrack();
  for (size_t i = 0; i < track.size(); ++i)
    if (track[i].m_startsStretch)
      [starts addObject:@(i)];
  return starts;
}

- (NSArray<CLLocation *> *)trackFrom:(NSInteger)index
{
  // Kept positions were within 30 m (WorkoutRouteFilter): told as such to Health.
  double constexpr kKeptAccuracyMeters = 30;
  auto const & track = _session->GetTrack();
  NSMutableArray<CLLocation *> * locations = [NSMutableArray array];
  for (size_t i = static_cast<size_t>(std::max<NSInteger>(index, 0)); i < track.size(); ++i)
  {
    auto const & p = track[i];
    [locations addObject:[[CLLocation alloc] initWithCoordinate:CLLocationCoordinate2DMake(p.m_lat, p.m_lon)
                                                       altitude:p.m_altitude.value_or(0)
                                             horizontalAccuracy:kKeptAccuracyMeters
                                               verticalAccuracy:p.m_altitude ? kKeptAccuracyMeters : -1
                                                      timestamp:ToDate(_session->ToWallMs(p.m_seconds))]];
  }
  return locations;
}

- (NSDate *)startDate
{
  return ToDate(_session->GetHeader().m_wallStartMs);
}

- (NSDate *)endDate
{
  return ToDate(_session->GetSummary().m_wallEndMs);
}

- (double)pausedSeconds
{
  auto const summary = _session->GetSummary();
  return summary.m_totalSeconds - summary.m_movingSeconds;
}

- (nullable NSNumber *)ascent
{
  return ToNumber(_session->GetSummary().m_ascent);
}

- (nullable NSNumber *)descent
{
  return ToNumber(_session->GetSummary().m_descent);
}

- (nullable NSNumber *)averageHeartRate
{
  return ToNumber(_session->GetSummary().m_averageHeartRate);
}

- (nullable NSNumber *)maxHeartRate
{
  return ToNumber(_session->GetSummary().m_maxHeartRate);
}

- (NSArray<MWMWatchLap *> *)handLaps
{
  NSMutableArray<MWMWatchLap *> * laps = [NSMutableArray array];
  for (auto const & lap : _session->GetSummary().m_handLaps)
    [laps addObject:[[MWMWatchLap alloc] initWithLap:lap]];
  return laps;
}

@end
