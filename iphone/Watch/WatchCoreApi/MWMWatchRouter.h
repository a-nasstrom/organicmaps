#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

@class MWMWatchMap;
@class MWMWatchRouteComposition;
@class MWMWatchWayBack;

NS_ASSUME_NONNULL_BEGIN

@class MWMWatchDraftLeg;

@class MWMWatchAheadPoint;

/// Kept in settings, followed routes and the history by these values: 2 was the car and 3 public transport, gone from
/// the watches.
typedef NS_ENUM(NSInteger, MWMWatchRouteType) {
  MWMWatchRouteTypePedestrian = 0,
  MWMWatchRouteTypeBicycle = 1,
  /// Straight lines through the points, as the phone's ruler: to measure, not to follow.
  MWMWatchRouteTypeRuler = 4,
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

typedef NS_ENUM(NSInteger, MWMWatchTrailKind) {
  MWMWatchTrailKindFoot,
  MWMWatchTrailKindHiking,
  MWMWatchTrailKindBicycle,
  MWMWatchTrailKindMountainBike,
} NS_SWIFT_NAME(WatchTrailKind);

/// A hiking, walking or cycling route of the map data.
NS_SWIFT_NAME(WatchTrail)
NS_SWIFT_SENDABLE
@interface MWMWatchTrail : NSObject
@property(nonatomic, readonly) NSString * name;
@property(nonatomic, readonly) MWMWatchTrailKind kind;
@property(nonatomic, readonly) uint32_t argb;
/// To the trail's nearest road.
@property(nonatomic, readonly) double distanceMeters;
- (instancetype)init NS_UNAVAILABLE;
@end

/// Where "To here" of a trail leads (wearable::TrailPoint).
NS_SWIFT_NAME(WatchTrailPoint)
NS_SWIFT_SENDABLE
@interface MWMWatchTrailPoint : NSObject
@property(nonatomic, readonly) CLLocationCoordinate2D coordinate;
/// The user is on the trail: there is no way to build.
@property(nonatomic, readonly) BOOL isOnTrail;
- (instancetype)init NS_UNAVAILABLE;
@end

/// Roads a route avoids, as the phone's routing options.
typedef NS_OPTIONS(NSUInteger, MWMWatchRoads) {
  MWMWatchRoadsFerry = 1 << 0,
  MWMWatchRoadsUnpaved = 1 << 1,
  MWMWatchRoadsSteps = 1 << 2,
  MWMWatchRoadsDifficultTrails = 1 << 3,
} NS_SWIFT_NAME(WatchRoads);

/// When to tell about the next turn by a tap on the wrist.
typedef NS_ENUM(NSInteger, MWMWatchTurnNotice) {
  MWMWatchTurnNoticeNone,
  /// Some hundreds of meters before the turn.
  MWMWatchTurnNoticeApproaching,
  /// At the turn.
  MWMWatchTurnNoticeTurn,
  /// Going along the route the wrong way, once each time.
  MWMWatchTurnNoticeTurnAround,
  /// Off the route for sure: when it is, then after a minute and longer pauses while it lasts.
  MWMWatchTurnNoticeOffRoute,
  /// Back on the route after the alert of being off it.
  MWMWatchTurnNoticeBackOnRoute,
  /// At the route's start after the approach to it: the route begins.
  MWMWatchTurnNoticeRouteStart,
} NS_SWIFT_NAME(WatchTurnNotice);

/// Heights along a route or a trail: the chart and the totals the phone shows.
NS_SWIFT_NAME(WatchElevation)
NS_SWIFT_SENDABLE
@interface MWMWatchElevation : NSObject
/// The chart: distances from the start in meters and heights in meters, of the same count.
@property(nonatomic, readonly) NSArray<NSNumber *> * distances;
@property(nonatomic, readonly) NSArray<NSNumber *> * altitudes;
/// The climb from the start to each point, filtered once as `ascent` (its last value): every climb told along the
/// route is from it (wearable::ElevationProfile::m_cumAscentMeters).
@property(nonatomic, readonly) NSArray<NSNumber *> * cumAscents;
@property(nonatomic, readonly) NSInteger ascent;
@property(nonatomic, readonly) NSInteger descent;
@property(nonatomic, readonly) NSInteger minAltitude;
@property(nonatomic, readonly) NSInteger maxAltitude;
/// How hard it is to walk its whole length with its ascent, from 1, the easiest, to 5, by the U.S. National
/// Park Service's hiking rating.
@property(nonatomic, readonly) NSInteger hikingGrade;
/// How hard it is to ride, from 1 to 5, by British Cycling Grading.
@property(nonatomic, readonly) NSInteger cyclingGrade;
/// How steep a stretch is, from 1 (easy) to 5, by its grade (rise over run): on foot by Tobler's hiking
/// function, by bicycle by the gradient bands of climb profiles.
+ (NSInteger)hikingSlopeGrade:(double)grade NS_SWIFT_NAME(hikingSlopeGrade(_:));
+ (NSInteger)cyclingSlopeGrade:(double)grade NS_SWIFT_NAME(cyclingSlopeGrade(_:));
/// Of a trail's chart: where on it the trail was tapped, in meters from the start; nil without a tap.
@property(nonatomic, readonly, nullable) NSNumber * entryDistance;
- (instancetype)init NS_UNAVAILABLE;
@end

/// The climb asked of a round trip (wearable::LoopClimb).
typedef NS_ENUM(NSInteger, MWMWatchLoopClimb) {
  MWMWatchLoopClimbAny,
  MWMWatchLoopClimbFlatter,
  MWMWatchLoopClimbHilly
} NS_SWIFT_NAME(WatchLoopClimb);

/// What it should go along more (wearable::LoopSurface).
typedef NS_ENUM(NSInteger, MWMWatchLoopSurface) {
  MWMWatchLoopSurfaceAny,
  MWMWatchLoopSurfaceTrails,
  MWMWatchLoopSurfacePaved
} NS_SWIFT_NAME(WatchLoopSurface);

/// What round trip to look for (wearable::LoopRequest), on foot or by bicycle.
NS_SWIFT_NAME(WatchLoopRequest)
@interface MWMWatchLoopRequest : NSObject
@property(nonatomic) MWMWatchRouteType type;
@property(nonatomic) CLLocationCoordinate2D start;
@property(nonatomic) double lengthMeters;
@property(nonatomic) MWMWatchLoopClimb climb;
@property(nonatomic) MWMWatchLoopSurface surface;
/// Where it should lie from the start: an eighth of the compass from the north clockwise, -1 for any.
@property(nonatomic) NSInteger side;
/// Towards this point, in place of the side.
@property(nonatomic, nullable) CLLocation * towards;
@end

/// A round trip from a start back to it, found by its length.
NS_SWIFT_NAME(WatchLoop)
NS_SWIFT_SENDABLE
@interface MWMWatchLoop : NSObject
/// Between the start and the finish, which is the start, in order: the stops of its route.
@property(nonatomic, readonly) NSArray<CLLocation *> * waypoints;
/// What each waypoint is called: the nearest street, or the town around it; empty where neither.
@property(nonatomic, readonly) NSArray<NSString *> * waypointNames;
@property(nonatomic, readonly) double lengthMeters;
@property(nonatomic, readonly) NSInteger ascentMeters;
/// 1 (easy) … 5, as the trails' difficulty for its way of travel.
@property(nonatomic, readonly) NSInteger grade;
/// Where it lies from the start: degrees clockwise from the north, towards the middle of its way.
@property(nonatomic, readonly) double bearing;
/// Its way, a few dozen points evenly along it: to draw its shape.
@property(nonatomic, readonly) NSArray<CLLocation *> * outline;
- (instancetype)init NS_UNAVAILABLE;
@end

/// Guidance at the last position.
NS_SWIFT_NAME(WatchNavigationState)
NS_SWIFT_SENDABLE
@interface MWMWatchNavigationState : NSObject
@property(nonatomic, readonly) BOOL onRoute;
/// Positions in a row that did not match the route; rebuild the route when it grows.
@property(nonatomic, readonly) NSInteger offRouteCount;
@property(nonatomic, readonly) BOOL finished;
/// The notice of this position in the phone's spoken words (wearable::VoiceNotices); empty when it says nothing.
@property(nonatomic, readonly) NSString * voiceText;
/// A raw value of WatchTurn from the phone protocol.
@property(nonatomic, readonly) NSInteger turn;
@property(nonatomic, readonly) NSInteger roundaboutExit;
@property(nonatomic, readonly) double distanceToTurnMeters;
@property(nonatomic, readonly) NSString * nextStreet;
/// The turn after the next one when it follows soon, a raw value of WatchTurn; None otherwise.
@property(nonatomic, readonly) NSInteger thenTurn;
@property(nonatomic, readonly) MWMWatchTurnNotice notice;
/// Of the route passed, from 0 to 1.
@property(nonatomic, readonly) double completion;
/// A stop of the route was just passed.
@property(nonatomic, readonly) BOOL stopReached;
/// Off the route: how far it is.
@property(nonatomic, readonly) double distanceToRouteMeters;
/// Of the route itself from the user's point on it, for the way done along it: not what is shown as left.
@property(nonatomic, readonly) double distanceToEndMeters;
@property(nonatomic, readonly) double timeToEndSeconds;
/// On the route but going against it: turn around.
@property(nonatomic, readonly) BOOL wrongWay;
/// Where to show the user: on the route's line when the GPS's error explains the difference.
@property(nonatomic, readonly) CLLocationCoordinate2D shownCoordinate;
@property(nonatomic, readonly) BOOL snapped;
/// The way the user goes along the route there, degrees clockwise from the north, when snapped: the route's, or back
/// (wearable::RouteFollower::State::m_routeBearing). Negative otherwise.
@property(nonatomic, readonly) double routeCourse;
/// Off the route for sure, not a position or two of drift, as the screens show it: not in a break of a way back
/// (wearable::RouteFollower::State::m_isOffRouteShown). A new route is asked for by `rebuilds`.
@property(nonatomic, readonly) BOOL offRoute;
/// While off the route: the point to rejoin it, ahead of the way done, its distance and direction (degrees
/// clockwise from the north).
@property(nonatomic, readonly) CLLocationCoordinate2D rejoinCoordinate;
@property(nonatomic, readonly) double rejoinDistanceMeters;
@property(nonatomic, readonly) double rejoinCourse;
/// For the panel: how far the route is, from the first position off it; nil on it and where another way is no mistake
/// (wearable::RouteFollower::State::m_metersToRouteShown).
@property(nonatomic, readonly, nullable) NSNumber * metersToRoute;
/// Along the route to its next stop; nil without one (wearable::RouteFollower::State::m_metersToStop).
@property(nonatomic, readonly, nullable) NSNumber * metersToStop;
/// On the approach to the route's start: the state is the approach's, `leftMeters` and `leftSeconds` are to the
/// start and `arrivalSeconds` the whole way; shown "to the start" (run G7).
@property(nonatomic, readonly) BOOL onApproach;
/// The approach ended at this position: the route begins, and a workout that waited for it, whatever the notice.
@property(nonatomic, readonly) BOOL routeStarted;
/// Off the way for sure where a new one is built (the approach, a route by the roads, a break of a way back; not a
/// track or a trail).
@property(nonatomic, readonly) BOOL rebuilds;
/// In a break of a way back: the way there is the map's proposal; off it nothing is told, and `rebuilds` asks for
/// `rebuildWayBack(from:)`.
@property(nonatomic, readonly) BOOL inBreak;
/// Where it rebuilds: the watch has the map there to build from (no later try is started without it).
@property(nonatomic, readonly) BOOL hasMapHere;
/// A close turn already told as the previous turn's "then", soon after a reroute: no voice, its side's tap.
@property(nonatomic, readonly) BOOL brief;
/// The next turn in full, not only its sign: near it, or a few seconds after it was told (the first instruction,
/// "in 250 m…"), by the positions' clock (wearable::Guidance, wearable::screen::IsTurnPanelDue).
@property(nonatomic, readonly) BOOL turnPanelDue;
/// What is shown as left: on the approach to the route's start, on the route to its end; off them for sure,
/// with the way back to the point to rejoin them (wearable::Guidance).
@property(nonatomic, readonly) double leftMeters;
/// Moving time, at the user's pace.
@property(nonatomic, readonly) double leftSeconds;
/// To the finish with the user's rests (wearable::RestRatio): `leftSeconds`, on the approach with the route's time
/// after it, times 1 + the rests' ratio; the arrival is now + this.
@property(nonatomic, readonly) double arrivalSeconds;
@end

/// An outing so far, for the rests the arrival counts (wearable::RestRatio::Outing): its start, its moving time and its
/// pauses, each up to a cap.
NS_SWIFT_NAME(WatchOuting)
NS_SWIFT_SENDABLE
@interface MWMWatchOuting : NSObject
@property(nonatomic, readonly) int64_t outingId;
@property(nonatomic, readonly) double movingSeconds;
@property(nonatomic, readonly) double restSeconds;
/// The way done along the route before a kill: `completion` goes on from it.
@property(nonatomic, readonly) double doneMeters;
- (instancetype)init NS_UNAVAILABLE;
@end

/// The way from the user to a place ahead.
typedef struct
{
  double meters;
  double seconds;
} MWMWatchWay NS_SWIFT_NAME(WatchWay);

/// Another way than the kept route (wearable::OtherWays::Shown).
NS_SWIFT_NAME(WatchOtherWay)
NS_SWIFT_SENDABLE
@interface MWMWatchOtherWay : NSObject
- (instancetype)init NS_UNAVAILABLE;
/// Interleaved latitudes and longitudes, as -routeLatLons.
@property(nonatomic, readonly) NSData * latLons;
/// The parts no other way shown goes along.
@property(nonatomic, readonly) NSArray<NSData *> * ownParts;
/// Than the route, as both times are told; less than 0 when faster.
@property(nonatomic, readonly) NSInteger moreMinutes;
@end

/// Builds routes on the watch and guides along them, without the phone. Not thread safe: call it from
/// one serial queue, not the main one, as building takes up to seconds. It reads the maps of `map`,
/// which may draw on its own queue at the same time. Sendable to be passed to that queue.
NS_SWIFT_NAME(WatchRouter)
NS_SWIFT_SENDABLE
@interface MWMWatchRouter : NSObject

- (instancetype)initWithMap:(MWMWatchMap *)map NS_DESIGNATED_INITIALIZER;

/// The roads routes of the type may avoid, and those they avoid, kept in the core's settings as on the
/// phone.
/// The way of travel (an MWMWatchRouteType) the watch takes the phone's route of this router as (routing::RouterType's
/// number), nil when it does not take it: only on foot and by bicycle (wearable::phone_route::GetWatchVehicle).
+ (nullable NSNumber *)phoneRouteTypeOfRouter:(NSInteger)router NS_SWIFT_NAME(phoneRouteType(ofRouter:));
+ (MWMWatchRoads)supportedRoadsFor:(MWMWatchRouteType)type NS_SWIFT_NAME(supportedRoads(for:));
+ (MWMWatchRoads)avoidedRoadsFor:(MWMWatchRouteType)type NS_SWIFT_NAME(avoidedRoads(for:));
+ (void)setAvoidedRoads:(MWMWatchRoads)roads for:(MWMWatchRouteType)type NS_SWIFT_NAME(setAvoidedRoads(_:for:));
/// Soft preferences of walking and cycling routes (routing::RoutePreferences): a little longer way is taken
/// for a flatter or a paved one; nothing is avoided.
+ (BOOL)prefersFlatFor:(MWMWatchRouteType)type NS_SWIFT_NAME(prefersFlat(for:));
+ (void)setPrefersFlat:(BOOL)prefers for:(MWMWatchRouteType)type NS_SWIFT_NAME(setPrefersFlat(_:for:));
+ (BOOL)prefersPavedFor:(MWMWatchRouteType)type NS_SWIFT_NAME(prefersPaved(for:));
+ (void)setPrefersPaved:(BOOL)prefers for:(MWMWatchRouteType)type NS_SWIFT_NAME(setPrefersPaved(_:for:));
- (instancetype)init NS_UNAVAILABLE;

/// Country maps to route over, from -[MWMWatchMap countryMapIds].
- (void)setCountries:(NSArray<NSString *> *)countries;
/// Meters above the sea from the map's terrain files under a point, nil where there are none: the barometer's offset
/// while a workout records (wearable::Barometer), read on the router's queue as the maps are.
- (nullable NSNumber *)elevationAt:(CLLocationCoordinate2D)coordinate NS_SWIFT_NAME(elevation(at:));

/// Builds a route and keeps it for guidance.
- (MWMWatchRouteResult)buildRouteFrom:(CLLocationCoordinate2D)start
                                   to:(CLLocationCoordinate2D)finish
                                 type:(MWMWatchRouteType)type;
/// Through the stops in their order, as the phone's route with intermediate points. `goingOn`: the user goes on the way
/// they go, a stop skipped, and is not turned around where the way on is about as short. `knownRoads`: of a recovered
/// outing (-knownRoads as it was kept), nil for a route planned; on the way those of the route kept hold.
- (MWMWatchRouteResult)buildRouteFrom:(CLLocationCoordinate2D)start
                                  via:(NSArray<CLLocation *> *)stops
                                   to:(CLLocationCoordinate2D)finish
                                 type:(MWMWatchRouteType)type
                              goingOn:(BOOL)isGoingOn
                           knownRoads:(nullable NSString *)knownRoads
    NS_SWIFT_NAME(buildRoute(from:via:to:type:isGoingOn:knownRoads:));
/// Keeps a route along the track for guidance, as the phone follows tracks: from its first point, with turn
/// hints where the track bends; the way to it from afar (over 60 m) is the approach, guided before it and not
/// counted in it, nearer it is straight. Without `approach`, entered straight from `start` at its first point: a
/// recovered navigation's line from where it goes on, with no way back to a start behind (C0-1).
- (MWMWatchRouteResult)followTrackLatLons:(NSData *)latLons
                                     from:(CLLocationCoordinate2D)start
                                     type:(MWMWatchRouteType)type
                                 approach:(BOOL)approach
                                fromStart:(BOOL)fromStart
    NS_SWIFT_NAME(followTrack(latLons:from:type:approach:fromStart:));
/// Along a way back by the track, always from its first point: over its breaks by the map's roads and paths, straight
/// where none lead (wearable::RouteBuilder::BuildWayBack).
- (MWMWatchRouteResult)followWayBack:(MWMWatchWayBack *)wayBack
                                from:(CLLocationCoordinate2D)user
                                type:(MWMWatchRouteType)type NS_SWIFT_NAME(follow(wayBack:from:type:));
/// Off the way in a break: a new way over it, then the way back as it was; the kept one stays when none is found.
- (MWMWatchRouteResult)rebuildWayBackFrom:(CLLocationCoordinate2D)user NS_SWIFT_NAME(rebuildWayBack(from:));
/// The breaks of the way back kept: pairs of from and to, meters along the route, to be drawn as an approach.
@property(nonatomic, readonly) NSArray<NSNumber *> * wayBackBreaks;
/// The segments of the route kept over the ground, off any way, by their first points in its line
/// (wearable::GetGroundSegments): drawn dashed.
@property(nonatomic, readonly) NSArray<NSNumber *> * groundSegments;
/// Keeps a route along the trail with its heights, as the phone follows a selected one: from the entry (a
/// tap on the trail, kCLLocationCoordinate2DInvalid for none) in the trail's direction or `reverse`;
/// without an entry, along its longest line from the end nearer to the start.
/// Without an entry or `fromStart`, a trail or track (with its approach) whose start is much farther than its line is
/// entered at its nearest point (wearable::ChooseTrailEntry, ChooseTrackEntry; run G3): `entersAtNearest` says so.
- (MWMWatchRouteResult)followTrail:(MWMWatchTrail *)trail
                              from:(CLLocationCoordinate2D)start
                             entry:(CLLocationCoordinate2D)entry
                           reverse:(BOOL)reverse
                         fromStart:(BOOL)fromStart
                              type:(MWMWatchRouteType)type
    NS_SWIFT_NAME(follow(trail:from:entry:reverse:fromStart:type:));
/// The trail or track kept is entered at its nearest point, its start being much farther (run G3).
@property(nonatomic, readonly) BOOL entersAtNearest;
/// The maps a route from the start through the stops to the finish needs that are not on the watch, as the
/// phone's router tells them: map ids, empty when all are there.
- (NSArray<NSString *> *)missingMapsFrom:(CLLocationCoordinate2D)start
                                     via:(NSArray<CLLocation *> *)stops
                                      to:(CLLocationCoordinate2D)finish NS_SWIFT_NAME(missingMaps(from:via:to:));
/// The maps under a track (interleaved latitude and longitude floats) that are not on the watch, in its order.
- (NSArray<NSString *> *)missingMapsAlongLatLons:(NSData *)latLons NS_SWIFT_NAME(missingMaps(alongLatLons:));
/// The maps under the kept route and its approach that are not on the watch, in the order they are reached:
/// a track or a trail may leave them.
@property(nonatomic, readonly) NSArray<NSString *> * missingMapsAlongRoute;
/// What lies ahead on the kept route (wearable::route_ahead), ordered along it: the map's places within 80 m,
/// the marks (`markLatLons` as interleaved latitude and longitude floats, `markNames` theirs), the stops and the
/// finish. On the router's queue: it reads the maps.
- (NSArray<MWMWatchAheadPoint *> *)aheadWithMarkLatLons:(NSData *)markLatLons
                                              markNames:(NSArray<NSString *> *)markNames
                                                  stops:(NSArray<CLLocation *> *)stops
    NS_SWIFT_NAME(ahead(markLatLons:markNames:stops:));
/// The place to tell now of those ordered along the route, from `first` on; nil for none
/// (wearable::route_ahead::GetNearPlace).
+ (nullable NSNumber *)nearPlaceOf:(NSArray<NSNumber *> *)routeMeters
                             first:(NSInteger)first
                            passed:(double)passed NS_SWIFT_NAME(nearPlace(of:first:passed:));
/// The climbing between two distances of an elevation profile.
+ (double)ascentWithDistances:(NSArray<NSNumber *> *)distances
                   cumAscents:(NSArray<NSNumber *> *)cumAscents
                         from:(double)from
                           to:(double)to NS_SWIFT_NAME(ascent(distances:cumAscents:from:to:));
/// The climb left from a distance along a profile to its end (wearable::GetAscentLeft), as every climb shown.
+ (double)ascentLeftWithDistances:(NSArray<NSNumber *> *)distances
                       cumAscents:(NSArray<NSNumber *> *)cumAscents
                           passed:(double)passed NS_SWIFT_NAME(ascentLeft(distances:cumAscents:passed:));
/// The approach to the kept route's start from the user (over 60 m, by the map for its way of travel): kept for
/// guidance before the route, after leaving the last one or when starting from a start chosen on the map.
/// None nearer: the route starts at the user.
- (MWMWatchRouteResult)buildApproachFrom:(CLLocationCoordinate2D)user NS_SWIFT_NAME(buildApproach(from:));
/// The approach kept, as interleaved latitude and longitude floats, its length and time; nil and 0 without one.
@property(nonatomic, readonly, nullable) NSData * approachLatLons;
@property(nonatomic, readonly) double approachDistanceMeters;
@property(nonatomic, readonly) double approachTimeSeconds;
/// Trails with a road within the radius, the nearest first.
- (NSArray<MWMWatchTrail *> *)trailsNear:(CLLocationCoordinate2D)center
                            radiusMeters:(double)radiusMeters NS_SWIFT_NAME(trails(near:radiusMeters:));
/// "To here" of the trail: its point nearest to the user or the start chosen, straight, of all its lines
/// (wearable::GetNearestTrailPoint); nil when it cannot be read.
- (nullable MWMWatchTrailPoint *)pointOfTrail:(MWMWatchTrail *)trail
                                    nearestTo:(CLLocationCoordinate2D)user NS_SWIFT_NAME(point(of:nearestTo:));
/// Lines of the trail, also from neighbour maps, as interleaved latitude and longitude 32-bit floats.
- (NSArray<NSData *> *)linesOfTrail:(MWMWatchTrail *)trail NS_SWIFT_NAME(lines(of:));
/// Heights along the longest line of the trail; nil when the maps have none.
/// Of the trail's longest line, with the entry (a tap on the trail, kCLLocationCoordinate2DInvalid for none)
/// marked on it.
- (nullable MWMWatchElevation *)elevationOfTrail:(MWMWatchTrail *)trail
                                           entry:(CLLocationCoordinate2D)entry NS_SWIFT_NAME(elevation(of:entry:));

/// Round trips as asked, the best first and each another way. Takes seconds: `progress` gets the share done after each
/// route tried; -cancel stops it.
- (NSArray<MWMWatchLoop *> *)loops:(MWMWatchLoopRequest *)request
                          maxCount:(NSInteger)maxCount
                          progress:(void (^)(double share))progress NS_SWIFT_NAME(loops(_:maxCount:progress:));

/// Whether a navigation may start from a position this old (wearable::Guidance::IsFreshForStart); else it waits for
/// the next one.
+ (BOOL)isPositionFreshForStart:(NSTimeInterval)age NS_SWIFT_NAME(isPositionFreshForStart(_:));

/// A leg of a route by points (wearable::FindDraftLeg), the route kept as it is; nil when cancelled. On the router's
/// queue.
- (nullable MWMWatchDraftLeg *)draftLegFrom:(CLLocationCoordinate2D)from
                                         to:(CLLocationCoordinate2D)to
                                       type:(MWMWatchRouteType)type NS_SWIFT_NAME(draftLeg(from:to:type:));

/// Stops a build running on the router's queue; may be called from any thread.
- (void)cancel;
- (void)clearRoute;

/// The kept route goes by the roads and may have other ways (wearable::OtherWays); a trail, a track, a way back, a
/// round trip or the ruler has none.
@property(nonatomic, readonly) BOOL mayHaveOtherWays;
/// Looks for one more, as long as the route itself is built; NO when there is no other good one or by -cancel. On the
/// router's queue, as the rest here.
- (BOOL)findOtherWay;
/// Those found, two at most.
@property(nonatomic, readonly) NSArray<MWMWatchOtherWay *> * otherWays;
/// It becomes the kept route, and that one takes its place.
- (void)chooseOtherWay:(NSInteger)index NS_SWIFT_NAME(chooseOtherWay(_:));
/// Those the kept route is another way than (wearable::Guidance::GetKnownRoads), to be kept with it for a recovery;
/// empty for a usual one.
@property(nonatomic, readonly) NSString * knownRoads;
- (void)clearOtherWays;

/// Another route is built in place of the one planned, kept meanwhile (wearable::RouteAside).
- (void)putRouteAside;
/// The other one is there: the kept one goes.
- (void)dropRouteAside;
/// It did not come: the kept one is followed again.
- (void)takeRouteBack;

/// The kept route as interleaved latitude and longitude 32-bit floats, nil without a route.
@property(nonatomic, readonly, nullable) NSData * routeLatLons;
@property(nonatomic, readonly) double routeDistanceMeters;
/// The user's time on the kept route at their pace on its grades (wearable::PersonalPace), the router's while
/// there is no history; may be read from any thread.
@property(nonatomic, readonly) double routeTimeSeconds;
/// The user's seconds between two distances along the kept route; may be called from any thread.
- (double)personalSecondsFrom:(double)fromMeters to:(double)toMeters NS_SWIFT_NAME(personalSeconds(from:to:));
/// From the user to a place this far along the kept route (wearable::Guidance::GetWayTo): the user's pace and rests,
/// the approach included while on it; 0 without a route. May be called from any thread.
- (MWMWatchWay)wayTo:(double)routeMeters NS_SWIFT_NAME(way(to:));
/// The workout's outing so far, before each position on the router's queue (nil without a workout): the rests the
/// arrival counts, learned for the way of travel.
- (void)setOuting:(nullable MWMWatchOuting *)outing NS_SWIFT_NAME(setOuting(_:));
/// The arrival with the rests now, the outing so far set first (wearable::Guidance::GetArrivalSeconds): each second
/// while the workout is paused, as no position comes then; 0 without a route. May be called from any thread.
- (double)arrivalSecondsWithOuting:(nullable MWMWatchOuting *)outing NS_SWIFT_NAME(arrivalSeconds(outing:));
/// The kept route's arrival before it is followed: its time and the approach's with the user's rests
/// (wearable::Guidance::GetPlannedArrivalSeconds); 0 without a route. May be read from any thread.
@property(nonatomic, readonly) double plannedArrivalSeconds;
/// The voice's language: a locale of the bundled sound-strings ("en", "ru", "zh-Hant"); English without one.
/// Set on the router's queue.
- (void)setVoiceLocale:(NSString *)locale NS_SWIFT_NAME(setVoiceLocale(_:));
/// A turn (a raw value of WatchTurn) alone in the voice's words, for VoiceOver: "Turn left."
/// (wearable::VoiceNotices::GetDirectionText); empty for one without words.
+ (NSString *)textOfTurn:(NSInteger)turn
          roundaboutExit:(NSInteger)exit
                  locale:(NSString *)locale NS_SWIFT_NAME(text(turn:roundaboutExit:locale:));
/// Following a track: off it the voice says so, as it is not rebuilt. Set on the router's queue.
@property(nonatomic) BOOL followsTrack;
/// "Recalculating the route" and "You have arrived" in the voice's language.
@property(nonatomic, readonly) NSString * recalculatingVoiceText;
@property(nonatomic, readonly) NSString * arrivedVoiceText;
/// The user's pace and rests kept between routes (wearable::ToKeptText), on foot and by bicycle; set before
/// building, read to keep it. Learned while following a route on foot or by bicycle.
- (void)setPace:(NSString *)pace bicycle:(BOOL)bicycle NS_SWIFT_NAME(setPace(_:bicycle:));
- (NSString *)paceByBicycle:(BOOL)bicycle NS_SWIFT_NAME(pace(bicycle:));
/// Heights along the kept route; nil without a route or when the maps have none.
@property(nonatomic, readonly, nullable) MWMWatchElevation * routeElevation;
/// What the kept route goes along; nil without a route, or for a track or the ruler, which go along no roads.
@property(nonatomic, readonly, nullable) MWMWatchRouteComposition * routeComposition;
/// What a recorded way went along, matched to the roads of the maps on the watch (wearable::GetTrackComposition);
/// `latLons` as interleaved 32-bit latitudes and longitudes. Nil for a way of no length.
- (nullable MWMWatchRouteComposition *)compositionOfTrack:(NSData *)latLons NS_SWIFT_NAME(composition(ofTrack:));
/// What a workout's counted way went along: its track (latitude and longitude floats) broken at `stretchStarts`, each
/// stretch scaled to its own length, so that the parts add up to the distance (wearable::GetWayComposition).
- (nullable MWMWatchRouteComposition *)compositionOfWay:(NSData *)latLons
                                          stretchStarts:(NSArray<NSNumber *> *)stretchStarts
    NS_SWIFT_NAME(composition(ofWay:stretchStarts:));

/// Moves along the kept route; nil without a route.
- (nullable MWMWatchNavigationState *)updateWithLocation:(CLLocation *)location;

@end

typedef NS_ENUM(NSInteger, MWMWatchSex) {
  MWMWatchSexUnknown,
  MWMWatchSexFemale,
  MWMWatchSexMale,
} NS_SWIFT_NAME(WatchSex);

/// What wearable::RouteRebuild tells about a position.
typedef NS_ENUM(NSInteger, MWMWatchRebuildAction) {
  MWMWatchRebuildActionNone,
  /// Build anew from this position now, then `didBuild`.
  MWMWatchRebuildActionBuild,
  /// Six failures in a row: told once, to show it and offer `retry`; the tries go on, after the longest pause and
  /// some way moved.
  MWMWatchRebuildActionCouldNotRebuild,
} NS_SWIFT_NAME(WatchRebuildAction);

/// When a route followed by roads (or the approach to its start) is built anew from where the user is
/// (wearable::RouteRebuild): off it for sure, after pauses growing with the failures in a row and some way moved,
/// telling after six that none was found. Times are the monotonic clock's. Main thread.
NS_SWIFT_NAME(WatchRouteRebuild)
@interface MWMWatchRouteRebuild : NSObject
/// A position while guided; `offRoute`: off the followed route (or the approach) for sure.
/// `hasMap`: the watch has the map at the position; without it nothing is tried and that is told at once (run G1).
- (MWMWatchRebuildAction)actionAt:(CLLocationCoordinate2D)position offRoute:(BOOL)offRoute hasMap:(BOOL)hasMap;
- (void)didBuild:(BOOL)success;
/// A new route followed.
- (void)reset;
/// The user asks to try again: at the next position off the route, the failures counted anew.
- (void)retry;
/// Since the failures were told, until a route is found, the user is back on the route or retries.
@property(nonatomic, readonly) BOOL couldNotRebuild;
/// Told because the watch has no map at the position (wearable::RouteRebuild::Reason::NoMap), not for no way found.
@property(nonatomic, readonly) BOOL noMap;
@end

/// Whether the user passed the next stop by and goes on, to ask once whether to skip it (wearable::MissedStop). Kept
/// over the rebuilds of a route. Main thread.
NS_SWIFT_NAME(WatchMissedStop)
@interface MWMWatchMissedStop : NSObject
/// A position while guided and the guidance's answer to it; `stop`: the next one where it may be taken out, nil
/// otherwise. YES when the question comes with it.
- (BOOL)onLocation:(CLLocation *)location
              stop:(nullable CLLocation *)stop
             state:(MWMWatchNavigationState *)state NS_SWIFT_NAME(update(_:stop:state:));
/// The question stands.
@property(nonatomic, readonly) BOOL isAsked;
/// By the user: this stop is not asked about any more.
- (void)close;
/// Another route, by the user.
- (void)reset;
/// Asked of each notice of the guidance: neither its tap nor its voice.
- (BOOL)mutes:(MWMWatchTurnNotice)notice NS_SWIFT_NAME(mutes(_:));
@end

/// Active energy of a workout the watch does not measure, from the user's body and the way done, by
/// published equations (wearable::WorkoutEnergy): the heart rate (Keytel et al. 2005), walking and
/// running (ACSM), cycling (the Compendium of Physical Activities).
NS_SWIFT_NAME(WatchEnergy)
@interface MWMWatchEnergy : NSObject
/// Kilocalories from the samples of the workout: seconds since the start, meters done, heights (NaN when
/// not known) and heart rates (0 when not measured). Nil without the weight, by public transport or without a way.
+ (nullable NSNumber *)activeKcalForType:(MWMWatchRouteType)type
                                weightKg:(double)weightKg
                                ageYears:(double)ageYears
                                     sex:(MWMWatchSex)sex
                                   times:(NSArray<NSNumber *> *)times
                               distances:(NSArray<NSNumber *> *)distances
                               altitudes:(NSArray<NSNumber *> *)altitudes
                              heartRates:(NSArray<NSNumber *> *)heartRates
    NS_SWIFT_NAME(activeKcal(type:weightKg:ageYears:sex:times:distances:altitudes:heartRates:));
- (instancetype)init NS_UNAVAILABLE;
@end

/// A kilometer or a mile of a workout, or the rest of it.
/// The surfaces and kinds of ways of a route in meters (wearable::RouteComposition), in the order of its
/// enums: paved good and bad, unpaved good and bad; roads, streets, footways, cycleways, tracks, paths, other.
NS_SWIFT_NAME(WatchRouteComposition)
NS_SWIFT_SENDABLE
@interface MWMWatchRouteComposition : NSObject
@property(nonatomic, readonly) NSArray<NSNumber *> * surfaceMeters;
@property(nonatomic, readonly) NSArray<NSNumber *> * wayMeters;
- (instancetype)init NS_UNAVAILABLE;
@end

NS_SWIFT_NAME(WatchSplit)
@interface MWMWatchSplit : NSObject
@property(nonatomic, readonly) double meters;
@property(nonatomic, readonly) double seconds;
/// Nil when the heart rate was not measured.
@property(nonatomic, readonly, nullable) NSNumber * averageHeartRate;
/// The fastest whole split, as the fitness apps mark it.
@property(nonatomic, readonly) BOOL isFastest;
- (instancetype)init NS_UNAVAILABLE;
@end

/// What a workout's summary tells beyond its totals (wearable::workout_analysis): the time in the heart rate
/// zones, the way up, down and flat, the lowest and highest points, the splits and the fastest speed.
NS_SWIFT_NAME(WatchWorkoutAnalysis)
@interface MWMWatchWorkoutAnalysis : NSObject
/// The age-predicted maximum heart rate (Tanaka et al. 2001).
+ (double)maxHeartRateForAge:(double)ageYears NS_SWIFT_NAME(maxHeartRate(age:));
/// The lower bound of each of the five zones and the maximum, as shares of the maximum heart rate.
@property(class, nonatomic, readonly) NSArray<NSNumber *> * zoneBounds;

/// From the samples as for MWMWatchEnergy; the splits of `unitMeters`, the zones by `maxHeartRate` (0 for
/// none).
- (instancetype)initWithTimes:(NSArray<NSNumber *> *)times
                    distances:(NSArray<NSNumber *> *)distances
                    altitudes:(NSArray<NSNumber *> *)altitudes
                   heartRates:(NSArray<NSNumber *> *)heartRates
                   unitMeters:(double)unitMeters
                 maxHeartRate:(double)maxHeartRate NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

/// Seconds in each of the five zones; all 0 without the heart rate or its maximum.
@property(nonatomic, readonly) NSArray<NSNumber *> * zoneSeconds;
@property(nonatomic, readonly) double uphillMeters;
@property(nonatomic, readonly) double downhillMeters;
@property(nonatomic, readonly, nullable) NSNumber * minAltitude;
@property(nonatomic, readonly, nullable) NSNumber * maxAltitude;
/// Meters per second over the fastest half minute.
@property(nonatomic, readonly) double maxSpeed;
@property(nonatomic, readonly) NSArray<MWMWatchSplit *> * splits;
@end

/// What the pages of a workout show (wearable::Metric), in the core's order.
typedef NS_ENUM(NSInteger, MWMWatchMetric) {
  MWMWatchMetricElapsedTime,
  MWMWatchMetricDistance,
  MWMWatchMetricCurrentPace,
  MWMWatchMetricAveragePace,
  MWMWatchMetricCurrentSpeed,
  MWMWatchMetricAverageSpeed,
  MWMWatchMetricHeartRate,
  MWMWatchMetricHeartRateZone,
  MWMWatchMetricAscent,
  MWMWatchMetricAltitude,
  MWMWatchMetricEnergy,
  MWMWatchMetricSteps,
  MWMWatchMetricRemainingDistance,
  MWMWatchMetricRemainingTime,
  MWMWatchMetricArrival,
  MWMWatchMetricClockTime,
  MWMWatchMetricTimeToSunset,
  /// The climb left on the route: of the side panel, not offered on the pages.
  MWMWatchMetricRemainingAscent,
} NS_SWIFT_NAME(WatchMetric);

/// A lap: its number, length and moving time.
NS_SWIFT_NAME(WatchLap)
NS_SWIFT_SENDABLE
@interface MWMWatchLap : NSObject
@property(nonatomic, readonly) NSInteger number;
@property(nonatomic, readonly) double meters;
@property(nonatomic, readonly) double seconds;
- (instancetype)init NS_UNAVAILABLE;
@end

/// How light it is at an arrival (wearable::daylight::Light).
typedef NS_ENUM(NSInteger, MWMWatchArrivalLight) {
  MWMWatchArrivalLightDay,
  MWMWatchArrivalLightNearSunset,
  MWMWatchArrivalLightAfterSunset,
  MWMWatchArrivalLightAfterDark,
} NS_SWIFT_NAME(WatchArrivalLight);

/// The sunset against a way (wearable::daylight).
NS_SWIFT_NAME(WatchDaylight)
@interface MWMWatchDaylight : NSObject
/// Seconds from now to the sunset there; nil at night or in the polar day or night.
+ (nullable NSNumber *)secondsToSunsetAt:(CLLocationCoordinate2D)coordinate
                                     now:(NSDate *)now NS_SWIFT_NAME(secondsToSunset(at:now:));
/// The next sunset there; nil as above.
+ (nullable NSDate *)sunsetAt:(CLLocationCoordinate2D)coordinate now:(NSDate *)now NS_SWIFT_NAME(sunset(at:now:));
/// How light it is at an arrival at the finish, weighed from now.
+ (MWMWatchArrivalLight)arrivalLightAt:(CLLocationCoordinate2D)finish
                               arrival:(NSDate *)arrival
                                   now:(NSDate *)now NS_SWIFT_NAME(arrivalLight(at:arrival:now:));
/// The days an arrival is after today on the watch's clock (wearable::daylight::GetDaysAfter): 0 today, 1 tomorrow.
+ (NSInteger)daysAfterTodayOfArrival:(NSDate *)arrival now:(NSDate *)now NS_SWIFT_NAME(daysAfterToday(arrival:now:));
@end

/// The kinds of workout, a walk or a ride (wearable::WorkoutKind, by its numbers): 1 was the hike, retired; the core
/// reads it from an old journal as a walk.
typedef NS_ENUM(NSInteger, MWMWatchWorkoutKind) {
  MWMWatchWorkoutKindWalk = 0,
  MWMWatchWorkoutKindRide = 2,
} NS_SWIFT_NAME(WatchWorkoutKind);

/// The kinds of what lies ahead on a route (wearable::AheadKind).
typedef NS_ENUM(NSInteger, MWMWatchAheadKind) {
  MWMWatchAheadKindWater,
  MWMWatchAheadKindToilets,
  MWMWatchAheadKindShelter,
  MWMWatchAheadKindHut,
  MWMWatchAheadKindViewpoint,
  MWMWatchAheadKindPeak,
  MWMWatchAheadKindMark,
  MWMWatchAheadKindStop,
  MWMWatchAheadKindFinish,
} NS_SWIFT_NAME(WatchAheadKind);

/// A place ahead on the route.
NS_SWIFT_NAME(WatchAheadPoint)
NS_SWIFT_SENDABLE
@interface MWMWatchAheadPoint : NSObject
@property(nonatomic, readonly) MWMWatchAheadKind kind;
/// Empty when it has no name.
@property(nonatomic, readonly) NSString * name;
@property(nonatomic, readonly) CLLocationCoordinate2D coordinate;
/// Along the route from its start, and the route's time to there.
@property(nonatomic, readonly) double routeMeters;
@property(nonatomic, readonly) double routeSeconds;
/// From the route.
@property(nonatomic, readonly) double offsetMeters;
- (instancetype)init NS_UNAVAILABLE;
@end

/// The metric pages of a workout (wearable::workout_metrics): the presets by kind, the choices of a field,
/// large type, the pages kept as text and the heart rate's zones. Pages are arrays of metrics
/// (MWMWatchMetric as numbers).
NS_SWIFT_NAME(WatchMetrics)
@interface MWMWatchMetrics : NSObject
+ (NSArray<NSArray<NSNumber *> *> *)defaultPagesForKind:(MWMWatchWorkoutKind)kind
                                             navigating:(BOOL)navigating NS_SWIFT_NAME(defaultPages(kind:navigating:));
+ (NSArray<NSNumber *> *)choicesForKind:(MWMWatchWorkoutKind)kind
                             navigating:(BOOL)navigating NS_SWIFT_NAME(choices(kind:navigating:));
+ (NSArray<NSArray<NSNumber *> *> *)largeTypePages:(NSArray<NSArray<NSNumber *> *> *)pages NS_SWIFT_NAME(largeType(_:));
+ (NSString *)stringFromPages:(NSArray<NSArray<NSNumber *> *> *)pages NS_SWIFT_NAME(string(from:));
+ (nullable NSArray<NSArray<NSNumber *> *> *)pagesFromString:(NSString *)text
                                                        kind:(MWMWatchWorkoutKind)kind
                                                  navigating:(BOOL)navigating
    NS_SWIFT_NAME(pages(from:kind:navigating:));
/// The heart rate's zone, 1 to 5; 0 below the first or without a maximum.
+ (NSInteger)zoneOfHeartRate:(double)heartRate
                maxHeartRate:(double)maxHeartRate NS_SWIFT_NAME(zone(heartRate:maxHeartRate:));
/// Shorter than this a workout is offered to be deleted (wearable::workout_events::kShortWorkoutMeters).
@property(class, nonatomic, readonly) double shortWorkoutMeters;
@end

/// The state of a workout (wearable::WorkoutSession::State).
typedef NS_ENUM(NSInteger, MWMWatchWorkoutState) {
  MWMWatchWorkoutStateRunning,
  MWMWatchWorkoutStateAutoPaused,
  MWMWatchWorkoutStateManuallyPaused,
  MWMWatchWorkoutStateEnded,
} NS_SWIFT_NAME(WatchWorkoutState);

/// What a workout told: a stop, moving off, a lap, the start again (wearable::WorkoutSession::Event).
typedef NS_ENUM(NSInteger, MWMWatchWorkoutEventType) {
  MWMWatchWorkoutEventTypePaused,
  MWMWatchWorkoutEventTypeResumed,
  MWMWatchWorkoutEventTypeLap,
  MWMWatchWorkoutEventTypeBackAtStart,
  /// A pause the GPS's silence began, taken back: no stop after all; going on with no tap.
  MWMWatchWorkoutEventTypeWithdrawn,
} NS_SWIFT_NAME(WatchWorkoutEventType);

NS_SWIFT_NAME(WatchWorkoutEvent)
@interface MWMWatchWorkoutEvent : NSObject
@property(nonatomic, readonly) MWMWatchWorkoutEventType type;
/// By the user: a pause or a lap by hand.
@property(nonatomic, readonly) BOOL byUser;
/// The lap that ended; nil for the other events.
@property(nonatomic, readonly, nullable) MWMWatchLap * lap;
/// A resume that ends a pause held back from Health while provisional (pauseProvisional): it was a stop after all,
/// from this date to `date`. Health takes the pair then. Nil for the other events.
@property(nonatomic, readonly, nullable) NSDate * settledSince;
/// When the event took effect, as the core dates it.
@property(nonatomic, readonly) NSDate * date;
- (instancetype)init NS_UNAVAILABLE;
@end

/// A workout at a moment: its state, times and values, unknown ones nil.
NS_SWIFT_NAME(WatchWorkoutSnapshot)
@interface MWMWatchWorkoutSnapshot : NSObject
@property(nonatomic, readonly) MWMWatchWorkoutState state;
@property(nonatomic, readonly) double movingSeconds;
/// What the screens show of the moving time: never less than shown before, so that a stop dated back does not make it
/// run backwards (wearable::WorkoutSession::Snapshot::m_shownMovingSeconds).
@property(nonatomic, readonly) double shownMovingSeconds;
@property(nonatomic, readonly) double totalSeconds;
@property(nonatomic, readonly) double meters;
/// Meters per second now, smoothed; nil when not known (no recent position).
@property(nonatomic, readonly, nullable) NSNumber * currentSpeed;
/// Meters per second over the moving time, as the summary; nil in the first seconds.
@property(nonatomic, readonly, nullable) NSNumber * averageSpeed;
/// No position for a while: the values and the guidance are not current; a stop may be the GPS's, not the user's.
@property(nonatomic, readonly) BOOL positionLost;
/// Moving by the workout's own stop, not stopped by the silence and not lost: the arrow of the way while navigating.
@property(nonatomic, readonly) BOOL isMoving;
@property(nonatomic, readonly, nullable) NSNumber * altitude;
@property(nonatomic, readonly, nullable) NSNumber * ascent;
@property(nonatomic, readonly, nullable) NSNumber * descent;
- (instancetype)init NS_UNAVAILABLE;
@end

/// A sample of a workout for its charts: the moving time, the way, the height and the heart rate.
NS_SWIFT_NAME(WatchWorkoutSample)
@interface MWMWatchWorkoutSample : NSObject
@property(nonatomic, readonly) double time;
@property(nonatomic, readonly) double distance;
@property(nonatomic, readonly, nullable) NSNumber * altitude;
@property(nonatomic, readonly, nullable) NSNumber * heartRate;
- (instancetype)init NS_UNAVAILABLE;
@end

/// How a recovered navigation goes on (wearable::ResumeCourse).
NS_SWIFT_NAME(WatchResumeCourse)
@interface MWMWatchResumeCourse : NSObject
/// Built anew by the roads from the user to the finish through the stops left; else `line` is followed.
@property(nonatomic, readonly) BOOL byRoads;
/// By the roads, killed on the approach: through the route's start first; invalid otherwise.
@property(nonatomic, readonly) CLLocationCoordinate2D start;
/// Followed: lat, lon pairs from its first point, with the approach to it or none.
@property(nonatomic, readonly) NSArray<NSNumber *> * line;
@property(nonatomic, readonly) BOOL hasApproach;
- (instancetype)init NS_UNAVAILABLE;
@end

/// A mark dropped on the way (wearable::WorkoutSession::Mark): its number in the outing, from 1.
NS_SWIFT_NAME(WatchMark)
NS_SWIFT_SENDABLE
@interface MWMWatchMark : NSObject
@property(nonatomic, readonly) NSInteger number;
@property(nonatomic, readonly) CLLocationCoordinate2D coordinate;
@property(nonatomic, readonly) NSDate * date;
/// Dropped while the position is lost: it is placed at the next one, `coordinate` is the last known till then.
@property(nonatomic, readonly) BOOL isWaiting;
- (instancetype)init NS_UNAVAILABLE;
@end

/// How to go back (wearable::BackMode): along the walked track backwards, or by the router as to any place.
typedef NS_ENUM(NSInteger, MWMWatchBackMode) {
  MWMWatchBackModeTrack,
  MWMWatchBackModeShortest,
} NS_SWIFT_NAME(WatchBackMode);

/// The user's setting (wearable::BackSetting), kept by number: one of the modes, or both offered each time.
typedef NS_ENUM(NSInteger, MWMWatchBackSetting) {
  MWMWatchBackSettingTrack,
  MWMWatchBackSettingShortest,
  MWMWatchBackSettingAsk,
} NS_SWIFT_NAME(WatchBackSetting);

/// One of the ways Back offers (wearable::BackChoice).
NS_SWIFT_NAME(WatchBackChoice)
NS_SWIFT_SENDABLE
@interface MWMWatchBackChoice : NSObject
/// The number of the mark, 0 for the start.
@property(nonatomic, readonly) NSInteger mark;
@property(nonatomic, readonly) MWMWatchBackMode mode;
- (instancetype)initWithMark:(NSInteger)mark mode:(MWMWatchBackMode)mode NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
@end

/// The way back to a mark or the start (wearable::WayBack).
NS_SWIFT_NAME(WatchWayBack)
NS_SWIFT_SENDABLE
@interface MWMWatchWayBack : NSObject
@property(nonatomic, readonly) CLLocationCoordinate2D target;
/// Along the track: lat, lon pairs from its last point; empty by the shortest way, the router then goes to the target.
@property(nonatomic, readonly) NSArray<NSNumber *> * line;
/// The indices of the line's points the way to is not known.
@property(nonatomic, readonly) NSArray<NSNumber *> * breaks;
/// The rest of one followed when the app was killed (wearable::GetResumeWayBack): of the route's line (lat, lon pairs)
/// and its `wayBackBreaks`, both saved, from the progress journaled.
- (instancetype)initWithLine:(NSArray<NSNumber *> *)latLons
                      breaks:(NSArray<NSNumber *> *)breaks
                passedMeters:(double)passedMeters
                        user:(CLLocationCoordinate2D)user NS_SWIFT_NAME(init(resuming:breaks:passedMeters:user:));
- (instancetype)init NS_UNAVAILABLE;
@end

/// How a number of the countdown is felt (wearable::start_countdown::Tap).
typedef NS_ENUM(NSInteger, MWMWatchCountdownTap) {
  MWMWatchCountdownTapNone,
  MWMWatchCountdownTapLight,
  MWMWatchCountdownTapStrong,
} NS_SWIFT_NAME(WatchCountdownTap);

/// 3, 2, 1 before an outing (wearable::start_countdown::Step).
NS_SWIFT_NAME(WatchCountdownStep)
@interface MWMWatchCountdownStep : NSObject
/// Only before an outing the user starts, with the setting on.
+ (BOOL)isNeededWhenOn:(BOOL)isOn
                byUser:(BOOL)isByUser
         outingRunning:(BOOL)isOutingRunning NS_SWIFT_NAME(isNeeded(isOn:isByUser:isOutingRunning:));
/// `seconds` after the beginning, infinity for a start at once; `shown` is the number shown before, 0 for none.
- (instancetype)initWithSeconds:(double)seconds shown:(NSInteger)shown NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
/// To show, 0: the outing begins.
@property(nonatomic, readonly) NSInteger number;
/// Of the ring around the number, from 1 at the first one.
@property(nonatomic, readonly) double ringShare;
@property(nonatomic, readonly) MWMWatchCountdownTap tap;
/// Until the next step.
@property(nonatomic, readonly) double nextSeconds;
@end

/// A workout's state from its inputs (wearable::WorkoutSession): the moving time with auto-pauses, the way,
/// the laps, back at the start, the samples and the live values. Every input is journaled to a file first: a
/// file left by a killed app is the workout to recover, replayed to the state it had. Its times are those of
/// the monotonic clock, which a time sync from the phone does not move. Main thread.
NS_SWIFT_NAME(WatchWorkout)
@interface MWMWatchWorkout : NSObject
/// The kind of a workout by its way of travel (wearable::workout_session::GetKind): by bicycle a ride, on foot a walk;
/// never the map's style.
+ (MWMWatchWorkoutKind)kindForType:(MWMWatchRouteType)type NS_SWIFT_NAME(kind(for:));
/// What a hardware button starts (wearable::workout_session::GetStartKind): the kind last chosen in the recording
/// menu, its number or -1 for none; a walk before any.
+ (MWMWatchWorkoutKind)startKindWithLastChosen:(NSInteger)lastChosen NS_SWIFT_NAME(startKind(lastChosen:));
/// A new workout writing its journal to `journalPath`; `routeId` tells the app what it followed. `autoPause` is the
/// user's setting.
- (instancetype)initWithKind:(MWMWatchWorkoutKind)kind
                        type:(MWMWatchRouteType)type
                   autoPause:(BOOL)autoPause
                      isFree:(BOOL)isFree
                   lapMeters:(double)lapMeters
        distanceFilterMeters:(double)distanceFilterMeters
                     routeId:(NSString *)routeId
                 journalPath:(NSString *)journalPath NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
/// A navigation on the approach to its route's start, not counted: its journal of the header alone, so that a kill
/// there keeps the outing (wearable::WorkoutSession::JournalWaiting). The workout itself begins at the route's start.
+ (BOOL)journalWaitingForKind:(MWMWatchWorkoutKind)kind
                         type:(MWMWatchRouteType)type
                      routeId:(NSString *)routeId
                  journalPath:(NSString *)journalPath NS_SWIFT_NAME(journalWaiting(kind:type:routeId:journalPath:));
/// The workout a killed app left, paused since its last record unless it had ended; nil without a usable journal.
+ (nullable instancetype)recoverFromJournal:(NSString *)journalPath NS_SWIFT_NAME(recover(journalPath:));

@property(nonatomic, readonly) NSString * routeId;
/// As journaled at its start.
@property(nonatomic, readonly) MWMWatchWorkoutKind kind;
/// Recovered from the journal of a navigation still on the approach to its route's start: led on to it.
@property(nonatomic, readonly) BOOL waitsForRoute;
/// Started without a route, as journaled at its start.
@property(nonatomic, readonly) BOOL isFree;
/// Not a recording, nor one since the arrival at a mark (wearable::WorkoutSession::IsNavigation): the recovery
/// question's wording (C0-3), and whether a route is missed.
@property(nonatomic, readonly) BOOL isNavigation;
/// Some way counted: a workout without one begins anew once the start's access questions are answered
/// (wearable::WorkoutSession::HasCountedWay).
@property(nonatomic, readonly) BOOL hasCountedWay;
/// A fast stretch's way is held aside, shown but not yet counted (wearable::WorkoutSession::IsHoldingWay).
@property(nonatomic, readonly) BOOL holdsWay;
/// The laps' length as journaled at its start, 0 for no laps: a recovered workout counts them as it began.
@property(nonatomic, readonly) double lapMeters;
@property(nonatomic, readonly) MWMWatchWorkoutState state;
/// The position with the map's height there for a GPS that does not know its own well (NaN when unknown);
/// `isEarlier`: of a batch, before its newest (wearable::WorkoutSession::OnFix).
- (void)addLocation:(CLLocation *)location
        demAltitude:(double)demAltitude
          isEarlier:(BOOL)isEarlier NS_SWIFT_NAME(add(_:demAltitude:isEarlier:));
- (void)addHeartRate:(double)bpm NS_SWIFT_NAME(add(heartRate:));
/// The barometer's air pressure, Pa, as the altimeter gives it: the height and the climb (wearable::Barometer).
- (void)addPressure:(double)pascals NS_SWIFT_NAME(add(pressure:));
/// The barometer measures: the terrain's height under each position is read for it and told by addTerrain (the offset
/// of the barometer's height; wearable::WorkoutSession::WantsTerrain).
@property(nonatomic, readonly) BOOL wantsTerrain;
/// The terrain's height under the position at these coordinates (the location's), read for it: taken for the last one.
- (void)addTerrain:(double)meters
          latitude:(double)latitude
         longitude:(double)longitude NS_SWIFT_NAME(addTerrain(_:latitude:longitude:));
/// The motion coprocessor: still, or walking, running, riding or driving (a GPS silent while moving is lost, while
/// still it is a stop); nil once its updates stop.
- (void)setMotionStill:(nullable NSNumber *)isStill NS_SWIFT_NAME(setMotion(still:));
/// Meters along the followed route's line, 0 for a new line: a recovered navigation goes on from there.
- (void)setProgress:(double)passedMeters NS_SWIFT_NAME(setProgress(_:));
/// The progress journaled last; nil for none.
@property(nonatomic, readonly, nullable) NSNumber * passedMeters;
/// The guidance reached its route's end: whether the outing ends there; back at a mark it goes on, without the route
/// (wearable::WorkoutSession::OnArrival). `backMark`: the mark's number on a way back, 0 the start, nil for any other
/// route.
- (BOOL)endsAtArrivalWithBackMark:(nullable NSNumber *)backMark NS_SWIFT_NAME(endsAtArrival(backMark:));
/// How a recovered navigation goes on, the core's one decision for both watches (wearable::GetResumeCourse): by the
/// roads built again from the user, as a reroute; a trail or a track from where the user is on it, searched only
/// forward from the progress, with no approach; killed on the approach (`waitsForRoute`), through the route's start or
/// along the whole line again.
+ (MWMWatchResumeCourse *)resumeCourseOfLine:(NSArray<NSNumber *> *)latLons
                                     byRoads:(BOOL)byRoads
                               waitsForRoute:(BOOL)waitsForRoute
                                passedMeters:(double)passedMeters
                                        user:(CLLocationCoordinate2D)user
    NS_SWIFT_NAME(resumeCourse(line:byRoads:waitsForRoute:passedMeters:user:));
/// The phone's route the watch takes over (followed from the watch, or gone on with when the phone is lost): its rest
/// forward from the user's point on it, searched from what the phone had left (`metersLeft`, negative when not known)
/// or else from its start; entered there with no approach, started at once (wearable::phone_route::GetHandOverLine).
+ (NSArray<NSNumber *> *)handOverLineOfLine:(NSArray<NSNumber *> *)latLons
                                 metersLeft:(double)metersLeft
                                       user:(CLLocationCoordinate2D)user
    NS_SWIFT_NAME(handOverLine(line:metersLeft:user:));
/// The power plan's distance filter now, and whether the precise GPS rests (coarse positions, none passed on): with
/// each position and whenever the plan changes.
- (void)setDistanceFilter:(double)meters resting:(BOOL)resting NS_SWIFT_NAME(setPowerPlan(distanceFilter:resting:));
/// By the user, journaled: the auto-pause never resumes it, only the user's resume; a recovery keeps it.
- (void)setPaused:(BOOL)paused NS_SWIFT_NAME(setPaused(_:));
/// Paused by the user's `setPaused`, not by itself (the auto-pause, a relaunch's gap before the recovery's question).
@property(nonatomic, readonly) BOOL pausedByUser;
/// Auto-paused by the GPS's silence while the motion says moving, not settled: it may be withdrawn. Health's pause is
/// held back meanwhile, and applied from `pauseStartDate` once settled.
@property(nonatomic, readonly) BOOL pauseProvisional;
/// When the pause under way began, as the core dates it; nil while the workout goes on.
@property(nonatomic, readonly, nullable) NSDate * pauseStartDate;
- (MWMWatchLap *)markLap;
/// A mark at the position shown, also while paused (wearable::WorkoutSession::DropMark): a new one, or the last one
/// when it is at the same spot, `isNew` tells; nil once the workout ended. Invalid coordinates when no position is
/// known yet: the mark waits for it. One that waits is not among `marks` yet.
- (nullable MWMWatchMark *)dropMarkAt:(CLLocationCoordinate2D)coordinate
                                isNew:(nullable BOOL *)isNew NS_SWIFT_NAME(dropMark(at:isNew:));
/// The outing's marks in their order, a recovered outing's too.
@property(nonatomic, readonly) NSArray<MWMWatchMark *> * marks;
/// What Back offers now (wearable::GetBackChoices): empty for no Back at all, one done at once, more the rows of one
/// question.
- (NSArray<MWMWatchBackChoice *> *)backChoicesFor:(MWMWatchBackSetting)setting NS_SWIFT_NAME(backChoices(for:));
/// The way back (wearable::GetWayBack); nil for a mark the outing does not have, or before its first position.
- (nullable MWMWatchWayBack *)wayBackFor:(MWMWatchBackChoice *)choice NS_SWIFT_NAME(wayBack(for:));
- (void)end;
/// The GPS silent: a stop is told by the time. Each second with the screen on, or after `tickDelay`.
- (void)tick;
/// Seconds until the next tick (wearable::WorkoutSession::GetTickDelay): a little after the next change without a
/// position (a stop by the silence, the speed gone, the position lost), at most 30 s; the ticker of both watches.
@property(nonatomic, readonly) NSTimeInterval tickDelay;
- (MWMWatchWorkoutSnapshot *)snapshotAt:(NSDate *)date NS_SWIFT_NAME(snapshot(at:));
/// The outing so far, now, for the arrival's rests (wearable::RestRatio::GetOuting): a provisional pause is no rest.
@property(nonatomic, readonly) MWMWatchOuting * outing;
- (NSArray<MWMWatchWorkoutEvent *> *)takeEvents;

@property(nonatomic, readonly) NSInteger sampleCount;
@property(nonatomic, readonly) NSArray<MWMWatchWorkoutSample *> * samples;
@property(nonatomic, readonly) NSInteger trackCount;
/// The positions kept for the way from `index` on, with their heights and times, for Health's route.
/// The indices of the track's points the way from the point before is not counted to, the first one included: the
/// track breaks there (a jump, a vehicle, a pause by hand), and its length within the stretches is the distance.
@property(nonatomic, readonly) NSArray<NSNumber *> * stretchStarts;
- (NSArray<CLLocation *> *)trackFrom:(NSInteger)index NS_SWIFT_NAME(track(from:));

/// The summary's figures: the start and end, the moving seconds, the meters, the climbs, the heart rate.
@property(nonatomic, readonly) NSDate * startDate;
@property(nonatomic, readonly) NSDate * endDate;
@property(nonatomic, readonly) double pausedSeconds;
@property(nonatomic, readonly, nullable) NSNumber * ascent;
@property(nonatomic, readonly, nullable) NSNumber * descent;
@property(nonatomic, readonly, nullable) NSNumber * averageHeartRate;
@property(nonatomic, readonly, nullable) NSNumber * maxHeartRate;
@property(nonatomic, readonly) NSArray<MWMWatchLap *> * handLaps;
@end

NS_ASSUME_NONNULL_END
