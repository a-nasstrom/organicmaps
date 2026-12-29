#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

#import "MWMWatchRouteEnds.h"

NS_ASSUME_NONNULL_BEGIN

/// What the cross does with a route by points (wearable::RouteDraft::Cross).
typedef NS_ENUM(NSInteger, MWMWatchDraftCross) {
  MWMWatchDraftCrossBack,
  /// The user is asked first.
  MWMWatchDraftCrossAsk,
  MWMWatchDraftCrossEnd,
} NS_SWIFT_NAME(WatchDraftCross);

typedef NS_ENUM(NSInteger, MWMWatchDraftTitle) {
  /// "Point B".
  MWMWatchDraftTitlePoint,
  MWMWatchDraftTitleLength,
} NS_SWIFT_NAME(WatchDraftTitle);

typedef NS_ENUM(NSInteger, MWMWatchDraftDetails) {
  MWMWatchDraftDetailsTapMap,
  MWMWatchDraftDetailsText,
  MWMWatchDraftDetailsNoWay,
  /// The text is the id of the map.
  MWMWatchDraftDetailsNoMap,
} NS_SWIFT_NAME(WatchDraftDetails);

typedef NS_ENUM(NSInteger, MWMWatchDraftButton) {
  MWMWatchDraftButtonSearch,
  MWMWatchDraftButtonAccept,
  MWMWatchDraftButtonBuild,
  MWMWatchDraftButtonRemove,
  /// Of the first point: the other start, back here, and the removal.
  MWMWatchDraftButtonOfStart,
  /// No way from the user: the route starts at the first point instead.
  MWMWatchDraftButtonFromFirstPoint,
  /// While the position is waited for: the route is made from the first point after all.
  MWMWatchDraftButtonBuildFromFirstPoint,
} NS_SWIFT_NAME(WatchDraftButton);

/// Where the route could start instead.
typedef NS_ENUM(NSInteger, MWMWatchDraftOtherStart) {
  MWMWatchDraftOtherStartNone,
  MWMWatchDraftOtherStartUser,
  MWMWatchDraftOtherStartFirstPoint,
} NS_SWIFT_NAME(WatchDraftOtherStart);

/// What the card tells and does (wearable::RouteDraft::Card).
NS_SWIFT_NAME(WatchDraftCard)
@interface MWMWatchDraftCard : NSObject
@property(nonatomic, readonly) MWMWatchDraftTitle title;
@property(nonatomic, readonly) MWMWatchDraftDetails details;
@property(nonatomic, readonly) MWMWatchDraftButton button;
/// Of the button; of "back here" of the first point's.
@property(nonatomic, readonly, getter=isEnabled) BOOL enabled;
/// Of the first point's button.
@property(nonatomic, readonly) MWMWatchDraftOtherStart otherStart;
@property(nonatomic, readonly) BOOL canGoBack;
/// Before the text: "from me".
@property(nonatomic, readonly, getter=isFromUser) BOOL fromUser;
/// In its place: the position is waited for.
@property(nonatomic, readonly, getter=isLocating) BOOL locating;
@property(nonatomic, readonly) NSString * letter;
@property(nonatomic, readonly) NSString * length;
@property(nonatomic, readonly) NSString * text;
- (instancetype)init NS_UNAVAILABLE;
@end

NS_SWIFT_NAME(WatchDraftMark)
@interface MWMWatchDraftMark : NSObject
@property(nonatomic, readonly) CLLocationCoordinate2D coordinate;
@property(nonatomic, readonly) NSString * letter;
@property(nonatomic, readonly, getter=isChosen) BOOL chosen;
- (instancetype)init NS_UNAVAILABLE;
@end

NS_SWIFT_NAME(WatchDraftLine)
@interface MWMWatchDraftLine : NSObject
/// Interleaved latitude and longitude floats.
@property(nonatomic, readonly) NSData * latLons;
@property(nonatomic, readonly, getter=isDashed) BOOL dashed;
- (instancetype)init NS_UNAVAILABLE;
@end

/// A leg without an answer yet: MWMWatchRouter finds it.
NS_SWIFT_NAME(WatchDraftLegToFind)
@interface MWMWatchDraftLegToFind : NSObject
@property(nonatomic, readonly) uint32_t identifier;
@property(nonatomic, readonly) CLLocationCoordinate2D from;
@property(nonatomic, readonly) CLLocationCoordinate2D to;
- (instancetype)init NS_UNAVAILABLE;
@end

