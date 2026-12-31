#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

#import "MWMWatchRouter.h"

NS_ASSUME_NONNULL_BEGIN

/// What to draw at the position, in points: the dot, then the arrow over it, each with the edge outside its fill
/// (wearable::PositionMark).
typedef struct NS_SWIFT_NAME(WatchPositionMark)
{
  /// 0 for no dot.
  double dotRadius;
  /// 0 for no arrow.
  double arrowSize;
  /// From the position to the arrow's middle, along its angle.
  double arrowOffset;
  /// Where the arrow points, from the north; negative without one.
  double angle;
  double edge;
  /// The circle of the accuracy, 0 for none: always with the dot, with the arrow only of a poor one.
  double accuracyMeters;
} MWMWatchPositionMark;

/// The main menu's entries (wearable::screen::MenuEntry), in the core's order.
typedef NS_ENUM(NSInteger, MWMWatchMenuEntry) {
  MWMWatchMenuEntryStop,
  MWMWatchMenuEntryPhoneRoute,
  MWMWatchMenuEntryGoOnWithWatch,
  MWMWatchMenuEntryStopPhone,
  MWMWatchMenuEntryClearDirection,
  MWMWatchMenuEntrySkipStop,
  MWMWatchMenuEntryStartGroup,
  MWMWatchMenuEntryRecord,
  MWMWatchMenuEntryRoundTrip,
  MWMWatchMenuEntryPlaceGroup,
  MWMWatchMenuEntrySearch,
  MWMWatchMenuEntryPickPoint,
  MWMWatchMenuEntryBookmarks,
  MWMWatchMenuEntryTrails,
  MWMWatchMenuEntryMoreGroup,
  MWMWatchMenuEntryHistory,
  MWMWatchMenuEntryMaps,
  MWMWatchMenuEntryLayers,
  MWMWatchMenuEntryShareLocation,
  MWMWatchMenuEntrySettings,
} NS_SWIFT_NAME(WatchMenuEntry);

/// What goes on on the map (wearable::screen::OutingPhase).
typedef NS_ENUM(NSInteger, MWMWatchOutingPhase) {
  MWMWatchOutingPhaseIdle,
  MWMWatchOutingPhaseBuilding,
  MWMWatchOutingPhasePreview,
  MWMWatchOutingPhaseNavigating,
} NS_SWIFT_NAME(WatchOutingPhase);

/// The actions with a place (wearable::screen::PlaceAction), in the core's order.
typedef NS_ENUM(NSInteger, MWMWatchPlaceAction) {
  MWMWatchPlaceActionRouteTo,
  MWMWatchPlaceActionRouteFrom,
  MWMWatchPlaceActionAddStop,
  MWMWatchPlaceActionAddDestination,
  MWMWatchPlaceActionRemovePoint,
  MWMWatchPlaceActionDirection,
  MWMWatchPlaceActionClearDirection,
  MWMWatchPlaceActionAddToMarks,
  MWMWatchPlaceActionRemoveFromMarks,
  MWMWatchPlaceActionByPoints,
} NS_SWIFT_NAME(WatchPlaceAction);

/// The taps on the wrist by what they tell, the most important first (wearable::screen::TapRank).
typedef NS_ENUM(NSInteger, MWMWatchTapRank) {
  MWMWatchTapRankTurn,
  MWMWatchTapRankRoute,
  MWMWatchTapRankOther,
} NS_SWIFT_NAME(WatchTapRank);

/// The settings' rows with their groups' headers (wearable::screen::SettingsRow).
typedef NS_ENUM(NSInteger, MWMWatchSettingsRow) {
  MWMWatchSettingsRowOutingScreenGroup,
  MWMWatchSettingsRowPanel,
  MWMWatchSettingsRowCompass,
  MWMWatchSettingsRowZoomButtons,
  MWMWatchSettingsRowAppearance,
  MWMWatchSettingsRowStartCountdown,
  MWMWatchSettingsRowMapGroup,
  MWMWatchSettingsRowAutoZoom,
  MWMWatchSettingsRowLargeLabels,
  MWMWatchSettingsRowBookmarkNames,
  MWMWatchSettingsRowOutingGroup,
  MWMWatchSettingsRowAutoPause,
  MWMWatchSettingsRowLaps,
  MWMWatchSettingsRowStopConfirmation,
  MWMWatchSettingsRowTurnTaps,
  MWMWatchSettingsRowVoice,
  MWMWatchSettingsRowGpsAccuracy,
  MWMWatchSettingsRowMaxHeartRate,
  MWMWatchSettingsRowRoutingOptions,
  MWMWatchSettingsRowBackLeads,
  MWMWatchSettingsRowSystemGroup,
  MWMWatchSettingsRowUnits,
  MWMWatchSettingsRowMobileData,
  MWMWatchSettingsRowHealthConnect,
  MWMWatchSettingsRowVersion,
} NS_SWIFT_NAME(WatchSettingsRow);

