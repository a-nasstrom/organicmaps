#import "MWMWatchPosition.h"

#import "MWMWatchWorkout+Core.h"

#include "wearable/look.hpp"
#include "wearable/navigation_screen.hpp"
#include "wearable/position_heading.hpp"
#include "wearable/position_mark.hpp"
#include "wearable/screen_lists.hpp"

#include <algorithm>
#include <optional>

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

// The Swift enums follow the core's by number.
static_assert(MWMWatchMenuEntrySettings == static_cast<NSInteger>(wearable::screen::MenuEntry::Settings));
static_assert(MWMWatchSettingsRowVersion == static_cast<NSInteger>(wearable::screen::SettingsRow::Version));
static_assert(MWMWatchSettingsRowZoomButtons == static_cast<NSInteger>(wearable::screen::SettingsRow::ZoomButtons));
static_assert(MWMWatchCardLap == static_cast<NSInteger>(wearable::screen::Card::Lap));
static_assert(MWMWatchPageControls == static_cast<NSInteger>(wearable::screen::Page::Controls));
static_assert(MWMWatchPageHeartRate == static_cast<NSInteger>(wearable::screen::Page::HeartRate));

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
                            isRecording:(BOOL)isRecording
                            hasPosition:(BOOL)hasPosition
{
  return Numbers(wearable::screen::GetMenu({.m_isActive = static_cast<bool>(isActive),
                                            .m_hasPhoneRoute = static_cast<bool>(hasPhoneRoute),
                                            .m_isRecording = static_cast<bool>(isRecording),
                                            .m_hasPosition = static_cast<bool>(hasPosition)}));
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
                              elevation:(BOOL)hasElevation
                              heartRate:(BOOL)hasHeartRate
                               controls:(BOOL)hasControls
{
  return Numbers(wearable::screen::GetPages({.m_hasAhead = static_cast<bool>(hasAhead),
                                             .m_hasMoreFields = static_cast<bool>(hasMoreFields),
                                             .m_hasElevation = static_cast<bool>(hasElevation),
                                             .m_hasHeartRate = static_cast<bool>(hasHeartRate),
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

static_assert(MWMWatchViewRoadster + 1 == static_cast<NSInteger>(wearable::View::Count));
// A color added to the core's look is added here too.
static_assert(wearable::kLookColorsCount == 31);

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
    _progressDone = look.m_progressDone;
    _progressLeft = look.m_progressLeft;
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

+ (MWMWatchPositionMark)markInView:(MWMWatchView)view
                            moving:(BOOL)isMoving
                        navigating:(BOOL)isNavigating
                         wayCourse:(double)wayCourse
                           heading:(double)heading
{
  using Kind = wearable::PositionMark::Kind;
  auto const mark =
      wearable::GetPositionMark(static_cast<wearable::View>(view), isMoving, isNavigating, wayCourse, heading);
  return {mark.m_kind != Kind::Dot, mark.m_kind == Kind::PlainArrow, mark.m_angle};
}

+ (double)wayCourse:(double)course routeCourse:(double)routeCourse
{
  return wearable::GetWayCourse(course, routeCourse);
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

+ (BOOL)mayNoticeOverTurn:(double)metersToTurn
{
  return wearable::screen::MayNoticeOverTurn(metersToTurn);
}

@end

@implementation MWMWatchHeading
{
  wearable::PositionHeading _heading;
}

- (void)setCompassFilter:(double)degrees
{
  _heading.SetCompassFilter(degrees);
}

- (void)addCompass:(double)degrees
{
  _heading.OnCompass(degrees, Now());
}

- (void)stopCompass
{
  _heading.StopCompass();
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

- (double)course
{
  _heading.Advance(Now());
  return _heading.GetCourse().value_or(-1);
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

+ (double)turnMap:(MWMWatchMapTurn)turn
          current:(double)current
        wayCourse:(double)wayCourse
             look:(double)look
            force:(BOOL)force
{
  return wearable::TurnMap(static_cast<wearable::MapTurn>(turn), current, wayCourse, look, force);
}

+ (BOOL)isMapTurned:(MWMWatchMapTurn)turn wasTurned:(BOOL)wasTurned wayCourse:(double)wayCourse look:(double)look
{
  return wearable::IsMapTurned(static_cast<wearable::MapTurn>(turn), wasTurned, wayCourse, look);
}

@end
