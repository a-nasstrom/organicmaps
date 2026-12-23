#import "MWMWatchRouter.h"

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// Whether both lines under the large number show (wearable::screen::AccentMode); for the screenshots also whatever the
/// screen.
typedef NS_ENUM(NSInteger, MWMWatchAccentMode) {
  MWMWatchAccentModeByScreen,
  MWMWatchAccentModeAlways,
  MWMWatchAccentModeNever,
} NS_SWIFT_NAME(WatchAccentMode);

/// Whether the panel's numbers are of now (wearable::screen::OutingState).
typedef NS_ENUM(NSInteger, MWMWatchOutingState) {
  MWMWatchOutingStateCurrent,
  MWMWatchOutingStatePositionLost,
  MWMWatchOutingStatePaused,
  MWMWatchOutingStateAutoPaused,
} NS_SWIFT_NAME(WatchOutingState);

/// What is told for a while beside the panel (wearable::screen::Notice), the most important first.
typedef NS_ENUM(NSInteger, MWMWatchNotice) {
  MWMWatchNoticeNone,
  MWMWatchNoticeRouteNotRestored,
  MWMWatchNoticeRerouting,
  MWMWatchNoticePositionLost,
  MWMWatchNoticeWrongWay,
  MWMWatchNoticeOffRoute,
  MWMWatchNoticeRouteStart,
  MWMWatchNoticeStopReached,
  MWMWatchNoticeLap,
  MWMWatchNoticeDaylight,
  MWMWatchNoticePlaceAhead,
} NS_SWIFT_NAME(WatchNotice);

/// The route followed, the watch's or the phone's (wearable::screen::FollowedRoute); nil for what is not known.
NS_SWIFT_NAME(WatchFollowedRoute)
@interface MWMWatchFollowedRoute : NSObject
@property(nonatomic, nullable) NSNumber * metersToTurn;
/// The turn is the end of the way.
@property(nonatomic) BOOL isTurnFinish;
/// Near the turn, or just told (MWMWatchNavigationState.turnPanelDue).
@property(nonatomic) BOOL isTurnDue;
@property(nonatomic) BOOL isOffRoute;
@property(nonatomic) BOOL isWrongWay;
@property(nonatomic) BOOL isOnApproach;
@property(nonatomic, nullable) NSNumber * metersLeft;
@property(nonatomic, nullable) NSNumber * ascentLeft;
/// From now, with the rests.
@property(nonatomic, nullable) NSNumber * arrivalSeconds;
@property(nonatomic, nullable) NSNumber * completion;
@end

/// What the side panel is told of the outing (wearable::screen::SidePanelInput); nil for what is not known.
NS_SWIFT_NAME(WatchSidePanelInput)
@interface MWMWatchSidePanelInput : NSObject
@property(nonatomic) MWMWatchWorkoutKind kind;
/// In points.
@property(nonatomic) CGSize screenSize;
@property(nonatomic) BOOL isRound;
@property(nonatomic) MWMWatchAccentMode accentMode;
@property(nonatomic, nullable) NSNumber * heartRate;
@property(nonatomic, nullable) NSNumber * metersDone;
@property(nonatomic, nullable) NSNumber * ascent;
/// Meters per second, over the moving time.
@property(nonatomic, nullable) NSNumber * averageSpeed;
/// No position for a while, or a pause that may be the GPS's.
@property(nonatomic) BOOL isPositionLost;
@property(nonatomic) BOOL isPausedByUser;
@property(nonatomic) BOOL isAutoPaused;
/// Measured on this watch, YES unless told: not so along the phone's route alone.
@property(nonatomic) BOOL isRecording;
@property(nonatomic, nullable) MWMWatchFollowedRoute * route;
@end

/// The next turn in the panel.
NS_SWIFT_NAME(WatchPanelTurn)
@interface MWMWatchPanelTurn : NSObject
- (instancetype)initWithMeters:(double)meters
                    emphasised:(BOOL)isEmphasised
                 distanceShown:(BOOL)isDistanceShown NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
@property(nonatomic, readonly) double meters;
/// Near, or just told: drawn to be noticed.
@property(nonatomic, readonly) BOOL isEmphasised;
/// Not at the finish while the large number is the same distance: the sign alone.
@property(nonatomic, readonly) BOOL isDistanceShown;
@end

/// A number of the panel; without its value a dash.
NS_SWIFT_NAME(WatchPanelField)
@interface MWMWatchPanelField : NSObject
- (instancetype)init NS_UNAVAILABLE;
@property(nonatomic, readonly) MWMWatchMetric metric;
@property(nonatomic, readonly, nullable) NSNumber * value;
@end

/// The panel beside the map during an outing, from the top down: what it shows is the core's choice, one for both
/// watches (wearable::screen::SidePanel); the values in meters, m/s, seconds, beats per minute.
NS_SWIFT_NAME(WatchSidePanel)
@interface MWMWatchSidePanel : NSObject

- (instancetype)initWithInput:(MWMWatchSidePanelInput *)input NS_DESIGNATED_INITIALIZER NS_SWIFT_NAME(init(_:));
- (instancetype)init NS_UNAVAILABLE;

/// Not of now: its sign in the heart rate's place.
@property(nonatomic, readonly) MWMWatchOutingState state;
@property(nonatomic, readonly, nullable) NSNumber * heartRate;
@property(nonatomic, readonly, nullable) MWMWatchPanelTurn * turn;
/// The large number: never another one for want of its value.
@property(nonatomic, readonly) MWMWatchPanelField * mainField;
/// Paused: the large number stands still.
@property(nonatomic, readonly) BOOL isMainDimmed;
/// Under it, from the top down: two at most, their values always known.
@property(nonatomic, readonly) NSArray<MWMWatchPanelField *> * lines;
/// The distance left is to the route's start.
@property(nonatomic, readonly) BOOL isToStart;
/// Along the route, from 0 to 1; nil without a route.
@property(nonatomic, readonly, nullable) NSNumber * progress;
/// Of the screen's width.
@property(nonatomic, readonly) double share;

/// The speed's number in the units of the settings, without its unit (wearable::screen::GetSpeedText).
+ (NSString *)speedText:(double)metersPerSecond NS_SWIFT_NAME(text(speed:));
/// In the watch's time zone (wearable::screen::GetArrivalText).
+ (NSString *)arrivalText:(NSDate *)arrival is24Hours:(BOOL)is24Hours NS_SWIFT_NAME(text(arrival:is24Hours:));

/// The notice to tell of those that wait (numbers of MWMWatchNotice), with the panel's turn.
+ (MWMWatchNotice)noticeOfWaiting:(NSArray<NSNumber *> *)waiting
                             turn:(nullable MWMWatchPanelTurn *)turn NS_SWIFT_NAME(notice(waiting:turn:));

@end

NS_ASSUME_NONNULL_END