/// The controls as small cards (wearable::screen::Card).
typedef NS_ENUM(NSInteger, MWMWatchCard) {
  MWMWatchCardPause,
  MWMWatchCardContinue,
  MWMWatchCardMark,
  MWMWatchCardBack,
  MWMWatchCardStop,
  MWMWatchCardLap,
} NS_SWIFT_NAME(WatchCard);

NS_SWIFT_NAME(WatchCardItem)
@interface MWMWatchCardItem : NSObject
- (instancetype)initWithCard:(MWMWatchCard)card enabled:(BOOL)isEnabled NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
@property(nonatomic, readonly) MWMWatchCard card;
/// Shown pale and not pressed when not.
@property(nonatomic, readonly) BOOL isEnabled;
@end

/// The pages behind the map while a workout runs (wearable::screen::Page).
typedef NS_ENUM(NSInteger, MWMWatchPage) {
  MWMWatchPageControls,
  MWMWatchPageFields,
  MWMWatchPageAhead,
  MWMWatchPageMoreFields,
  MWMWatchPageElevation,
  MWMWatchPageHeartRate,
} NS_SWIFT_NAME(WatchPage);

/// What both watch apps list and in which order, from the core once (wearable/screen_lists.hpp): numbers of the enums
/// above.
NS_SWIFT_NAME(WatchLists)
@interface MWMWatchLists : NSObject

+ (NSArray<NSNumber *> *)menuWhenActive:(BOOL)isActive
                          hasPhoneRoute:(BOOL)hasPhoneRoute
                         isPhoneGuiding:(BOOL)isPhoneGuiding
                            isRecording:(BOOL)isRecording
                            hasPosition:(BOOL)hasPosition
                           hasDirection:(BOOL)hasDirection
    NS_SWIFT_NAME(menu(isActive:hasPhoneRoute:isPhoneGuiding:isRecording:hasPosition:hasDirection:));
/// The entries wanted during an outing, rows after its cards.
+ (NSArray<NSNumber *> *)outingMenuWhenPhoneGuiding:(BOOL)isPhoneGuiding
                                        hasPosition:(BOOL)hasPosition
                                       hasDirection:(BOOL)hasDirection
                                        canSkipStop:(BOOL)canSkipStop
    NS_SWIFT_NAME(outingMenu(isPhoneGuiding:hasPosition:hasDirection:canSkipStop:));
/// What can be done with the place chosen on the map, each at once (wearable::screen::GetPlaceActions). The wanted end:
/// of MWMWatchRouteEnd, while the place is to be it.
+ (NSArray<NSNumber *> *)placeActionsInPhase:(MWMWatchOutingPhase)phase
                                   recording:(BOOL)isRecording
                                  alongTrack:(BOOL)isAlongTrack
                                   wantedEnd:(nullable NSNumber *)wantedEnd
                                  routePoint:(BOOL)isRoutePoint
                             directionTarget:(BOOL)isDirectionTarget
                                  phoneRoute:(BOOL)hasPhoneRoute
                                      marked:(BOOL)isMarked
                                    byPoints:(BOOL)canGoByPoints
                                      onPage:(BOOL)isOnPage
    NS_SWIFT_NAME(placeActions(phase:isRecording:isAlongTrack:wantedEnd:isRoutePoint:isDirectionTarget:hasPhoneRoute:isMarked:canGoByPoints:isOnPage:));
