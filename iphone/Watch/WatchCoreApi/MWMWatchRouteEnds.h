#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// What is chosen from the route's overview (wearable::RouteEnd).
typedef NS_ENUM(NSInteger, MWMWatchRouteEnd) {
  MWMWatchRouteEndStart,
  MWMWatchRouteEndFinish,
  /// One more place after the finish, which becomes the last stop.
  MWMWatchRouteEndNext,
  /// Of a round trip to look for: where it starts and what it goes towards.
  MWMWatchRouteEndLoopStart,
  MWMWatchRouteEndLoopTowards,
} NS_SWIFT_NAME(WatchRouteEnd);

/// Where from (wearable::EndChoice).
typedef NS_ENUM(NSInteger, MWMWatchEndChoice) {
  MWMWatchEndChoiceMyLocation,
  /// For the start the first stop, for the others the start chosen.
  MWMWatchEndChoiceOtherEnd,
  MWMWatchEndChoiceOnMap,
  MWMWatchEndChoiceSearch,
  MWMWatchEndChoiceMarks,
} NS_SWIFT_NAME(WatchEndChoice);

/// A point of a route; its name may be empty.
NS_SWIFT_NAME(WatchRoutePoint)
@interface MWMWatchRoutePoint : NSObject
@property(nonatomic, readonly) CLLocationCoordinate2D coordinate;
@property(nonatomic, readonly) NSString * name;
- (instancetype)initWithName:(NSString *)name coordinate:(CLLocationCoordinate2D)coordinate;
- (instancetype)init NS_UNAVAILABLE;
@end

NS_SWIFT_NAME(WatchEndRow)
@interface MWMWatchEndRow : NSObject
@property(nonatomic, readonly) MWMWatchEndChoice choice;
/// It is so now: the choice changes nothing.
@property(nonatomic, readonly, getter=isInUse) BOOL inUse;
/// Of the other end, with its letter on the map.
@property(nonatomic, readonly) NSString * name;
@property(nonatomic, readonly) NSString * letter;
- (instancetype)init NS_UNAVAILABLE;
@end

/// A planned route of points and the choice of its ends (wearable::RoutePoints, GetEndRows, SetRouteEnd).
NS_SWIFT_NAME(WatchRoutePoints)
@interface MWMWatchRoutePoints : NSObject
/// Nil: at the user.
@property(nonatomic, readonly, nullable) MWMWatchRoutePoint * start;
@property(nonatomic, readonly) NSArray<MWMWatchRoutePoint *> * stops;
/// Nil: still to be chosen.
@property(nonatomic, readonly, nullable) MWMWatchRoutePoint * finish;
- (instancetype)initWithStart:(nullable MWMWatchRoutePoint *)start
                        stops:(NSArray<MWMWatchRoutePoint *> *)stops
                       finish:(nullable MWMWatchRoutePoint *)finish;
- (instancetype)init NS_UNAVAILABLE;

/// The user: where they are, if known; canLocate: whether a position is to come at all.
- (NSArray<MWMWatchEndRow *> *)rowsOfEnd:(MWMWatchRouteEnd)end
                                    user:(nullable MWMWatchRoutePoint *)user
                               canLocate:(BOOL)canLocate NS_SWIFT_NAME(rows(of:user:canLocate:));
/// Picked: on the map, by the search or of the marks.
- (MWMWatchRoutePoints *)settingEnd:(MWMWatchRouteEnd)end
                                 to:(MWMWatchEndChoice)choice
                             picked:(nullable MWMWatchRoutePoint *)picked
                               user:(nullable MWMWatchRoutePoint *)user NS_SWIFT_NAME(setting(_:to:picked:user:));

/// The other way round; nil when there is nothing to turn round.
- (nullable MWMWatchRoutePoints *)reversedForUser:(nullable MWMWatchRoutePoint *)user NS_SWIFT_NAME(reversed(user:));

/// So near to each other that there is no way between them.
+ (BOOL)isSamePlace:(CLLocationCoordinate2D)a as:(CLLocationCoordinate2D)b NS_SWIFT_NAME(isSamePlace(_:_:));
@end

NS_ASSUME_NONNULL_END
