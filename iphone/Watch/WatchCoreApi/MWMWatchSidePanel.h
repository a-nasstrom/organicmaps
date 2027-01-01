#import "MWMWatchPosition.h"
#import "MWMWatchRouter.h"

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// Whether the panel is beside the map (wearable::screen::PanelShow).
typedef NS_ENUM(NSInteger, MWMWatchPanelShow) {
  MWMWatchPanelShowHidden,
  MWMWatchPanelShowWhole,
  /// The minimal one, whatever the user's setting.
  MWMWatchPanelShowMark,
} NS_SWIFT_NAME(WatchPanelShow);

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
  MWMWatchNoticePointReached,
  MWMWatchNoticeOnTrail,
  MWMWatchNoticeLap,
  MWMWatchNoticeMark,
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
/// How far it is, from the first position off it (MWMWatchNavigationState.metersToRoute).
@property(nonatomic, nullable) NSNumber * metersToRoute;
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
@property(nonatomic) BOOL isRound;
@property(nonatomic, nullable) NSNumber * heartRate;
/// What the zones count from.
@property(nonatomic, nullable) NSNumber * maxHeartRate;
@property(nonatomic, nullable) NSNumber * metersDone;
@property(nonatomic, nullable) NSNumber * ascent;
/// Meters per second, over the moving time.
@property(nonatomic, nullable) NSNumber * averageSpeed;
/// No position for a while (MWMWatchWorkoutSnapshot.positionLost).
@property(nonatomic) BOOL isPositionLost;
/// A pause that may be the GPS's (MWMWatchWorkout.pauseProvisional).
@property(nonatomic) BOOL isPauseProvisional;
/// A recovered route waits for the first position.
@property(nonatomic) BOOL isWaitingToResume;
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

/// Not of now: its sign in the heart rate's place, and the large number dimmed.
@property(nonatomic, readonly) MWMWatchOutingState state;
@property(nonatomic, readonly, nullable) NSNumber * heartRate;
/// For its sign's color, 1 to 5, 0 below the first zone; nil with no maximum known.
@property(nonatomic, readonly, nullable) NSNumber * heartZone;
/// WatchNotice.positionLost waits to be told; not for a pause that may be the GPS's.
@property(nonatomic, readonly) BOOL isPositionLostTold;
@property(nonatomic, readonly, nullable) MWMWatchPanelTurn * turn;
/// Off the route, in the turn's place: the sign of it with the distance back.
@property(nonatomic, readonly, nullable) NSNumber * metersToRoute;
/// The large number: never another one for want of its value.
@property(nonatomic, readonly) MWMWatchPanelField * mainField;
/// Under it, from the top down: two at most, their values always known.
@property(nonatomic, readonly) NSArray<MWMWatchPanelField *> * lines;
/// The distance left is to the route's start.
@property(nonatomic, readonly) BOOL isToStart;
/// Along the route, from 0 to 1; nil without a route.
@property(nonatomic, readonly, nullable) NSNumber * progress;
/// Of the screen's width.
@property(nonatomic, readonly) double share;

/// One rule for both watches (wearable::screen::GetPanelShow). `hasCard`: a card lies over the map where the
/// panel is.
+ (MWMWatchPanelShow)showInPhase:(MWMWatchOutingPhase)phase
                  startingAtOnce:(BOOL)isStartingAtOnce
                       recording:(BOOL)isRecording
                    phoneGuiding:(BOOL)isPhoneGuiding
                         hasCard:(BOOL)hasCard
    NS_SWIFT_NAME(show(phase:isStartingAtOnce:isRecording:isPhoneGuiding:hasCard:));

/// The speed's number in the units of the settings, without its unit (wearable::screen::GetSpeedText).
+ (NSString *)speedText:(double)metersPerSecond NS_SWIFT_NAME(text(speed:));
/// A climb with its unit after a space, whole meters or feet (wearable::screen::GetHeightText), as on Wear OS.
+ (NSString *)climbText:(double)meters NS_SWIFT_NAME(text(climb:));
/// The sign at its number in a language from right to left too (wearable::screen::KeepSign).
+ (NSString *)signedText:(NSString *)text NS_SWIFT_NAME(text(signed:));
/// In the watch's time zone (wearable::screen::GetArrivalText).
+ (NSString *)arrivalText:(NSDate *)arrival is24Hours:(BOOL)is24Hours NS_SWIFT_NAME(text(arrival:is24Hours:));