/// Where a new stop goes among those of a planned route (wearable::GetStopIndex).
+ (NSInteger)indexOfStop:(CLLocation *)stop
                   among:(NSArray<CLLocation *> *)stops
                    from:(CLLocation *)start
                      to:(CLLocation *)finish NS_SWIFT_NAME(index(ofStop:among:from:to:));
/// wearable::GetStopLetter.
+ (NSString *)letterOfStop:(NSUInteger)index
               startMarked:(BOOL)isStartMarked NS_SWIFT_NAME(letter(ofStop:isStartMarked:));
+ (NSArray<NSNumber *> *)settings;
/// Of the workout, nil before there is one: Back is enabled when `backChoices(for:)` offers something by the setting.
+ (NSArray<MWMWatchCardItem *> *)cardsOfWorkout:(nullable MWMWatchWorkout *)workout
                                    backSetting:(MWMWatchBackSetting)backSetting
                                     countsLaps:(BOOL)countsLaps NS_SWIFT_NAME(cards(of:backSetting:countsLaps:));
/// `heights` and `heartRates` are how many samples of the workout have them.
+ (NSArray<NSNumber *> *)pagesWithAhead:(BOOL)hasAhead
                             moreFields:(BOOL)hasMoreFields
                           routeHeights:(BOOL)hasRouteHeights
                                heights:(NSUInteger)heights
                             heartRates:(NSUInteger)heartRates
                               controls:(BOOL)hasControls
    NS_SWIFT_NAME(pages(hasAhead:hasMoreFields:hasRouteHeights:heights:heartRates:hasControls:));
/// What tells a round trip apart in its list: the name of its stop nearest the middle of its way; empty for none.
+ (NSString *)loopPlace:(NSArray<NSString *> *)stopNames NS_SWIFT_NAME(loopPlace(_:));
/// The lengths of a round trip to choose from, kilometers or miles.
+ (NSArray<NSNumber *> *)loopLengthsByBicycle:(BOOL)isBicycle NS_SWIFT_NAME(loopLengths(isBicycle:));
/// The one of them nearest this length.
+ (NSInteger)loopLengthByBicycle:(BOOL)isBicycle
                         nearest:(NSInteger)length NS_SWIFT_NAME(loopLength(isBicycle:nearest:));
/// The maximum heart rates to choose from, 0 first for the one by the age.
+ (NSArray<NSNumber *> *)maxHeartRates;

@end

/// How the app looks (wearable::View): the map, the route, the position and the interface.
typedef NS_ENUM(NSInteger, MWMWatchView) {
  MWMWatchViewLight,
  MWMWatchViewDark,
  MWMWatchViewNeonBlue,
  MWMWatchViewRoadster,
} NS_SWIFT_NAME(WatchView);

/// The appearance setting (wearable::Appearance).
typedef NS_ENUM(NSInteger, MWMWatchAppearance) {
  MWMWatchAppearanceAuto,
  MWMWatchAppearanceLight,
  MWMWatchAppearanceDark,
  MWMWatchAppearanceNeonBlue,
  MWMWatchAppearanceRoadster,
} NS_SWIFT_NAME(WatchAppearance);

/// The view now and in how many seconds to ask again, 0 for never.
typedef struct
{
  MWMWatchView view;
  NSTimeInterval secondsToNext;
} MWMWatchCurrentView NS_SWIFT_NAME(WatchCurrentView);

/// The colors of a view by what they tell, not by the widget they are in, as 0xAARRGGBB (wearable/look.hpp tells more
/// of each).
NS_SWIFT_NAME(WatchLook)
@interface MWMWatchLook : NSObject

- (instancetype)initWithView:(MWMWatchView)view NS_DESIGNATED_INITIALIZER NS_SWIFT_NAME(init(_:));
- (instancetype)init NS_UNAVAILABLE;

