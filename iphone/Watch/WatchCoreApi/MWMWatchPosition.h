#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// The user's position on the watch map, as in libs/wearable/position_mark.hpp: always the dot, the compass's beam,
/// and navigating the small arrow at the dot's rim where the user goes, only while moving. Speeds in meters per second,
/// angles in degrees clockwise from the north, negative when not known.
NS_SWIFT_NAME(WatchPosition)
@interface MWMWatchPosition : NSObject

/// Whether the user moves now, with a hysteresis: the arrow of the way does not blink at stops.
+ (BOOL)isMovingAtSpeed:(double)speed wasMoving:(BOOL)wasMoving NS_SWIFT_NAME(isMoving(speed:wasMoving:));

/// Whether the small arrow of the way shows at the dot: only navigating and moving.
+ (BOOL)showsWayArrowWhenMoving:(BOOL)isMoving
                     navigating:(BOOL)isNavigating NS_SWIFT_NAME(showsWayArrow(isMoving:isNavigating:));

/// Without a new position for this long the user has stopped: the GPS tells nothing within its distance filter.
+ (NSTimeInterval)stoppedAfterSecondsWithDistanceFilter:(double)meters
    NS_SWIFT_NAME(stoppedAfterSeconds(distanceFilter:));

/// Where the user goes: along the route while on it, else the course.
+ (double)wayCourse:(double)course routeCourse:(double)routeCourse NS_SWIFT_NAME(wayCourse(_:routeCourse:));

@end

NS_ASSUME_NONNULL_END
