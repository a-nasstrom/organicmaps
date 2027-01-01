#import "MWMWatchSidePanel.h"

#import "MWMWatchWorkout+Core.h"

#include "wearable/side_panel.hpp"

#include "platform/measurement_utils.hpp"

#include <optional>
#include <vector>

// The Swift enums follow the core's by number, each entry: two swapped have the same count and the same last one.
#define SAME_NUMBER(objc, core, entry) static_assert(static_cast<NSInteger>(core::entry) == objc##entry)
SAME_NUMBER(MWMWatchOutingPhase, wearable::screen::OutingPhase, Idle);
SAME_NUMBER(MWMWatchOutingPhase, wearable::screen::OutingPhase, Building);
SAME_NUMBER(MWMWatchOutingPhase, wearable::screen::OutingPhase, Preview);
SAME_NUMBER(MWMWatchOutingPhase, wearable::screen::OutingPhase, Navigating);
SAME_NUMBER(MWMWatchPanelShow, wearable::screen::PanelShow, Hidden);
SAME_NUMBER(MWMWatchPanelShow, wearable::screen::PanelShow, Whole);
SAME_NUMBER(MWMWatchPanelShow, wearable::screen::PanelShow, Mark);
SAME_NUMBER(MWMWatchOutingState, wearable::screen::OutingState, Current);
SAME_NUMBER(MWMWatchOutingState, wearable::screen::OutingState, PositionLost);
SAME_NUMBER(MWMWatchOutingState, wearable::screen::OutingState, Paused);
SAME_NUMBER(MWMWatchOutingState, wearable::screen::OutingState, AutoPaused);
SAME_NUMBER(MWMWatchPanelForm, wearable::screen::PanelForm, Usual);
SAME_NUMBER(MWMWatchPanelForm, wearable::screen::PanelForm, Minimal);
SAME_NUMBER(MWMWatchMinimalState, wearable::screen::MinimalState, Usual);
SAME_NUMBER(MWMWatchMinimalState, wearable::screen::MinimalState, Rerouting);
SAME_NUMBER(MWMWatchMinimalState, wearable::screen::MinimalState, PositionLost);
SAME_NUMBER(MWMWatchMinimalState, wearable::screen::MinimalState, WrongWay);
SAME_NUMBER(MWMWatchMinimalState, wearable::screen::MinimalState, OffRoute);
SAME_NUMBER(MWMWatchMinimalState, wearable::screen::MinimalState, Paused);
SAME_NUMBER(MWMWatchMinimalState, wearable::screen::MinimalState, AutoPaused);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, None);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, RouteNotRestored);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, Rerouting);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, PositionLost);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, WrongWay);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, OffRoute);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, RouteStart);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, StopReached);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, PointReached);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, OnTrail);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, Lap);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, Mark);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, Daylight);
SAME_NUMBER(MWMWatchNotice, wearable::screen::Notice, PlaceAhead);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, ElapsedTime);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, Distance);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, CurrentPace);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, AveragePace);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, CurrentSpeed);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, AverageSpeed);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, HeartRate);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, HeartRateZone);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, Ascent);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, Altitude);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, Energy);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, Steps);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, RemainingDistance);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, RemainingTime);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, Arrival);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, ClockTime);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, TimeToSunset);
SAME_NUMBER(MWMWatchMetric, wearable::Metric, RemainingAscent);
static_assert(MWMWatchMetricRemainingAscent + 1 == static_cast<NSInteger>(wearable::Metric::Count));
#undef SAME_NUMBER