@property(nonatomic, readonly) uint32_t panel;
@property(nonatomic, readonly) uint32_t panelEdge;
@property(nonatomic, readonly) uint32_t cardSurface;
@property(nonatomic, readonly) uint32_t primaryText;
@property(nonatomic, readonly) uint32_t secondaryText;
@property(nonatomic, readonly) uint32_t accent;
@property(nonatomic, readonly) uint32_t action;
@property(nonatomic, readonly) uint32_t good;
@property(nonatomic, readonly) uint32_t danger;
@property(nonatomic, readonly) uint32_t pause;
@property(nonatomic, readonly) uint32_t heart;
@property(nonatomic, readonly) uint32_t fillText;
@property(nonatomic, readonly) uint32_t turnArrow;
@property(nonatomic, readonly) uint32_t turnSurface;
@property(nonatomic, readonly) uint32_t noticeText;
@property(nonatomic, readonly) uint32_t noticeSurface;
@property(nonatomic, readonly) uint32_t goodSurface;
@property(nonatomic, readonly) uint32_t warningSurface;
@property(nonatomic, readonly) uint32_t dangerSurface;
@property(nonatomic, readonly) uint32_t waterSurface;
@property(nonatomic, readonly) uint32_t capsule;
@property(nonatomic, readonly) uint32_t capsuleText;
@property(nonatomic, readonly) uint32_t badge;
@property(nonatomic, readonly) uint32_t badgeSymbol;
@property(nonatomic, readonly) uint32_t route;
@property(nonatomic, readonly) uint32_t routeOutline;
@property(nonatomic, readonly) uint32_t approach;
@property(nonatomic, readonly) uint32_t chevron;
@property(nonatomic, readonly) uint32_t position;
@property(nonatomic, readonly) uint32_t positionRim;
@property(nonatomic, readonly) uint32_t stop;
@property(nonatomic, readonly) uint32_t stopLetter;
@property(nonatomic, readonly) uint32_t start;
@property(nonatomic, readonly) uint32_t progressDone;
@property(nonatomic, readonly) uint32_t otherWay;
@property(nonatomic, readonly) uint32_t otherWayOutline;

@end

/// Whether the user moves and the position is lost, by the same stop and lost GPS as a workout's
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

/// A notice of passing (a place ahead, the sunset) may be told now (wearable::screen::MayTellPassing): `metersToTurn`
/// is negative without a turn.
+ (BOOL)mayTellPassingWithMetersToTurn:(double)metersToTurn
                               bicycle:(BOOL)bicycle
                        isTurnPanelDue:(BOOL)isTurnPanelDue
                              isTapped:(BOOL)isTapped
                         isNoticeShown:(BOOL)isNoticeShown
                           isRouteLost:(BOOL)isRouteLost
    NS_SWIFT_NAME(mayTellPassing(metersToTurn:bicycle:isTurnPanelDue:isTapped:isNoticeShown:isRouteLost:));

/// Seconds a tap waits for the one that plays (wearable::screen::GetTapDelay).
+ (double)tapDelayForAsked:(MWMWatchTapRank)asked
                   playing:(MWMWatchTapRank)playing
               secondsLeft:(double)secondsLeft NS_SWIFT_NAME(tapDelay(asked:playing:secondsLeft:));

/// A tap or a long tap on the map may open a card: not during an outing (wearable::screen::MayMapTapOpenCard).
+ (BOOL)mayMapTapOpenCardOnOuting:(BOOL)isOnOuting NS_SWIFT_NAME(mayMapTapOpenCard(isOnOuting:));

@end

/// What a glide of the map or of the position's mark shows at a moment (wearable::GlidePicture).
typedef struct NS_SWIFT_NAME(WatchGlidePicture)
{
  /// The map, as -pointAtCoordinate: takes it.
  CLLocationCoordinate2D center;
  double zoom;
  double heading;
  CGPoint centerOffsetPx;
  double tilt;
  /// As drawn and where it glides to, invalid without a position.
  CLLocationCoordinate2D position;
  CLLocationCoordinate2D latestPosition;
  MWMWatchPositionMark mark;
  BOOL isDimmed;
} MWMWatchGlidePicture;

/// What a glide goes by until any news (wearable::GlideAim).
typedef struct NS_SWIFT_NAME(WatchGlideAim)
{
  BOOL isOuting;
  BOOL isHeadingUp;
  BOOL isFollowing;
  BOOL isMapTurned;
  double mapHeading;
  /// As -wayCourseOnRoute: takes it.
  double routeCourse;
  MWMWatchView view;
} MWMWatchGlideAim;

/// In pixels; `tileSize` is MWMWatchMap.tileSizePx.
typedef struct NS_SWIFT_NAME(WatchGlideScreen)
{
  CGSize size;
  double pxPerPoint;
  double tileSize;
} MWMWatchGlideScreen;

