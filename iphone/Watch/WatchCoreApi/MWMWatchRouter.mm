#import "MWMWatchRouter.h"

#import "MWMWatchMap+Core.h"

#include "wearable/route_builder.hpp"
#include "wearable/route_follower.hpp"

#include "geometry/mercator.hpp"

#include <memory>
#include <optional>
#include <vector>

namespace
{
using routing::RouterResultCode;
using routing::turns::CarDirection;
using routing::turns::PedestrianDirection;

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

routing::VehicleType ToVehicle(MWMWatchRouteType type)
{
  switch (type)
  {
  case MWMWatchRouteTypePedestrian: return routing::VehicleType::Pedestrian;
  case MWMWatchRouteTypeBicycle: return routing::VehicleType::Bicycle;
  case MWMWatchRouteTypeCar: return routing::VehicleType::Car;
  }
  return routing::VehicleType::Pedestrian;
}
}  // namespace

@implementation MWMWatchNavigationState

- (instancetype)initWithState:(wearable::RouteFollower::State const &)state
                offRouteCount:(NSInteger)offRouteCount
                   pedestrian:(BOOL)pedestrian
{
  self = [super init];
  if (self)
  {
    _onRoute = state.m_onRoute;
    _offRouteCount = offRouteCount;
    _finished = state.m_finished;
    _turn = pedestrian ? ToWatchTurn(state.m_pedestrianTurn) : ToWatchTurn(state.m_turn);
    _roundaboutExit = state.m_exitNum;
    _distanceToTurnMeters = state.m_distanceToTurnMeters;
    _nextStreet = @(state.m_nextStreet.c_str());
    _distanceToEndMeters = state.m_distanceToEndMeters;
    _timeToEndSeconds = state.m_timeToEndSeconds;
  }
  return self;
}

@end

@implementation MWMWatchRouter
{
  std::unique_ptr<wearable::RouteBuilder> _builder;
  std::optional<wearable::RouteFollower> _follower;
  MWMWatchRouteType _type;
}

- (instancetype)initWithMap:(MWMWatchMap *)map
{
  self = [super init];
  if (self)
    _builder = std::make_unique<wearable::RouteBuilder>(map.framework.GetDataSource());
  return self;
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
  std::shared_ptr<routing::Route> route;
  RouterResultCode const code = _builder->Build(ToVehicle(type), mercator::FromLatLon(start.latitude, start.longitude),
                                                mercator::FromLatLon(finish.latitude, finish.longitude), route);
  MWMWatchRouteResult const result = ToResult(code);
  if (result == MWMWatchRouteResultSuccess && route)
  {
    _follower.emplace(std::move(route));
    _type = type;
  }
  return result;
}

- (void)followTrackLatLons:(NSData *)latLons type:(MWMWatchRouteType)type
{
  // Average speeds on trails, meters per second.
  double constexpr kPedestrianSpeed = 1.2;
  double constexpr kBicycleSpeed = 4.2;
  double constexpr kCarSpeed = 13.9;
  auto const * floats = static_cast<float const *>(latLons.bytes);
  size_t const count = latLons.length / sizeof(float) / 2;
  std::vector<m2::PointD> points;
  points.reserve(count);
  for (size_t i = 0; i < count; ++i)
    points.push_back(mercator::FromLatLon(floats[2 * i], floats[2 * i + 1]));
  if (points.size() < 2)
    return;
  double const speed = type == MWMWatchRouteTypeCar     ? kCarSpeed
                     : type == MWMWatchRouteTypeBicycle ? kBicycleSpeed
                                                        : kPedestrianSpeed;
  _follower.emplace(wearable::MakeTrackRoute(points, speed));
  // Tracks have no turns but the finish, which uses the pedestrian kind.
  _type = MWMWatchRouteTypePedestrian;
}

- (void)cancel
{
  _builder->Cancel();
}

- (void)clearRoute
{
  _follower.reset();
}

- (NSData *)routeLatLons
{
  if (!_follower)
    return nil;
  auto const & points = _follower->GetRoute().GetPoly().GetPoints();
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

- (double)routeDistanceMeters
{
  return _follower ? _follower->GetRoute().GetTotalDistanceMeters() : 0;
}

- (double)routeTimeSeconds
{
  return _follower ? _follower->GetRoute().GetTotalTimeSec() : 0;
}

- (MWMWatchNavigationState *)updateWithLocation:(CLLocation *)location
{
  if (!_follower)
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
  auto const state = _follower->Update(info);
  return [[MWMWatchNavigationState alloc] initWithState:state
                                          offRouteCount:_follower->GetOffRouteCount()
                                             pedestrian:_type == MWMWatchRouteTypePedestrian];
}

@end
