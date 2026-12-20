#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// The user's position on the watch map, as in libs/wearable/position_mark.hpp: off navigation the dot and the
/// compass's beam, navigating while moving the arrow where the user goes in place of the dot, the dot dimmed when the
/// position is lost. Moving and lost by the same stop and lost GPS as a workout's (wearable::PositionTracker), fed the
/// map's positions. Times are seconds of the system's uptime; angles in degrees clockwise from the north, negative when
/// not known. Main thread.
NS_SWIFT_NAME(WatchPosition)
@interface MWMWatchPosition : NSObject

- (instancetype)initWithBicycle:(BOOL)bicycle NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

/// By bicycle the stop is faster than on foot.
- (void)setBicycle:(BOOL)bicycle;
/// The power plan's distance filter, and whether the precise GPS rests (none of its positions is passed on).
- (void)setDistanceFilter:(double)meters resting:(BOOL)resting NS_SWIFT_NAME(setPlan(distanceFilter:resting:));
/// The motion coprocessor: still, or walking, running, riding or driving; nil once its updates stop.
- (void)setMotionStill:(nullable NSNumber *)isStill NS_SWIFT_NAME(setMotion(still:));
- (void)addLocation:(CLLocation *)location NS_SWIFT_NAME(add(_:));
/// The time goes on without a position: a stop by the silence when due.
- (void)tick;
@property(nonatomic, readonly) BOOL isMoving;
@property(nonatomic, readonly) BOOL isLost;
/// When isMoving or isLost change next without a position; nil when nothing changes.
@property(nonatomic, readonly, nullable) NSDate * nextChange;

/// Whether the arrow of the way shows in place of the dot: only navigating and moving.
+ (BOOL)showsWayArrowWhenMoving:(BOOL)isMoving
                     navigating:(BOOL)isNavigating NS_SWIFT_NAME(showsWayArrow(isMoving:isNavigating:));

/// Where the user goes: along the route while on it, else the course.
+ (double)wayCourse:(double)course routeCourse:(double)routeCourse NS_SWIFT_NAME(wayCourse(_:routeCourse:));

@end

NS_ASSUME_NONNULL_END
