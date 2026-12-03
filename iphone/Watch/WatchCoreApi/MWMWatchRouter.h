#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

@class MWMWatchMap;

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, MWMWatchRouteType) {
  MWMWatchRouteTypePedestrian,
  MWMWatchRouteTypeBicycle,
  MWMWatchRouteTypeCar,
} NS_SWIFT_NAME(WatchRouteType);

typedef NS_ENUM(NSInteger, MWMWatchRouteResult) {
  MWMWatchRouteResultSuccess,
  MWMWatchRouteResultCancelled,
  /// The start or the finish is outside the maps on the watch.
  MWMWatchRouteResultNeedMoreMaps,
  MWMWatchRouteResultStartNotFound,
  MWMWatchRouteResultEndNotFound,
  MWMWatchRouteResultRouteNotFound,
  MWMWatchRouteResultError,
} NS_SWIFT_NAME(WatchRouteResult);

/// Guidance at the last position.
NS_SWIFT_NAME(WatchNavigationState)
NS_SWIFT_SENDABLE
@interface MWMWatchNavigationState : NSObject
@property(nonatomic, readonly) BOOL onRoute;
/// Positions in a row that did not match the route; rebuild the route when it grows.
@property(nonatomic, readonly) NSInteger offRouteCount;
@property(nonatomic, readonly) BOOL finished;
/// A raw value of WatchTurn from the phone protocol.
@property(nonatomic, readonly) NSInteger turn;
@property(nonatomic, readonly) NSInteger roundaboutExit;
@property(nonatomic, readonly) double distanceToTurnMeters;
@property(nonatomic, readonly) NSString * nextStreet;
@property(nonatomic, readonly) double distanceToEndMeters;
@property(nonatomic, readonly) double timeToEndSeconds;
@end

/// Builds routes on the watch and guides along them, without the phone. Not thread safe: call it from
/// one serial queue, not the main one, as building takes up to seconds. It reads the maps of `map`,
/// which may draw on its own queue at the same time. Sendable to be passed to that queue.
NS_SWIFT_NAME(WatchRouter)
NS_SWIFT_SENDABLE
@interface MWMWatchRouter : NSObject

- (instancetype)initWithMap:(MWMWatchMap *)map NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

/// Country maps to route over, from -[MWMWatchMap countryMapIds].
- (void)setCountries:(NSArray<NSString *> *)countries;

/// Builds a route and keeps it for guidance.
- (MWMWatchRouteResult)buildRouteFrom:(CLLocationCoordinate2D)start
                                   to:(CLLocationCoordinate2D)finish
                                 type:(MWMWatchRouteType)type;
/// Keeps a route along the track for guidance, timed at the speed of the route type.
- (void)followTrackLatLons:(NSData *)latLons type:(MWMWatchRouteType)type;
/// Stops a build running on the router's queue; may be called from any thread.
- (void)cancel;
- (void)clearRoute;

/// The kept route as interleaved latitude and longitude 32-bit floats, nil without a route.
@property(nonatomic, readonly, nullable) NSData * routeLatLons;
@property(nonatomic, readonly) double routeDistanceMeters;
@property(nonatomic, readonly) double routeTimeSeconds;

/// Moves along the kept route; nil without a route.
- (nullable MWMWatchNavigationState *)updateWithLocation:(CLLocation *)location;

@end

NS_ASSUME_NONNULL_END