// Named: the host's tests build this file in one unit with the other bridges.
namespace side_panel_bridge
{
std::optional<double> Known(NSNumber * number)
{
  return number ? std::optional<double>(number.doubleValue) : std::nullopt;
}

NSNumber * ToNumber(std::optional<double> const & value)
{
  return value ? @(*value) : nil;
}

wearable::screen::SidePanelInput ToCore(MWMWatchSidePanelInput * input)
{
  wearable::screen::SidePanelInput core;
  core.m_isRoundScreen = input.isRound;
  core.m_heartRate = side_panel_bridge::Known(input.heartRate);
  core.m_maxHeartRate = side_panel_bridge::Known(input.maxHeartRate);
  core.m_metersDone = side_panel_bridge::Known(input.metersDone);
  core.m_ascent = side_panel_bridge::Known(input.ascent);
  core.m_averageSpeed = side_panel_bridge::Known(input.averageSpeed);
  core.m_isPositionLost = input.isPositionLost;
  core.m_isPauseProvisional = input.isPauseProvisional;
  core.m_isWaitingToResume = input.isWaitingToResume;
  core.m_isPausedByUser = input.isPausedByUser;
  core.m_isAutoPaused = input.isAutoPaused;
  core.m_isRecording = input.isRecording;
  if (MWMWatchFollowedRoute * from = input.route)
  {
    auto & route = core.m_route.emplace();
    route.m_metersToTurn = side_panel_bridge::Known(from.metersToTurn);
    route.m_isTurnFinish = from.isTurnFinish;
    route.m_isTurnDue = from.isTurnDue;
    route.m_isOffRoute = from.isOffRoute;
    route.m_metersToRoute = side_panel_bridge::Known(from.metersToRoute);
    route.m_isWrongWay = from.isWrongWay;
    route.m_isOnApproach = from.isOnApproach;
    route.m_metersLeft = side_panel_bridge::Known(from.metersLeft);
    route.m_ascentLeft = side_panel_bridge::Known(from.ascentLeft);
    route.m_arrivalSeconds = side_panel_bridge::Known(from.arrivalSeconds);
    route.m_completion = side_panel_bridge::Known(from.completion);
  }
  return core;
}
}  // namespace side_panel_bridge

@implementation MWMWatchFollowedRoute
@end

@implementation MWMWatchSidePanelInput

- (instancetype)init
{
  self = [super init];
  if (self)
    _isRecording = YES;
  return self;
}

@end

@implementation MWMWatchPanelTurn

- (instancetype)initWithMeters:(double)meters emphasised:(BOOL)isEmphasised distanceShown:(BOOL)isDistanceShown
{
  self = [super init];
  if (self)
  {
    _meters = meters;
    _isEmphasised = isEmphasised;
    _isDistanceShown = isDistanceShown;
  }
  return self;
}

@end

@implementation MWMWatchPanelField

- (instancetype)initWithField:(wearable::screen::SidePanel::Field const &)field
{
  self = [super init];
  if (self)
  {
    _metric = static_cast<MWMWatchMetric>(field.m_metric);
    _value = side_panel_bridge::ToNumber(field.m_value);
  }
  return self;
}

@end

@implementation MWMWatchSidePanel

- (instancetype)initWithInput:(MWMWatchSidePanelInput *)input
{
  self = [super init];
  if (self)
  {
    auto const panel = wearable::screen::GetSidePanel(side_panel_bridge::ToCore(input));
    _state = static_cast<MWMWatchOutingState>(panel.m_state);
    _heartRate = side_panel_bridge::ToNumber(panel.m_heartRate);
    _heartZone = panel.m_heartZone ? @(*panel.m_heartZone) : nil;
    _isPositionLostTold = panel.m_isPositionLostTold;
    if (panel.m_turn)
      _turn = [[MWMWatchPanelTurn alloc] initWithMeters:panel.m_turn->m_meters
                                             emphasised:panel.m_turn->m_isEmphasised
                                          distanceShown:panel.m_turn->m_isDistanceShown];
    _metersToRoute = side_panel_bridge::ToNumber(panel.m_metersToRoute);
    _mainField = [[MWMWatchPanelField alloc] initWithField:panel.m_main];
    NSMutableArray<MWMWatchPanelField *> * lines = [NSMutableArray array];
    for (auto const & line : panel.m_lines)
      [lines addObject:[[MWMWatchPanelField alloc] initWithField:line]];
    _lines = lines;
    _isToStart = panel.m_isToStart;
    _progress = side_panel_bridge::ToNumber(panel.m_progress);
    _share = panel.m_share;
  }
  return self;
}

