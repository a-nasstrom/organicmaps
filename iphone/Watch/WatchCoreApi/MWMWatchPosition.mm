#import "MWMWatchPosition.h"

#import "MWMWatchWorkout+Core.h"

#include "wearable/glide_picture.hpp"
#include "wearable/look.hpp"
#include "wearable/navigation_screen.hpp"
#include "wearable/pick_point.hpp"
#include "wearable/point_direction.hpp"
#include "wearable/position_heading.hpp"
#include "wearable/position_mark.hpp"
#include "wearable/screen_lists.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <optional>
#include <vector>

namespace
{
double Now()
{
  return NSProcessInfo.processInfo.systemUptime;
}

// A location's time on the uptime's clock: its age before now, never after the last one.
double Seconds(CLLocation * location)
{
  return Now() - std::max(-location.timestamp.timeIntervalSinceNow, 0.0);
}

std::optional<m2::PointD> ToKnownPoint(CLLocationCoordinate2D coordinate)
{
  if (!CLLocationCoordinate2DIsValid(coordinate))
    return {};
  return mercator::FromLatLon(coordinate.latitude, coordinate.longitude);
}

wearable::GlidePicture ToCore(MWMWatchGlidePicture const & picture)
{
  auto const & mark = picture.mark;
  return {.m_center = mercator::FromLatLon(picture.center.latitude, picture.center.longitude),
          .m_zoom = picture.zoom,
          .m_heading = picture.heading,
          .m_tilt = picture.tilt,
          .m_centerOffsetPx = {picture.centerOffsetPx.x, picture.centerOffsetPx.y},
          .m_position = ToKnownPoint(picture.position),
          .m_latestPosition = ToKnownPoint(picture.latestPosition),
          .m_mark = {.m_dotRadius = mark.dotRadius,
                     .m_arrowSize = mark.arrowSize,
                     .m_arrowOffset = mark.arrowOffset,
                     .m_angle = mark.angle,
                     .m_edge = mark.edge},
          .m_accuracyMeters = mark.accuracyMeters,
          .m_isDimmed = static_cast<bool>(picture.isDimmed)};
}

wearable::GlideAim ToCore(MWMWatchGlideAim const & aim)
{
  return {.m_turn = wearable::GetMapTurn(aim.isOuting, aim.isHeadingUp),
          .m_isOuting = static_cast<bool>(aim.isOuting),
          .m_isFollowing = static_cast<bool>(aim.isFollowing),
          .m_isMapTurned = static_cast<bool>(aim.isMapTurned),
          .m_mapHeading = aim.mapHeading,
          .m_routeCourse = aim.routeCourse,
          .m_view = static_cast<wearable::View>(aim.view)};
}

wearable::GlideScreen ToCore(MWMWatchGlideScreen const & screen)
{
  return {.m_sizePx = {screen.size.width, screen.size.height},
          .m_pxPerPoint = screen.pxPerPoint,
          .m_tileSizePx = screen.tileSize};
}
}  // namespace

namespace
{
template <typename T>
NSArray<NSNumber *> * Numbers(std::vector<T> const & values)
{
  NSMutableArray<NSNumber *> * numbers = [NSMutableArray arrayWithCapacity:values.size()];
  for (auto const value : values)
    [numbers addObject:@(static_cast<NSInteger>(value))];
  return numbers;
}
}  // namespace

