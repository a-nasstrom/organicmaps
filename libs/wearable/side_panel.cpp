#include "wearable/side_panel.hpp"

#include "wearable/navigation_screen.hpp"

#include "base/assert.hpp"
#include "base/string_utils.hpp"

#include <algorithm>
#include <initializer_list>
#include <iterator>

namespace wearable::screen
{
namespace
{
OutingState GetState(SidePanelInput const & input)
{
  if (input.m_isPositionLost)
    return OutingState::PositionLost;
  if (input.m_isPausedByUser)
    return OutingState::Paused;
  return input.m_isAutoPaused ? OutingState::AutoPaused : OutingState::Current;
}

std::vector<SidePanel::Field> GetKnown(std::initializer_list<SidePanel::Field> fields)
{
  std::vector<SidePanel::Field> known;
  std::copy_if(fields.begin(), fields.end(), std::back_inserter(known),
               [](auto const & field) { return field.m_value.has_value(); });
  return known;
}
}  // namespace

double GetPanelShare(bool isRound)
{
  return isRound ? kPanelShareRound : kPanelShareRectangular;
}

bool HasTwoLines(ScreenSize const & screen, AccentMode mode)
{
  switch (mode)
  {
  case AccentMode::ByScreen:
    return screen.m_height >= (screen.m_isRound ? kMinTwoLinesHeightRound : kMinTwoLinesHeightRectangular);
  case AccentMode::Always: return true;
  case AccentMode::Never: return false;
  }
  UNREACHABLE();
}

SidePanel GetSidePanel(SidePanelInput const & input)
{
  SidePanel panel;
  panel.m_state = GetState(input);
  if (panel.m_state == OutingState::Current)
    panel.m_heartRate = input.m_heartRate;
  panel.m_isMainDimmed = input.m_isPausedByUser || input.m_isAutoPaused;
  panel.m_share = GetPanelShare(input.m_screen.m_isRound);

  panel.m_main = {Metric::AverageSpeed, input.m_averageSpeed};
  if (input.m_route)
  {
    auto const & route = *input.m_route;
    if (route.m_metersToTurn && !route.m_isOffRoute && !route.m_isWrongWay)
      panel.m_turn = {*route.m_metersToTurn, route.m_isTurnDue && panel.m_state != OutingState::PositionLost};
    panel.m_isToStart = route.m_isOnApproach;
    if (route.m_completion)
      panel.m_progress = std::clamp(*route.m_completion, 0.0, 1.0);

    SidePanel::Field const left{Metric::RemainingDistance, route.m_metersLeft};
    SidePanel::Field const arrival{Metric::Arrival, route.m_arrivalSeconds};
    SidePanel::Field const climb{Metric::RemainingAscent,
                                 route.m_isOnApproach ? std::optional<double>() : route.m_ascentLeft};
    // The distance to the finish once: under its sign, or in the large number.
    bool const isFinishTold = panel.m_turn && route.m_isTurnFinish;
    if (input.m_isRecording)
    {
      panel.m_lines = GetKnown({climb, isFinishTold ? arrival : left});
    }
    else
    {
      panel.m_main = left;
      panel.m_lines = GetKnown({climb, arrival});
      if (isFinishTold)
        panel.m_turn->m_isDistanceShown = !left.m_value;
    }
  }
  else
  {
    panel.m_lines = GetKnown({{Metric::Ascent, input.m_ascent}, {Metric::Distance, input.m_metersDone}});
  }

  if (panel.m_lines.size() > 1 && !HasTwoLines(input.m_screen, input.m_accentMode))
    panel.m_lines.erase(panel.m_lines.begin());
  return panel;
}

std::string GetSpeedText(double metersPerSecond, measurement_utils::Units units)
{
  // Where the decimal would round up to 10.0.
  double constexpr kWholeFrom = 9.95;
  double const kmph = measurement_utils::MpsToKmph(metersPerSecond);
  double const speed = units == measurement_utils::Units::Imperial ? measurement_utils::KmphToMiph(kmph) : kmph;
  return measurement_utils::ToStringPrecision(speed, speed < kWholeFrom ? 1 : 0);
}

std::string GetArrivalText(time_t arrival, int32_t utcOffsetSeconds, bool is24Hours)
{
  auto const minutes = (static_cast<int64_t>(arrival) + utcOffsetSeconds) / 60;
  auto hours = minutes / 60 % 24;
  if (!is24Hours)
    hours = hours % 12 == 0 ? 12 : hours % 12;
  return std::to_string(hours) + ":" + strings::to_string_width(minutes % 60, 2);
}

Notice GetNotice(std::vector<Notice> const & waiting, std::optional<SidePanel::Turn> const & turn)
{
  auto notice = Notice::None;
  for (auto const w : waiting)
    if (w != Notice::None && (notice == Notice::None || w < notice))
      notice = w;
  if (notice > Notice::OffRoute && turn && turn->m_isEmphasised)
    return Notice::None;
  if (notice >= Notice::Daylight && turn && !MayNoticeOverTurn(turn->m_meters))
    return Notice::None;
  return notice;
}

std::string DebugPrint(AccentMode mode)
{
  switch (mode)
  {
  case AccentMode::ByScreen: return "ByScreen";
  case AccentMode::Always: return "Always";
  case AccentMode::Never: return "Never";
  }
  UNREACHABLE();
}

std::string DebugPrint(OutingState state)
{
  switch (state)
  {
  case OutingState::Current: return "Current";
  case OutingState::PositionLost: return "PositionLost";
  case OutingState::Paused: return "Paused";
  case OutingState::AutoPaused: return "AutoPaused";
  }
  UNREACHABLE();
}

std::string DebugPrint(Notice notice)
{
  switch (notice)
  {
  case Notice::None: return "None";
  case Notice::RouteNotRestored: return "RouteNotRestored";
  case Notice::Rerouting: return "Rerouting";
  case Notice::PositionLost: return "PositionLost";
  case Notice::WrongWay: return "WrongWay";
  case Notice::OffRoute: return "OffRoute";
  case Notice::RouteStart: return "RouteStart";
  case Notice::StopReached: return "StopReached";
  case Notice::Lap: return "Lap";
  case Notice::Daylight: return "Daylight";
  case Notice::PlaceAhead: return "PlaceAhead";
  }
  UNREACHABLE();
}
}  // namespace wearable::screen
