#import "MWMWatchSidePanel.h"

#include "wearable/side_panel.hpp"

#include "platform/measurement_utils.hpp"

#include <optional>
#include <vector>

// The Swift enums follow the core's by number.
static_assert(MWMWatchAccentModeNever == static_cast<NSInteger>(wearable::screen::AccentMode::Never));
static_assert(MWMWatchOutingStateAutoPaused == static_cast<NSInteger>(wearable::screen::OutingState::AutoPaused));
static_assert(MWMWatchNoticeOffRoute == static_cast<NSInteger>(wearable::screen::Notice::OffRoute));
static_assert(MWMWatchNoticePlaceAhead == static_cast<NSInteger>(wearable::screen::Notice::PlaceAhead));
static_assert(MWMWatchMetricRemainingAscent + 1 == static_cast<NSInteger>(wearable::Metric::Count));
static_assert(MWMWatchWorkoutKindRide == static_cast<NSInteger>(wearable::WorkoutKind::Ride));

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
    wearable::screen::SidePanelInput core;
    core.m_kind = static_cast<wearable::WorkoutKind>(input.kind);
    core.m_screen = {input.screenSize.width, input.screenSize.height, static_cast<bool>(input.isRound)};
    core.m_accentMode = static_cast<wearable::screen::AccentMode>(input.accentMode);
    core.m_heartRate = side_panel_bridge::Known(input.heartRate);
    core.m_metersDone = side_panel_bridge::Known(input.metersDone);
    core.m_ascent = side_panel_bridge::Known(input.ascent);
    core.m_averageSpeed = side_panel_bridge::Known(input.averageSpeed);
    core.m_isPositionLost = input.isPositionLost;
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
      route.m_isWrongWay = from.isWrongWay;
      route.m_isOnApproach = from.isOnApproach;
      route.m_metersLeft = side_panel_bridge::Known(from.metersLeft);
      route.m_ascentLeft = side_panel_bridge::Known(from.ascentLeft);
      route.m_arrivalSeconds = side_panel_bridge::Known(from.arrivalSeconds);
      route.m_completion = side_panel_bridge::Known(from.completion);
    }

    auto const panel = wearable::screen::GetSidePanel(core);
    _state = static_cast<MWMWatchOutingState>(panel.m_state);
    _heartRate = side_panel_bridge::ToNumber(panel.m_heartRate);
    if (panel.m_turn)
      _turn = [[MWMWatchPanelTurn alloc] initWithMeters:panel.m_turn->m_meters
                                             emphasised:panel.m_turn->m_isEmphasised
                                          distanceShown:panel.m_turn->m_isDistanceShown];
    _mainField = [[MWMWatchPanelField alloc] initWithField:panel.m_main];
    NSMutableArray<MWMWatchPanelField *> * lines = [NSMutableArray array];
    for (auto const & line : panel.m_lines)
      [lines addObject:[[MWMWatchPanelField alloc] initWithField:line]];
    _lines = lines;
    _isMainDimmed = panel.m_isMainDimmed;
    _isToStart = panel.m_isToStart;
    _progress = side_panel_bridge::ToNumber(panel.m_progress);
    _share = panel.m_share;
  }
  return self;
}

+ (NSString *)speedText:(double)metersPerSecond
{
  return @(wearable::screen::GetSpeedText(metersPerSecond, measurement_utils::GetMeasurementUnits()).c_str());
}

+ (NSString *)arrivalText:(NSDate *)arrival is24Hours:(BOOL)is24Hours
{
  auto const offset = static_cast<int32_t>([NSTimeZone.localTimeZone secondsFromGMTForDate:arrival]);
  auto const seconds = static_cast<time_t>(arrival.timeIntervalSince1970);
  return @(wearable::screen::GetArrivalText(seconds, offset, is24Hours).c_str());
}

+ (MWMWatchNotice)noticeOfWaiting:(NSArray<NSNumber *> *)waiting turn:(MWMWatchPanelTurn *)turn
{
  std::vector<wearable::screen::Notice> notices;
  for (NSNumber * number in waiting)
    notices.push_back(static_cast<wearable::screen::Notice>(number.integerValue));
  std::optional<wearable::screen::SidePanel::Turn> panelTurn;
  if (turn)
    panelTurn = wearable::screen::SidePanel::Turn{turn.meters, static_cast<bool>(turn.isEmphasised)};
  return static_cast<MWMWatchNotice>(wearable::screen::GetNotice(notices, panelTurn));
}

@end