// The Swift enums follow the core's by number, each entry: two swapped have the same count and the same last one.
#define SAME_NUMBER(objc, core, entry) static_assert(static_cast<NSInteger>(core::entry) == objc##entry)
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, Stop);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, PhoneRoute);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, GoOnWithWatch);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, StopPhone);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, ClearDirection);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, SkipStop);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, StartGroup);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, Record);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, RoundTrip);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, PlaceGroup);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, Search);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, PickPoint);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, Bookmarks);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, Trails);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, MoreGroup);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, History);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, Maps);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, Layers);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, ShareLocation);
SAME_NUMBER(MWMWatchMenuEntry, wearable::screen::MenuEntry, Settings);
SAME_NUMBER(MWMWatchPlaceAction, wearable::screen::PlaceAction, RouteTo);
SAME_NUMBER(MWMWatchPlaceAction, wearable::screen::PlaceAction, RouteFrom);
SAME_NUMBER(MWMWatchPlaceAction, wearable::screen::PlaceAction, AddStop);
SAME_NUMBER(MWMWatchPlaceAction, wearable::screen::PlaceAction, AddDestination);
SAME_NUMBER(MWMWatchPlaceAction, wearable::screen::PlaceAction, RemovePoint);
SAME_NUMBER(MWMWatchPlaceAction, wearable::screen::PlaceAction, Direction);
SAME_NUMBER(MWMWatchPlaceAction, wearable::screen::PlaceAction, ClearDirection);
SAME_NUMBER(MWMWatchPlaceAction, wearable::screen::PlaceAction, AddToMarks);
SAME_NUMBER(MWMWatchPlaceAction, wearable::screen::PlaceAction, RemoveFromMarks);
SAME_NUMBER(MWMWatchPlaceAction, wearable::screen::PlaceAction, ByPoints);
SAME_NUMBER(MWMWatchTapRank, wearable::screen::TapRank, Turn);
SAME_NUMBER(MWMWatchTapRank, wearable::screen::TapRank, Route);
SAME_NUMBER(MWMWatchTapRank, wearable::screen::TapRank, Other);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, MapGroup);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, Appearance);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, StartCountdown);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, Compass);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, AutoZoom);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, ZoomButtons);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, LargeLabels);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, BookmarkNames);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, OutingGroup);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, AutoPause);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, Laps);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, StopConfirmation);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, TurnTaps);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, Voice);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, GpsAccuracy);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, MaxHeartRate);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, RoutingOptions);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, BackLeads);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, OutingScreenGroup);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, Panel);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, SystemGroup);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, Units);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, MobileData);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, HealthConnect);
SAME_NUMBER(MWMWatchSettingsRow, wearable::screen::SettingsRow, Version);
SAME_NUMBER(MWMWatchCard, wearable::screen::Card, Pause);
SAME_NUMBER(MWMWatchCard, wearable::screen::Card, Continue);
SAME_NUMBER(MWMWatchCard, wearable::screen::Card, Mark);
SAME_NUMBER(MWMWatchCard, wearable::screen::Card, Back);
SAME_NUMBER(MWMWatchCard, wearable::screen::Card, Stop);
SAME_NUMBER(MWMWatchCard, wearable::screen::Card, Lap);
SAME_NUMBER(MWMWatchPage, wearable::screen::Page, Controls);
SAME_NUMBER(MWMWatchPage, wearable::screen::Page, Fields);
SAME_NUMBER(MWMWatchPage, wearable::screen::Page, Ahead);
SAME_NUMBER(MWMWatchPage, wearable::screen::Page, MoreFields);
SAME_NUMBER(MWMWatchPage, wearable::screen::Page, Elevation);
SAME_NUMBER(MWMWatchPage, wearable::screen::Page, HeartRate);
SAME_NUMBER(MWMWatchView, wearable::View, Light);
SAME_NUMBER(MWMWatchView, wearable::View, Dark);
SAME_NUMBER(MWMWatchView, wearable::View, NeonBlue);
SAME_NUMBER(MWMWatchView, wearable::View, Roadster);
static_assert(MWMWatchViewRoadster + 1 == static_cast<NSInteger>(wearable::View::Count));
#undef SAME_NUMBER

@implementation MWMWatchCardItem

- (instancetype)initWithCard:(MWMWatchCard)card enabled:(BOOL)isEnabled
{
  self = [super init];
  if (self)
  {
    _card = card;
    _isEnabled = isEnabled;
  }
  return self;
}

@end

@implementation MWMWatchLists

+ (NSArray<NSNumber *> *)menuWhenActive:(BOOL)isActive
                          hasPhoneRoute:(BOOL)hasPhoneRoute
                         isPhoneGuiding:(BOOL)isPhoneGuiding
                            isRecording:(BOOL)isRecording
                            hasPosition:(BOOL)hasPosition
                           hasDirection:(BOOL)hasDirection
{
  return Numbers(wearable::screen::GetMenu({.m_isActive = static_cast<bool>(isActive),
                                            .m_hasPhoneRoute = static_cast<bool>(hasPhoneRoute),
                                            .m_isPhoneGuiding = static_cast<bool>(isPhoneGuiding),
                                            .m_isRecording = static_cast<bool>(isRecording),
                                            .m_hasPosition = static_cast<bool>(hasPosition),
                                            .m_hasDirection = static_cast<bool>(hasDirection)}));
}

