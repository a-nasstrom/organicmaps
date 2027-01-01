#include "wearable/side_panel.hpp"

#include "wearable/navigation_screen.hpp"

#include "platform/distance.hpp"
#include "platform/locale.hpp"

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
  if (input.m_isPositionLost || input.m_isPauseProvisional || input.m_isWaitingToResume)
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

MinimalState GetMinimalState(SidePanelInput const & input, OutingState state, bool isRerouting)
{
  if (isRerouting)
    return MinimalState::Rerouting;
  if (state == OutingState::PositionLost)
    return MinimalState::PositionLost;
  if (auto const & route = input.m_route)
  {
    if (route->m_isWrongWay)
      return MinimalState::WrongWay;
    if (route->m_isOffRoute || route->m_metersToRoute)
      return MinimalState::OffRoute;
  }
  if (state == OutingState::Current)
    return MinimalState::Usual;
  return state == OutingState::AutoPaused ? MinimalState::AutoPaused : MinimalState::Paused;
}
}  // namespace

double GetPanelShare(bool isRound, PanelForm form)
{
  if (form == PanelForm::Minimal)
    return 0;
  return isRound ? kPanelShareRound : kPanelShareRectangular;
}

PanelShow GetPanelShow(MapState const & state)
{
  bool const isPhoneShown = state.m_isPhoneGuiding && (state.m_phase == OutingPhase::Idle || state.m_isStartingAtOnce);
  if (state.m_phase != OutingPhase::Navigating && !state.m_isRecording && !isPhoneShown)
    return PanelShow::Hidden;
  bool const isPlanning = state.m_phase == OutingPhase::Building || state.m_phase == OutingPhase::Preview;
  if (state.m_hasCard || (isPlanning && !isPhoneShown))
    return PanelShow::Mark;
  return PanelShow::Whole;
}

SidePanel GetSidePanel(SidePanelInput const & input)
{
  SidePanel panel;
  panel.m_state = GetState(input);
  if (panel.m_state == OutingState::Current)
  {
    panel.m_heartRate = input.m_heartRate;
    if (input.m_heartRate && input.m_maxHeartRate)
      panel.m_heartZone = workout_metrics::GetZone(*input.m_heartRate, *input.m_maxHeartRate).value_or(0);
  }
  panel.m_isPositionLostTold = input.m_isPositionLost || input.m_isWaitingToResume;
  panel.m_share = GetPanelShare(input.m_isRoundScreen);

  panel.m_main = {Metric::AverageSpeed, input.m_averageSpeed};
  if (input.m_route)
  {
    auto const & route = *input.m_route;
    if (!route.m_isWrongWay)
      panel.m_metersToRoute = route.m_metersToRoute;
    if (route.m_metersToTurn && !route.m_isOffRoute && !route.m_metersToRoute && !route.m_isWrongWay)
    {
      double const meters = *route.m_metersToTurn;
      bool const isHere = meters < kTurnHereMeters;
      // The last position's is not one to act on.
      bool const isEmphasised = (route.m_isTurnDue || isHere) && panel.m_state != OutingState::PositionLost;
      panel.m_turn = {meters, isEmphasised, !isHere};
    }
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
      if (isFinishTold && left.m_value)
        panel.m_turn->m_isDistanceShown = false;
    }
  }
  else
  {
    panel.m_lines = GetKnown({{Metric::Ascent, input.m_ascent}, {Metric::Distance, input.m_metersDone}});
  }

  return panel;
}

MinimalPanel GetMinimalPanel(SidePanelInput const & input, bool isRerouting)
{
  auto const usual = GetSidePanel(input);
  MinimalPanel panel;
  panel.m_state = GetMinimalState(input, usual.m_state, isRerouting);
  panel.m_main = usual.m_main;
  // Not the old route's turn while a new one is built.
  if (usual.m_turn && usual.m_turn->m_isEmphasised && !isRerouting)
  {
    panel.m_turn = usual.m_turn;
    // The finish's too: the number that tells the same distance is not beside it here.
    panel.m_turn->m_isDistanceShown = usual.m_turn->m_meters >= kTurnHereMeters;
  }
  if (panel.m_state == MinimalState::OffRoute)
    panel.m_metersToRoute = usual.m_metersToRoute;
  bool const isDistance = usual.m_main.m_metric == Metric::RemainingDistance;
  panel.m_isSignAlone = panel.m_state == MinimalState::WrongWay ||
                        (panel.m_state != MinimalState::Usual && isDistance && !panel.m_metersToRoute && !panel.m_turn);
  panel.m_progress = usual.m_progress;
  panel.m_share = GetPanelShare(input.m_isRoundScreen, PanelForm::Minimal);
  return panel;
}

std::optional<Look::Color> GetMinimalColor(Look const & look, MinimalState state)
{
  switch (state)
  {
  case MinimalState::Usual: return {};
  case MinimalState::Rerouting:
  case MinimalState::PositionLost: return look.m_accent;
  case MinimalState::WrongWay:
  case MinimalState::OffRoute: return look.m_danger;
  case MinimalState::Paused:
  case MinimalState::AutoPaused: return look.m_pause;
  }
  UNREACHABLE();
}