@class MWMWatchHeading;

/// Which mark is at the position and its glide to the latest one, as on Wear OS (wearable::PositionMarker): on an
/// outing the arrow where the user goes, moving or standing; without one the dot and the arrow's tip where the watch
/// looks, which grows into the arrow as an outing begins.
NS_SWIFT_NAME(WatchPositionMarker)
@interface MWMWatchPositionMarker : NSObject

/// The way's course, the compass's heading and the last way known at all, each negative when not known; on a map turned
/// with the user the arrow looks up.
- (void)aimOnOuting:(BOOL)isOuting
          wayCourse:(double)wayCourse
               look:(double)look
            lastWay:(double)lastWay
          mapTurned:(BOOL)isMapTurned NS_SWIFT_NAME(aim(isOuting:wayCourse:look:lastWay:isMapTurned:));
/// The latest fix's accuracy, also of one nothing else takes (WatchPowerPlan.followsAccuracy); whether the circle
/// changed.
- (BOOL)setAccuracyOfLocation:(CLLocation *)location NS_SWIFT_NAME(setAccuracy(of:));
/// The radius the circle is drawn with on the screen (wearable::GetAccuracyRadius).
+ (double)accuracyRadius:(double)radius screen:(CGSize)size NS_SWIFT_NAME(accuracyRadius(_:screen:));
/// One step of the glide; infinite seconds: at once.
- (void)step:(double)seconds NS_SWIFT_NAME(step(seconds:));
/// The latest mark is shown.
@property(nonatomic, readonly) BOOL isSettled;
- (MWMWatchPositionMark)markInView:(MWMWatchView)view NS_SWIFT_NAME(mark(in:));
/// Whether what is on the screen moves by what can be seen from the drawn picture to the next one
/// (wearable::IsShiftSeen).
+ (BOOL)isShiftSeenFrom:(MWMWatchGlidePicture)drawn
                     to:(MWMWatchGlidePicture)next
                 screen:(MWMWatchGlideScreen)screen NS_SWIFT_NAME(isShiftSeen(from:to:screen:));
/// The seconds without a step, beyond the next frame, after the one to the next picture now (wearable::GetGlidePause).
- (double)pauseAfter:(MWMWatchGlidePicture)next
               drawn:(MWMWatchGlidePicture)drawn
             heading:(MWMWatchHeading *)heading
                 aim:(MWMWatchGlideAim)aim
              screen:(MWMWatchGlideScreen)screen NS_SWIFT_NAME(pause(after:drawn:heading:aim:screen:));
/// The steps of a pause, between these times of the system's uptime (wearable::StepMark).
- (void)stepFrom:(NSTimeInterval)start
              to:(NSTimeInterval)end
         heading:(MWMWatchHeading *)heading
             aim:(MWMWatchGlideAim)aim NS_SWIFT_NAME(step(from:to:heading:aim:));

@end

/// The watch's look and the user's way, smoothed by the core as on Wear OS (wearable::PositionHeading): a
/// time-weighted circular mean of the compass and of the GPS course, the course trusted from 1.0 m/s until below
/// 0.5 m/s and held under that, the course of the last positions when the GPS gives none. Each read is of the means at
/// the time now. Angles in degrees clockwise from the true north, negative when not known. Main thread.
NS_SWIFT_NAME(WatchHeading)
@interface MWMWatchHeading : NSObject