+ (NSArray<NSNumber *> *)outingMenuWhenPhoneGuiding:(BOOL)isPhoneGuiding
                                        hasPosition:(BOOL)hasPosition
                                       hasDirection:(BOOL)hasDirection
                                        canSkipStop:(BOOL)canSkipStop
{
  return Numbers(wearable::screen::GetOutingMenu({.m_isPhoneGuiding = static_cast<bool>(isPhoneGuiding),
                                                  .m_hasPosition = static_cast<bool>(hasPosition),
                                                  .m_hasDirection = static_cast<bool>(hasDirection),
                                                  .m_canSkipStop = static_cast<bool>(canSkipStop)}));
}

+ (NSArray<NSNumber *> *)placeActionsInPhase:(MWMWatchOutingPhase)phase
                                   recording:(BOOL)isRecording
                                  alongTrack:(BOOL)isAlongTrack
                                   wantedEnd:(NSNumber *)wantedEnd
                                  routePoint:(BOOL)isRoutePoint
                             directionTarget:(BOOL)isDirectionTarget
                                  phoneRoute:(BOOL)hasPhoneRoute
                                      marked:(BOOL)isMarked
                                    byPoints:(BOOL)canGoByPoints
                                      onPage:(BOOL)isOnPage
{
  auto const end = wantedEnd ? std::optional(static_cast<wearable::RouteEnd>(wantedEnd.intValue)) : std::nullopt;
  return Numbers(wearable::screen::GetPlaceActions({.m_phase = static_cast<wearable::screen::OutingPhase>(phase),
                                                    .m_isRecording = static_cast<bool>(isRecording),
                                                    .m_isAlongTrack = static_cast<bool>(isAlongTrack),
                                                    .m_wantedEnd = end,
                                                    .m_isRoutePoint = static_cast<bool>(isRoutePoint),
                                                    .m_isDirectionTarget = static_cast<bool>(isDirectionTarget),
                                                    .m_hasPhoneRoute = static_cast<bool>(hasPhoneRoute),
                                                    .m_canGoByPoints = static_cast<bool>(canGoByPoints),
                                                    .m_isOnPage = static_cast<bool>(isOnPage),
                                                    .m_isMarked = static_cast<bool>(isMarked)}));
}

+ (NSInteger)indexOfStop:(CLLocation *)stop
                   among:(NSArray<CLLocation *> *)stops
                    from:(CLLocation *)start
                      to:(CLLocation *)finish
{
  auto const point = [](CLLocation * location)
  { return mercator::FromLatLon(location.coordinate.latitude, location.coordinate.longitude); };
  std::vector<m2::PointD> points;
  points.reserve(stops.count);
  for (CLLocation * other in stops)
    points.push_back(point(other));
  return static_cast<NSInteger>(wearable::GetStopIndex(point(start), points, point(finish), point(stop)));
}

+ (NSString *)letterOfStop:(NSUInteger)index startMarked:(BOOL)isStartMarked
{
  return @(wearable::GetStopLetter(index, isStartMarked).c_str());
}

+ (NSArray<NSNumber *> *)settings
{
  return Numbers(wearable::screen::GetSettings(false /* hasHealthConnect */));
}

+ (NSArray<MWMWatchCardItem *> *)cardsOfWorkout:(MWMWatchWorkout *)workout
                                    backSetting:(MWMWatchBackSetting)backSetting
                                     countsLaps:(BOOL)countsLaps
{
  NSMutableArray<MWMWatchCardItem *> * cards = [NSMutableArray array];
  for (auto const & [card, isEnabled] : wearable::screen::GetCards(
           workout ? &workout.session : nullptr, static_cast<wearable::BackSetting>(backSetting), countsLaps))
    [cards addObject:[[MWMWatchCardItem alloc] initWithCard:static_cast<MWMWatchCard>(card) enabled:isEnabled]];
  return cards;
}

+ (NSArray<NSNumber *> *)pagesWithAhead:(BOOL)hasAhead
                             moreFields:(BOOL)hasMoreFields
                           routeHeights:(BOOL)hasRouteHeights
                                heights:(NSUInteger)heights
                             heartRates:(NSUInteger)heartRates
                               controls:(BOOL)hasControls
{
  return Numbers(wearable::screen::GetPages({.m_hasAhead = static_cast<bool>(hasAhead),
                                             .m_hasMoreFields = static_cast<bool>(hasMoreFields),
                                             .m_hasRouteHeights = static_cast<bool>(hasRouteHeights),
                                             .m_heights = heights,
                                             .m_heartRates = heartRates,
                                             .m_hasControls = static_cast<bool>(hasControls)}));
}