/// The router's answer for a leg.
NS_SWIFT_NAME(WatchDraftLeg)
@interface MWMWatchDraftLeg : NSObject
- (instancetype)init NS_UNAVAILABLE;
@end

/// The route the user makes of points on the map (wearable::RouteDraft): what a touch does and what the card tells is
/// the core's. Not thread safe.
NS_SWIFT_NAME(WatchRouteDraft)
@interface MWMWatchRouteDraft : NSObject

/// A second quick tap on the card's button that became another one does nothing this long.
@property(class, nonatomic, readonly) NSTimeInterval buttonGuardSeconds;

/// A tap this near a point, on the screen, is on it.
@property(class, nonatomic, readonly) double tapReachPoints;

- (instancetype)initWithStart:(CLLocationCoordinate2D)start name:(NSString *)name;
- (instancetype)init NS_UNAVAILABLE;

/// At every fix; NO when nothing changes.
- (BOOL)setUser:(CLLocationCoordinate2D)user;
/// Whether a position is to come at all: else the route starts at the first point.
- (void)setCanLocate:(BOOL)canLocate;
/// The user's own choice, set: at them or at the first point.
@property(nonatomic) BOOL startsAtUser;

/// Of the finger, the points already there within the radius; elsewhere the pin comes to the place under it.
- (void)tapAt:(CLLocationCoordinate2D)finger
    radiusMeters:(double)radiusMeters
           place:(CLLocationCoordinate2D)place
            name:(NSString *)name NS_SWIFT_NAME(tap(at:radiusMeters:place:name:));
- (void)putAt:(CLLocationCoordinate2D)place name:(NSString *)name NS_SWIFT_NAME(put(at:name:));
@property(nonatomic, readonly) BOOL canPut;
- (void)accept;
- (void)remove;
@property(nonatomic, readonly, getter=isEmpty) BOOL empty;
@property(nonatomic, readonly) MWMWatchDraftCross cross;
/// The cross's one step.
- (void)back;

/// The points in their order, without the user's; a round route ends at the first of them.
- (NSArray<MWMWatchRoutePoint *> *)routeRound:(BOOL)isRound NS_SWIFT_NAME(route(isRound:));
/// The route is to start at the user, whose position is not known: they are asked before it is made.
@property(nonatomic, readonly) BOOL asksForStart;
/// Until the position comes, a touch of the points or the cross.
- (void)waitForUserRound:(BOOL)isRound NS_SWIFT_NAME(waitForUser(isRound:));
- (void)stopWaiting;
@property(nonatomic, readonly, getter=isWaiting) BOOL waiting;
@property(nonatomic, readonly, getter=isRoundAwaited) BOOL roundAwaited;
/// The position is there: whether the route to make now is a round one, a BOOL told once; else nil.
- (nullable NSNumber *)takeAwaited;
/// To be planned, from the user or from the first point; that by the answer is for this route only.
- (MWMWatchRoutePoints *)makeRouteRound:(BOOL)isRound
                         fromFirstPoint:(BOOL)isFromFirstPoint NS_SWIFT_NAME(makeRoute(isRound:isFromFirstPoint:));
/// Back from the route planned of them: its points, changed there or not, are the draft's.
- (void)setRoute:(MWMWatchRoutePoints *)route NS_SWIFT_NAME(setRoute(_:));
/// The accepted points.
@property(nonatomic, readonly) NSArray<MWMWatchDraftMark *> * marks;
@property(nonatomic, readonly, nullable) MWMWatchDraftMark * pin;
@property(nonatomic, readonly) NSArray<MWMWatchDraftLine *> * lines;
/// All that is to be seen of the route whole, interleaved as the lines.
@property(nonatomic, readonly) NSData * outline;
@property(nonatomic, readonly) MWMWatchDraftCard * card;

@property(nonatomic, readonly, nullable) MWMWatchDraftLegToFind * legToFind;
- (BOOL)isAwaited:(uint32_t)legIdentifier;
/// NO for one not awaited any more.
- (BOOL)setLeg:(MWMWatchDraftLeg *)leg forIdentifier:(uint32_t)identifier NS_SWIFT_NAME(setLeg(_:for:));
/// For another way of travel, or other maps.
- (void)forgetLegs;

@end

NS_ASSUME_NONNULL_END