/// The notice to tell of those that wait (numbers of MWMWatchNotice), with the panel's turn; `isStopAsked`: the card
/// asks whether to skip a stop.
+ (MWMWatchNotice)noticeOfWaiting:(NSArray<NSNumber *> *)waiting
                             turn:(nullable MWMWatchPanelTurn *)turn
                        stopAsked:(BOOL)isStopAsked NS_SWIFT_NAME(notice(waiting:turn:isStopAsked:));

@end

/// The notice of a mark dropped, until it was told (wearable::WorkoutSession::GetMarkToTell): MWMWatchNoticeMark waits
/// with it, and what matters more only puts it off.
@interface MWMWatchWorkout (Notices)
/// The mark's number; nil when there is none to tell.
@property(nonatomic, readonly, nullable) NSNumber * markToTell;
/// The number of the mark that waits for a position: the notice of the mark says so, and the one of the lost position
/// while there is such a mark.
@property(nonatomic, readonly, nullable) NSNumber * waitingMark;
/// What the screen tells now, each time it changes and after a press: the seconds after which to say it again, when
/// the mark it tells is told; nil when it tells none.
- (nullable NSNumber *)onNotice:(MWMWatchNotice)notice NS_SWIFT_NAME(onNotice(_:));
@end

/// How much of the panel there is, the user's setting (wearable::screen::PanelForm).
typedef NS_ENUM(NSInteger, MWMWatchPanelForm) {
  MWMWatchPanelFormUsual,
  MWMWatchPanelFormMinimal,
} NS_SWIFT_NAME(WatchPanelForm);

/// What the minimal panel's color and sign tell (wearable::screen::MinimalState).
typedef NS_ENUM(NSInteger, MWMWatchMinimalState) {
  MWMWatchMinimalStateUsual,
  MWMWatchMinimalStateRerouting,
  MWMWatchMinimalStatePositionLost,
  /// Against the route: the sign to turn around.
  MWMWatchMinimalStateWrongWay,
  MWMWatchMinimalStateOffRoute,
  /// By the user, or by itself, ending as the user moves.
  MWMWatchMinimalStatePaused,
  MWMWatchMinimalStateAutoPaused,
} NS_SWIFT_NAME(WatchMinimalState);

/// The small mark over the map in the panel's place (wearable::screen::MinimalPanel): one number, or the turn as it
/// comes near. The notices stay the usual panel's: ask them with the turn of MWMWatchSidePanel.
NS_SWIFT_NAME(WatchMinimalPanel)
@interface MWMWatchMinimalPanel : NSObject

/// `isRerouting`: MWMWatchNoticeRerouting waits to be told.
- (instancetype)initWithInput:(MWMWatchSidePanelInput *)input
                    rerouting:(BOOL)isRerouting NS_DESIGNATED_INITIALIZER NS_SWIFT_NAME(init(_:isRerouting:));
- (instancetype)init NS_UNAVAILABLE;

@property(nonatomic, readonly) MWMWatchMinimalState state;
/// The state's sign in place of the number and the turn; else it is over the number, or beside the turn.
@property(nonatomic, readonly) BOOL isSignAlone;
/// Off the route, in the number's place under the state's sign: how far it is; nil when not known.
@property(nonatomic, readonly, nullable) NSNumber * metersToRoute;
@property(nonatomic, readonly) MWMWatchPanelField * mainField;
/// In the number's place while it is there.
@property(nonatomic, readonly, nullable) MWMWatchPanelTurn * turn;
/// Along the route, from 0 to 1, for the rim; nil without a route.
@property(nonatomic, readonly, nullable) NSNumber * progress;
/// Of the screen's width, taken from the map: none.
@property(nonatomic, readonly) double share;

/// Of the number, the sign and the rim, 0xAARRGGBB; 0 in the usual state, when each has its own
/// (wearable::screen::GetMinimalColor).
+ (uint32_t)colorOfState:(MWMWatchMinimalState)state inView:(MWMWatchView)view NS_SWIFT_NAME(color(_:in:));

@end

NS_ASSUME_NONNULL_END