+ (NSString *)loopPlace:(NSArray<NSString *> *)stopNames
{
  std::vector<std::string> names;
  for (NSString * name in stopNames)
    names.emplace_back(name.UTF8String);
  return @(wearable::screen::GetLoopPlace(names).c_str());
}

+ (NSArray<NSNumber *> *)loopLengthsByBicycle:(BOOL)isBicycle
{
  return Numbers(wearable::screen::GetLoopLengths(isBicycle));
}

+ (NSInteger)loopLengthByBicycle:(BOOL)isBicycle nearest:(NSInteger)length
{
  return wearable::screen::GetLoopLength(isBicycle, static_cast<int>(length));
}

+ (NSArray<NSNumber *> *)maxHeartRates
{
  return Numbers(wearable::screen::GetMaxHeartRates());
}

@end

// A color added to the core's look is added here too.
static_assert(wearable::kLookColorsCount == 36);

@implementation MWMWatchLook

- (instancetype)initWithView:(MWMWatchView)view
{
  self = [super init];
  if (self)
  {
    auto const & look = wearable::GetLook(static_cast<wearable::View>(view));
    _panel = look.m_panel;
    _panelEdge = look.m_panelEdge;
    _cardSurface = look.m_cardSurface;
    _primaryText = look.m_primaryText;
    _secondaryText = look.m_secondaryText;
    _accent = look.m_accent;
    _action = look.m_action;
    _good = look.m_good;
    _danger = look.m_danger;
    _pause = look.m_pause;
    _heart = look.m_heart;
    _fillText = look.m_fillText;
    _turnArrow = look.m_turnArrow;
    _turnSurface = look.m_turnSurface;
    _noticeText = look.m_noticeText;
    _noticeSurface = look.m_noticeSurface;
    _goodSurface = look.m_goodSurface;
    _warningSurface = look.m_warningSurface;
    _dangerSurface = look.m_dangerSurface;
    _waterSurface = look.m_waterSurface;
    _capsule = look.m_capsule;
    _capsuleText = look.m_capsuleText;
    _badge = look.m_badge;
    _badgeSymbol = look.m_badgeSymbol;
    _route = look.m_route;
    _routeOutline = look.m_routeOutline;
    _approach = look.m_approach;
    _chevron = look.m_chevron;
    _position = look.m_position;
    _positionRim = look.m_positionRim;
    _stop = look.m_stop;
    _stopLetter = look.m_stopLetter;
    _start = look.m_start;
    _progressDone = look.m_progressDone;
    _otherWay = look.m_otherWay;
    _otherWayOutline = look.m_otherWayOutline;
  }
  return self;
}

@end

@implementation MWMWatchPosition
{
  wearable::PositionTracker _tracker;
}

- (instancetype)initWithBicycle:(BOOL)bicycle
{
  self = [super init];
  if (self)
    _tracker.SetBicycle(bicycle);
  return self;
}

- (void)setBicycle:(BOOL)bicycle
{
  _tracker.SetBicycle(bicycle);
}

- (void)setDistanceFilter:(double)meters resting:(BOOL)resting
{
  _tracker.SetPlan(meters, resting, Now());
}

- (void)setMotionStill:(nullable NSNumber *)isStill
{
  _tracker.SetMotion(isStill ? std::optional<bool>(isStill.boolValue) : std::nullopt);
}

- (void)addLocation:(CLLocation *)location
{
  double const seconds = Seconds(location);
  std::optional<double> speed;
  std::optional<double> speedAccuracy;
  if (location.speed >= 0)
    speed = location.speed;
  if (location.speedAccuracy >= 0)
    speedAccuracy = location.speedAccuracy;
  _tracker.OnFix(location.coordinate.latitude, location.coordinate.longitude, seconds, location.horizontalAccuracy,
                 speed, speedAccuracy);
}

- (void)tick
{
  _tracker.Tick(Now());
}

- (BOOL)isMoving
{
  return _tracker.IsMoving(Now());
}

- (BOOL)isLost
{
  return _tracker.IsLost(Now());
}

