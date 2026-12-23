#include "wearable/side_panel.hpp"

#include "wearable/navigation_screen.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <initializer_list>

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

std::optional<SidePanel::Field> FirstKnown(std::initializer_list<SidePanel::Field> fields)
{
  for (auto const & field : fields)
    if (field.m_value)
      return field;
  return {};
}
}  // namespace

double GetPanelShare(bool isRound)
{
  return isRound ? kPanelShareRound : kPanelShareRectangular;
}

bool ShowsAccent(ScreenSize const & screen, AccentMode mode)
{
  switch (mode)
  {
  case AccentMode::ByScreen:
    return screen.m_height >= (screen.m_isRound ? kMinAccentHeightRound : kMinAccentHeightRectangular);
  case AccentMode::Always: return true;
  case AccentMode::Never: return false;
  }
  UNREACHABLE();
}

SidePanel GetSidePanel(SidePanelInput const & input)
{
  bool const isRide = input.m_kind == WorkoutKind::Ride;
  SidePanel panel;
  panel.m_state = GetState(input);
  if (panel.m_state == OutingState::Current)
    panel.m_heartRate = input.m_heartRate;
  panel.m_isMainDimmed = input.m_isPausedByUser || input.m_isAutoPaused;
  panel.m_share = GetPanelShare(input.m_screen.m_isRound);

  std::optional<SidePanel::Field> accent;
  if (input.m_route)
  {
    auto const & route = *input.m_route;
    if (route.m_metersToTurn && !route.m_isOffRoute && !route.m_isWrongWay)
      panel.m_turn = {*route.m_metersToTurn, route.m_isTurnDue && panel.m_state != OutingState::PositionLost};
    panel.m_isToStart = route.m_isOnApproach;
    if (route.m_completion)
      panel.m_progress = std::clamp(*route.m_completion, 0.0, 1.0);

    SidePanel::Field const left{Metric::RemainingDistance, route.m_metersLeft};
    if (isRide && !input.m_isRecording)
    {
      panel.m_main = left;
    }
    else if (isRide)
    {
      panel.m_main = {Metric::CurrentSpeed, input.m_speed};
      accent = FirstKnown({left});
    }
    else
    {
      panel.m_main = left;
      accent =
          FirstKnown({{Metric::RemainingAscent, route.m_isOnApproach ? std::optional<double>() : route.m_ascentLeft},
                      {Metric::Arrival, route.m_arrivalSeconds}});
    }
  }
  else if (isRide)
  {
    panel.m_main = {Metric::CurrentSpeed, input.m_speed};
    accent = FirstKnown({{Metric::Distance, input.m_metersDone}});
  }
  else
  {
    panel.m_main = {Metric::Distance, input.m_metersDone};
    accent = FirstKnown({{Metric::Ascent, input.m_ascent}});
  }

  if (ShowsAccent(input.m_screen, input.m_accentMode))
    panel.m_accent = accent;
  return panel;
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