/// The power plan's heading filter: smaller changes of the compass are not taken.
- (void)setCompassFilter:(double)degrees;
/// The power plan's distance filter: with one a user standing gets no positions; 0 while the GPS rests.
- (void)setDistanceFilter:(double)meters;
/// A valid reading of the compass, now.
- (void)addCompass:(double)degrees NS_SWIFT_NAME(addCompass(_:));
/// The compass stopped: its old look goes.
- (void)stopCompass;
/// Whether the user moves, by the running workout's session or the map's tracker (its same stop): moving, the course
/// is trusted from 0.5 m/s; standing, it is held for 8 s from the stop itself, told by the positions, then gone.
- (void)setMoving:(BOOL)isMoving;
/// An outing goes on: it begins without the course held from before it.
- (void)setOuting:(BOOL)isOuting;
- (void)addLocation:(CLLocation *)location NS_SWIFT_NAME(add(_:));
/// Where the watch looks, for the position's mark and the compass on the button.
@property(nonatomic, readonly) double look;
/// Where the user goes: along the route while on it, else the last trusted course, held while slower. `routeCourse`
/// negative off the route.
- (double)wayCourseOnRoute:(double)routeCourse NS_SWIFT_NAME(wayCourse(routeCourse:));
/// Whether the user still goes the way the route went where it was matched last, or stands.
- (BOOL)isStillAlong:(double)routeCourse NS_SWIFT_NAME(isStillAlong(_:));
/// The last way known at all, however old, only for the mark of an outing that knows nothing better.
@property(nonatomic, readonly) double lastWay;
/// The GPS's speed, else the speed of the last positions while fresh; negative when not known.
@property(nonatomic, readonly) double speed;
/// Nothing glides until the next reading: no more steps are worth drawing.
@property(nonatomic, readonly) BOOL isSettled;

/// Whether the position button turns the map: with the Compass setting off only on an outing (wearable::MayTurnMap).
+ (BOOL)mayTurnMapOnOuting:(BOOL)isOuting
               usesCompass:(BOOL)usesCompass NS_SWIFT_NAME(mayTurnMap(isOuting:usesCompass:));
/// The map's heading after a change: turned only by 5° or more unless forced (wearable::TurnMap). Asked to turn with
/// the user, on an outing along the way, without one along the compass (wearable::GetMapTurn).
+ (double)turnMapOnOuting:(BOOL)isOuting
                headingUp:(BOOL)isHeadingUp
                  current:(double)current
                wayCourse:(double)wayCourse
                     look:(double)look
                    force:(BOOL)force NS_SWIFT_NAME(turnMap(isOuting:isHeadingUp:current:wayCourse:look:force:));
/// Whether the map is turned along a direction, not before the first one is known (wearable::IsMapTurned).
+ (BOOL)isMapTurnedOnOuting:(BOOL)isOuting
                  headingUp:(BOOL)isHeadingUp
                  wasTurned:(BOOL)wasTurned
                  wayCourse:(double)wayCourse
                       look:(double)look NS_SWIFT_NAME(isMapTurned(isOuting:isHeadingUp:wasTurned:wayCourse:look:));

/// The compass on the position button, of where the north is on the screen, degrees clockwise from its top, and of what
/// is shown now, -1 at first. The side of the world the top of the watch looks at: 0 the north, then clockwise by 45°
/// (wearable::GetCompassSide).
+ (NSInteger)compassSideOfNorth:(double)north shown:(NSInteger)side NS_SWIFT_NAME(compassSide(north:shown:));
/// The turn of the needle's ends by steps of 5° (wearable::GetCompassTurn).
+ (NSInteger)compassTurnOfNorth:(double)north shown:(NSInteger)turn NS_SWIFT_NAME(compassTurn(north:shown:));

@end

/// The direction to a chosen point, as on Wear OS (wearable::PointDirection): with a recording or without one, never
/// together with a guided route.
NS_SWIFT_NAME(WatchPointDirection)
@interface MWMWatchPointDirection : NSObject
/// From what `saved` was before the app's restart; without a target when nil.
- (instancetype)initWithSaved:(nullable NSString *)saved NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
- (void)setTarget:(CLLocationCoordinate2D)target name:(NSString *)name NS_SWIFT_NAME(set(_:name:));
- (void)clear;
/// Invalid without one.
@property(nonatomic, readonly) CLLocationCoordinate2D target;
/// Empty without one, or when it was set so.
@property(nonatomic, readonly) NSString * name;
/// To be kept after a change and once the point is reached; empty without a target.
@property(nonatomic, readonly) NSString * saved;
/// Whether the point is reached: true once for a target. It stays until it is cleared.
- (BOOL)onPosition:(CLLocationCoordinate2D)position NS_SWIFT_NAME(onPosition(_:));
/// In the units set; empty without a target.
- (NSString *)distanceFrom:(CLLocationCoordinate2D)position NS_SWIFT_NAME(distance(from:));
@end

NS_ASSUME_NONNULL_END