- (nullable NSDate *)nextChange
{
  double const now = Now();
  auto const next = _tracker.GetNextChange(now);
  return next ? [NSDate dateWithTimeIntervalSinceNow:*next - now] : nil;
}

+ (BOOL)isTurnPanelDue:(double)metersToTurn bicycle:(BOOL)bicycle secondsSinceTold:(double)secondsSinceTold
{
  return wearable::screen::IsTurnPanelDue(metersToTurn, bicycle, secondsSinceTold);
}

+ (double)onceNoticeSeconds
{
  return wearable::screen::kOnceNoticeSeconds;
}

+ (BOOL)isTurnNear:(double)metersToTurn
{
  return wearable::screen::IsTurnNear(metersToTurn);
}

+ (BOOL)mayTellPassingWithMetersToTurn:(double)metersToTurn
                               bicycle:(BOOL)bicycle
                        isTurnPanelDue:(BOOL)isTurnPanelDue
                              isTapped:(BOOL)isTapped
                         isNoticeShown:(BOOL)isNoticeShown
                           isRouteLost:(BOOL)isRouteLost
{
  return wearable::screen::MayTellPassing({.m_metersToTurn = metersToTurn,
                                           .m_isBicycle = bicycle == YES,
                                           .m_isTurnPanelDue = isTurnPanelDue == YES,
                                           .m_isTapped = isTapped == YES,
                                           .m_isNoticeShown = isNoticeShown == YES,
                                           .m_isRouteLost = isRouteLost == YES});
}

+ (double)tapDelayForAsked:(MWMWatchTapRank)asked playing:(MWMWatchTapRank)playing secondsLeft:(double)secondsLeft
{
  using wearable::screen::TapRank;
  return wearable::screen::GetTapDelay(static_cast<TapRank>(asked), static_cast<TapRank>(playing), secondsLeft);
}

+ (BOOL)mayMapTapOpenCardOnOuting:(BOOL)isOnOuting
{
  return wearable::screen::MayMapTapOpenCard(isOnOuting);
}

@end

@interface MWMWatchHeading ()
- (wearable::PositionHeading &)core;
@end

@implementation MWMWatchPositionMarker
{
  wearable::PositionMarker _marker;
}

- (void)aimOnOuting:(BOOL)isOuting
          wayCourse:(double)wayCourse
               look:(double)look
            lastWay:(double)lastWay
          mapTurned:(BOOL)isMapTurned
{
  _marker.Aim(isOuting, wayCourse, look, lastWay, isMapTurned);
}

- (BOOL)setAccuracyOfLocation:(CLLocation *)location
{
  return _marker.SetAccuracy(location.horizontalAccuracy, Seconds(location));
}

+ (double)accuracyRadius:(double)radius screen:(CGSize)size
{
  return wearable::GetAccuracyRadius(radius, size.width, size.height);
}

- (void)step:(double)seconds
{
  _marker.Step(seconds);
}

- (BOOL)isSettled
{
  return _marker.IsSettled();
}

- (MWMWatchPositionMark)markInView:(MWMWatchView)view
{
  auto const mark = _marker.Get(static_cast<wearable::View>(view));
  double const accuracy = mark.m_hasAccuracy ? _marker.GetAccuracyMeters() : 0;
  return {mark.m_dotRadius, mark.m_arrowSize, mark.m_arrowOffset, mark.m_angle, mark.m_edge, accuracy};
}

+ (BOOL)isShiftSeenFrom:(MWMWatchGlidePicture)drawn to:(MWMWatchGlidePicture)next screen:(MWMWatchGlideScreen)screen
{
  return wearable::IsShiftSeen(ToCore(drawn), ToCore(next), ToCore(screen));
}

- (double)pauseAfter:(MWMWatchGlidePicture)next
               drawn:(MWMWatchGlidePicture)drawn
             heading:(MWMWatchHeading *)heading
                 aim:(MWMWatchGlideAim)aim
              screen:(MWMWatchGlideScreen)screen
{
  return wearable::GetGlidePause(ToCore(drawn), ToCore(next), heading.core, _marker, ToCore(aim), Now(),
                                 ToCore(screen));
}

- (void)stepFrom:(NSTimeInterval)start
              to:(NSTimeInterval)end
         heading:(MWMWatchHeading *)heading
             aim:(MWMWatchGlideAim)aim
{
  wearable::StepMark(_marker, heading.core, ToCore(aim), start, end);
}