+ (MWMWatchPanelShow)showInPhase:(MWMWatchOutingPhase)phase
                  startingAtOnce:(BOOL)isStartingAtOnce
                       recording:(BOOL)isRecording
                    phoneGuiding:(BOOL)isPhoneGuiding
                         hasCard:(BOOL)hasCard
{
  return static_cast<MWMWatchPanelShow>(
      wearable::screen::GetPanelShow({.m_phase = static_cast<wearable::screen::OutingPhase>(phase),
                                      .m_isStartingAtOnce = static_cast<bool>(isStartingAtOnce),
                                      .m_isRecording = static_cast<bool>(isRecording),
                                      .m_isPhoneGuiding = static_cast<bool>(isPhoneGuiding),
                                      .m_hasCard = static_cast<bool>(hasCard)}));
}

+ (NSString *)speedText:(double)metersPerSecond
{
  return @(wearable::screen::GetSpeedText(metersPerSecond, measurement_utils::GetMeasurementUnits()).c_str());
}

+ (NSString *)climbText:(double)meters
{
  return @(wearable::screen::GetHeightText(meters).c_str());
}

+ (NSString *)signedText:(NSString *)text
{
  return @(wearable::screen::KeepSign(text.UTF8String).c_str());
}

+ (NSString *)arrivalText:(NSDate *)arrival is24Hours:(BOOL)is24Hours
{
  auto const offset = static_cast<int32_t>([NSTimeZone.localTimeZone secondsFromGMTForDate:arrival]);
  auto const seconds = static_cast<time_t>(arrival.timeIntervalSince1970);
  return @(wearable::screen::GetArrivalText(seconds, offset, is24Hours).c_str());
}

+ (MWMWatchNotice)noticeOfWaiting:(NSArray<NSNumber *> *)waiting
                             turn:(MWMWatchPanelTurn *)turn
                        stopAsked:(BOOL)isStopAsked
{
  std::vector<wearable::screen::Notice> notices;
  for (NSNumber * number in waiting)
    notices.push_back(static_cast<wearable::screen::Notice>(number.integerValue));
  std::optional<wearable::screen::SidePanel::Turn> panelTurn;
  if (turn)
    panelTurn = wearable::screen::SidePanel::Turn{turn.meters, static_cast<bool>(turn.isEmphasised)};
  return static_cast<MWMWatchNotice>(wearable::screen::GetNotice(notices, panelTurn, isStopAsked));
}

@end

@implementation MWMWatchWorkout (Notices)

- (NSNumber *)markToTell
{
  auto const & number = self.session.GetMarkToTell();
  return number ? @(*number) : nil;
}

- (NSNumber *)waitingMark
{
  auto const & mark = self.session.GetWaitingMark();
  return mark ? @(mark->m_number) : nil;
}

- (NSNumber *)onNotice:(MWMWatchNotice)notice
{
  return side_panel_bridge::ToNumber(
      [self onMarkTold:wearable::screen::TellsMark(static_cast<wearable::screen::Notice>(notice),
                                                   self.session.IsMarkWaiting())]);
}

@end

@implementation MWMWatchMinimalPanel

- (instancetype)initWithInput:(MWMWatchSidePanelInput *)input rerouting:(BOOL)isRerouting
{
  self = [super init];
  if (self)
  {
    auto const panel = wearable::screen::GetMinimalPanel(side_panel_bridge::ToCore(input), isRerouting);
    _state = static_cast<MWMWatchMinimalState>(panel.m_state);
    _isSignAlone = panel.m_isSignAlone;
    _metersToRoute = side_panel_bridge::ToNumber(panel.m_metersToRoute);
    _mainField = [[MWMWatchPanelField alloc] initWithField:panel.m_main];
    if (panel.m_turn)
      _turn = [[MWMWatchPanelTurn alloc] initWithMeters:panel.m_turn->m_meters
                                             emphasised:panel.m_turn->m_isEmphasised
                                          distanceShown:panel.m_turn->m_isDistanceShown];
    _progress = side_panel_bridge::ToNumber(panel.m_progress);
    _share = panel.m_share;
  }
  return self;
}

+ (uint32_t)colorOfState:(MWMWatchMinimalState)state inView:(MWMWatchView)view
{
  auto const & look = wearable::GetLook(static_cast<wearable::View>(view));
  return wearable::screen::GetMinimalColor(look, static_cast<wearable::screen::MinimalState>(state)).value_or(0);
}

@end
