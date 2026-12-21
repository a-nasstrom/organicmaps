#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// The mark at the position (wearable::GetPositionMark).
typedef struct NS_SWIFT_NAME(WatchPositionMark)
{
  /// Navigating while moving: the arrow of the way in place of the dot.
  bool isWayArrow;
  /// The arrow's way, or where the dot's triangle points, from the north; negative for the dot alone.
  double angle;
} MWMWatchPositionMark;

/// The user's position on the watch map, as in libs/wearable/position_mark.hpp: off navigation the dot and the small
/// triangle at its rim where the watch looks, navigating while moving the arrow where the user goes in place of the
/// dot, the mark dimmed when the position is lost. Moving and lost by the same stop and lost GPS as a workout's
/// (wearable::PositionTracker), fed the map's positions. Times are seconds of the system's uptime; angles in degrees
/// clockwise from the north, negative when not known. Main thread.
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

/// The mark for the moving and the navigation (started), with the way's course and the compass's heading, each
/// negative when not known: the arrow only navigating, moving and with a course.
+ (MWMWatchPositionMark)markWhenMoving:(BOOL)isMoving
                            navigating:(BOOL)isNavigating
                             wayCourse:(double)wayCourse
                               heading:(double)heading NS_SWIFT_NAME(mark(isMoving:isNavigating:wayCourse:heading:));

/// Where the user goes: along the route while on it, else the course.
+ (double)wayCourse:(double)course routeCourse:(double)routeCourse NS_SWIFT_NAME(wayCourse(_:routeCourse:));

/// The next turn in full, not only its small sign (wearable::screen::IsTurnPanelDue): shortly before it, or for a few
/// seconds after the voice told it. `secondsSinceTold` negative when it was not told.
+ (BOOL)isTurnPanelDue:(double)metersToTurn
               bicycle:(BOOL)bicycle
      secondsSinceTold:(double)secondsSinceTold NS_SWIFT_NAME(isTurnPanelDue(metersToTurn:bicycle:secondsSinceTold:));

/// How long a notice told once stays over the map (wearable::screen::kOnceNoticeSeconds).
@property(class, nonatomic, readonly) double onceNoticeSeconds;

/// Near the next turn, where the voice and the taps tell it: the dimmed screen is drawn each second
/// (wearable::screen::IsTurnNear).
+ (BOOL)isTurnNear:(double)metersToTurn NS_SWIFT_NAME(isTurnNear(_:));

/// A notice of passing may take the panel's place: the next turn is far, or none (a negative distance).
+ (BOOL)mayNoticeOverTurn:(double)metersToTurn NS_SWIFT_NAME(mayNoticeOverTurn(_:));

@end

NS_ASSUME_NONNULL_END