@end

@implementation MWMWatchHeading
{
  wearable::PositionHeading _heading;
}

- (wearable::PositionHeading &)core
{
  return _heading;
}

- (void)setCompassFilter:(double)degrees
{
  _heading.SetCompassFilter(degrees);
}

- (void)setDistanceFilter:(double)meters
{
  _heading.SetDistanceFilter(meters);
}

- (void)addCompass:(double)degrees
{
  _heading.OnCompass(degrees, Now());
}

- (void)stopCompass
{
  _heading.StopCompass();
}

- (void)setOuting:(BOOL)isOuting
{
  _heading.SetOuting(isOuting);
}

- (void)setMoving:(BOOL)isMoving
{
  _heading.SetMoving(static_cast<bool>(isMoving), Now());
}

- (void)addLocation:(CLLocation *)location
{
  _heading.OnFix(location.coordinate.latitude, location.coordinate.longitude, location.horizontalAccuracy,
                 location.course, location.speed, Seconds(location));
}

- (double)look
{
  _heading.Advance(Now());
  return _heading.GetLook().value_or(-1);
}

- (double)wayCourseOnRoute:(double)routeCourse
{
  _heading.Advance(Now());
  return _heading.GetWayCourse(routeCourse);
}

- (BOOL)isStillAlong:(double)routeCourse
{
  return _heading.IsStillAlong(routeCourse);
}

- (double)lastWay
{
  return _heading.GetLastWay().value_or(-1);
}

- (double)speed
{
  return _heading.GetSpeed();
}

- (BOOL)isSettled
{
  _heading.Advance(Now());
  return _heading.IsSettled();
}

+ (BOOL)mayTurnMapOnOuting:(BOOL)isOuting usesCompass:(BOOL)usesCompass
{
  return wearable::MayTurnMap(isOuting, usesCompass);
}

+ (double)turnMapOnOuting:(BOOL)isOuting
                headingUp:(BOOL)isHeadingUp
                  current:(double)current
                wayCourse:(double)wayCourse
                     look:(double)look
                    force:(BOOL)force
{
  return wearable::TurnMap(wearable::GetMapTurn(isOuting, isHeadingUp), current, wayCourse, look, force);
}

+ (BOOL)isMapTurnedOnOuting:(BOOL)isOuting
                  headingUp:(BOOL)isHeadingUp
                  wasTurned:(BOOL)wasTurned
                  wayCourse:(double)wayCourse
                       look:(double)look
{
  return wearable::IsMapTurned(wearable::GetMapTurn(isOuting, isHeadingUp), wasTurned, wayCourse, look);
}

+ (NSInteger)compassSideOfNorth:(double)north shown:(NSInteger)side
{
  return wearable::GetCompassSide(north, static_cast<int>(side));
}

+ (NSInteger)compassTurnOfNorth:(double)north shown:(NSInteger)turn
{
  return wearable::GetCompassTurn(north, static_cast<int>(turn));
}

@end

@implementation MWMWatchPointDirection
{
  wearable::PointDirection _direction;
}

- (instancetype)initWithSaved:(NSString *)saved
{
  self = [super init];
  if (self && saved != nil)
    _direction = wearable::PointDirection::Restore(saved.UTF8String);
  return self;
}

- (void)setTarget:(CLLocationCoordinate2D)target name:(NSString *)name
{
  _direction.Set({target.latitude, target.longitude}, name.UTF8String);
}

- (void)clear
{
  _direction.Clear();
}

- (CLLocationCoordinate2D)target
{
  auto const & target = _direction.GetTarget();
  return target ? CLLocationCoordinate2DMake(target->m_point.m_lat, target->m_point.m_lon)
                : kCLLocationCoordinate2DInvalid;
}

- (NSString *)name
{
  auto const & target = _direction.GetTarget();
  return target ? @(target->m_name.c_str()) : @"";
}

- (NSString *)saved
{
  return @(_direction.Save().c_str());
}

- (BOOL)onPosition:(CLLocationCoordinate2D)position
{
  return _direction.OnPosition({position.latitude, position.longitude});
}

- (NSString *)distanceFrom:(CLLocationCoordinate2D)position
{
  return @(_direction.GetDistance({position.latitude, position.longitude}).c_str());
}

@end