std::string GetSpeedText(double metersPerSecond, measurement_utils::Units units)
{
  // Where the decimal would round up to 10.0.
  double constexpr kWholeFrom = 9.95;
  double const kmph = measurement_utils::MpsToKmph(metersPerSecond);
  double const speed = units == measurement_utils::Units::Imperial ? measurement_utils::KmphToMiph(kmph) : kmph;
  return measurement_utils::ToStringPrecision(speed, speed < kWholeFrom ? 1 : 0);
}

std::string KeepSign(std::string const & text, std::string_view language)
{
  // Those of the app, "iw" is Java's Hebrew.
  static std::initializer_list<std::string_view> constexpr kFromRight = {"ar", "fa", "he", "iw"};
  if (std::ranges::find(kFromRight, language) == kFromRight.end())
    return text;

  auto const isSign = [](strings::UniChar c) { return c == '-' || c == '+' || c == 0x2212; };
  auto const isSpace = [](strings::UniChar c) { return c == ' ' || c == 0xA0 || c == 0x202F; };
  // The Arabic and Persian ones are of some durations.
  auto const isDigit = [](strings::UniChar c)
  { return (c >= '0' && c <= '9') || (c >= 0x660 && c <= 0x669) || (c >= 0x6F0 && c <= 0x6F9); };
  // Between two digits: of a fraction or of thousands.
  auto const isSeparator = [](strings::UniChar c)
  { return c == '.' || c == ',' || c == 0x66B || c == 0x66C || c == 0xA0 || c == 0x202F; };

  auto const chars = strings::MakeUniString(text);
  size_t const size = chars.size();
  for (size_t begin = 0; begin + 1 < size; ++begin)
  {
    if (!isSign(chars[begin]) || !isDigit(chars[begin + 1]) || (begin > 0 && !isSpace(chars[begin - 1])))
      continue;
    size_t end = begin + 2;
    while (end < size &&
           (isDigit(chars[end]) || (isSeparator(chars[end]) && end + 1 < size && isDigit(chars[end + 1]))))
      ++end;
    auto const part = [&chars](size_t from, size_t to)
    { return strings::ToUtf8({chars.begin() + from, chars.begin() + to}); };
    return part(0, begin) + "\u2066" + part(begin, end) + "\u2069" + part(end, size);
  }
  return text;
}

std::string KeepSign(std::string const & text)
{
  return KeepSign(text, platform::GetCurrentLocale().m_language);
}

std::string GetHeightText(double meters)
{
  return KeepSign(platform::Distance::FormatAltitude(meters));
}

std::string GetArrivalText(time_t arrival, int32_t utcOffsetSeconds, bool is24Hours)
{
  auto const minutes = (static_cast<int64_t>(arrival) + utcOffsetSeconds) / 60;
  auto hours = minutes / 60 % 24;
  if (!is24Hours)
    hours = hours % 12 == 0 ? 12 : hours % 12;
  return std::to_string(hours) + ":" + strings::to_string_width(minutes % 60, 2);
}

Notice GetNotice(std::vector<Notice> const & waiting, std::optional<SidePanel::Turn> const & turn, bool isStopAsked)
{
  auto const leadsBack = [](Notice n)
  { return n == Notice::Rerouting || n == Notice::WrongWay || n == Notice::OffRoute; };
  auto notice = Notice::None;
  for (auto const w : waiting)
    if (w != Notice::None && !(isStopAsked && leadsBack(w)) && (notice == Notice::None || w < notice))
      notice = w;
  if (notice > Notice::OffRoute && turn && turn->m_isEmphasised)
    return Notice::None;
  return notice;
}

bool TellsMark(Notice notice, bool isMarkWaiting)
{
  return notice == Notice::Mark || (notice == Notice::PositionLost && isMarkWaiting);
}

std::string DebugPrint(OutingPhase phase)
{
  switch (phase)
  {
  case OutingPhase::Idle: return "Idle";
  case OutingPhase::Building: return "Building";
  case OutingPhase::Preview: return "Preview";
  case OutingPhase::Navigating: return "Navigating";
  }
  UNREACHABLE();
}

std::string DebugPrint(PanelShow show)
{
  switch (show)
  {
  case PanelShow::Hidden: return "Hidden";
  case PanelShow::Whole: return "Whole";
  case PanelShow::Mark: return "Mark";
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

std::string DebugPrint(PanelForm form)
{
  switch (form)
  {
  case PanelForm::Usual: return "Usual";
  case PanelForm::Minimal: return "Minimal";
  }
  UNREACHABLE();
}

std::string DebugPrint(MinimalState state)
{
  switch (state)
  {
  case MinimalState::Usual: return "Usual";
  case MinimalState::Rerouting: return "Rerouting";
  case MinimalState::PositionLost: return "PositionLost";
  case MinimalState::WrongWay: return "WrongWay";
  case MinimalState::OffRoute: return "OffRoute";
  case MinimalState::Paused: return "Paused";
  case MinimalState::AutoPaused: return "AutoPaused";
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
  case Notice::PointReached: return "PointReached";
  case Notice::OnTrail: return "OnTrail";
  case Notice::Lap: return "Lap";
  case Notice::Mark: return "Mark";
  case Notice::Daylight: return "Daylight";
  case Notice::PlaceAhead: return "PlaceAhead";
  }
  UNREACHABLE();
}
}  // namespace wearable::screen
