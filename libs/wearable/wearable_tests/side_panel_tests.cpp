#include "testing/testing.hpp"

#include "wearable/wearable_tests/side_panel_cases.hpp"

#include "wearable/navigation_screen.hpp"
#include "wearable/side_panel.hpp"
#include "wearable/workout_session.hpp"

#include "platform/measurement_utils.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace side_panel_tests
{
using namespace wearable;
using namespace wearable::screen;

// Every value known and told apart from the others.
SidePanelInput Known(bool hasRoute)
{
  SidePanelInput input;
  input.m_heartRate = 131;
  input.m_maxHeartRate = 180;
  input.m_metersDone = 4200;
  input.m_ascent = 310;
  input.m_averageSpeed = 5.5;
  if (hasRoute)
  {
    input.m_route = FollowedRoute();
    input.m_route->m_metersToTurn = 120;
    input.m_route->m_metersLeft = 7800;
    input.m_route->m_ascentLeft = 540;
    input.m_route->m_arrivalSeconds = 9000;
    input.m_route->m_completion = 0.35;
  }
  return input;
}

// Their values are always known.
using Lines = std::vector<std::pair<Metric, double>>;

void TestMain(SidePanel const & panel, Metric metric, std::optional<double> value)
{
  TEST_EQUAL(panel.m_main.m_metric, metric, ());
  TEST_EQUAL(panel.m_main.m_value, value, (metric));
}

void TestLines(SidePanel const & panel, Lines const & lines)
{
  Lines actual;
  for (auto const & line : panel.m_lines)
    actual.emplace_back(line.m_metric, *line.m_value);
  TEST_EQUAL(actual, lines, ());
}

UNIT_TEST(SidePanel_Table)
{
  auto panel = GetSidePanel(Known(true));
  TestMain(panel, Metric::AverageSpeed, 5.5);
  TestLines(panel, {{Metric::RemainingAscent, 540}, {Metric::RemainingDistance, 7800}});
  TEST_EQUAL(panel.m_heartRate, 131, ());
  TEST(panel.m_turn, ());
  TEST_EQUAL(panel.m_turn->m_meters, 120, ());
  TEST(panel.m_turn->m_isDistanceShown, ());
  TEST_EQUAL(panel.m_progress, 0.35, ());

  panel = GetSidePanel(Known(false));
  TestMain(panel, Metric::AverageSpeed, 5.5);
  TestLines(panel, {{Metric::Ascent, 310}, {Metric::Distance, 4200}});
  TEST(!panel.m_turn && !panel.m_progress && !panel.m_isToStart, ());
}

UNIT_TEST(SidePanel_MissingData)
{
  // A line whose value is not known is not there; a climb left of 0 is known.
  auto input = Known(true);
  input.m_route->m_ascentLeft = 0;
  TestLines(GetSidePanel(input), {{Metric::RemainingAscent, 0}, {Metric::RemainingDistance, 7800}});
  input.m_route->m_ascentLeft = {};
  TestLines(GetSidePanel(input), {{Metric::RemainingDistance, 7800}});
  input.m_route->m_metersLeft = {};
  TestLines(GetSidePanel(input), {});
  input = Known(false);
  input.m_ascent = {};
  TestLines(GetSidePanel(input), {{Metric::Distance, 4200}});
  input = Known(false);
  input.m_metersDone = {};
  TestLines(GetSidePanel(input), {{Metric::Ascent, 310}});

  // The large number stays what it is, a dash without its value: the first seconds.
  for (bool const hasRoute : {false, true})
  {
    input = Known(hasRoute);
    input.m_averageSpeed = {};
    TestMain(GetSidePanel(input), Metric::AverageSpeed, {});
  }

  // No reading, no heart; nothing at all known yet.
  input = {};
  input.m_route = FollowedRoute();
  auto const panel = GetSidePanel(input);
  TEST(!panel.m_heartRate && !panel.m_turn && panel.m_lines.empty() && !panel.m_progress, ());
}

UNIT_TEST(SidePanel_Turn)
{
  auto input = Known(true);
  TEST(!GetSidePanel(input).m_turn->m_isEmphasised, ("shown far from it too"));
  input.m_route->m_isTurnDue = true;
  TEST(GetSidePanel(input).m_turn->m_isEmphasised, ());
  // The last position's: shown, not called to act on.
  input.m_isPositionLost = true;
  TEST(!GetSidePanel(input).m_turn->m_isEmphasised, ());
  input.m_isPositionLost = false;
  // Not the one to take.
  input.m_route->m_isOffRoute = true;
  TEST(!GetSidePanel(input).m_turn, ());
  input.m_route->m_isOffRoute = false;
  input.m_route->m_isWrongWay = true;
  TEST(!GetSidePanel(input).m_turn, ());
}

// The turn's place is not left empty off the route, before that is sure either.
UNIT_TEST(SidePanel_OffRoute)
{
  auto input = Known(true);
  TEST(!GetSidePanel(input).m_metersToRoute, ());
  input.m_route->m_metersToRoute = 35;
  for (bool const isSure : {false, true})
  {
    input.m_route->m_isOffRoute = isSure;
    auto const panel = GetSidePanel(input);
    TEST_EQUAL(panel.m_metersToRoute, 35, (isSure));
    TEST(!panel.m_turn, (isSure));
    // The rest stays as it is.
    TestLines(panel, {{Metric::RemainingAscent, 540}, {Metric::RemainingDistance, 7800}});
  }
  // To turn around is told instead.
  input.m_route->m_isWrongWay = true;
  TEST(!GetSidePanel(input).m_metersToRoute && !GetSidePanel(input).m_turn, ());
}

// No "0 m" under the sign: at the turn it is larger, alone.
UNIT_TEST(SidePanel_TurnIsHere)
{
  auto input = Known(true);
  auto const test = [&input](double meters, bool isEmphasised, bool isDistanceShown)
  {
    input.m_route->m_metersToTurn = meters;
    auto const turn = GetSidePanel(input).m_turn;
    TEST_EQUAL(turn->m_isEmphasised, isEmphasised, (meters));
    TEST_EQUAL(turn->m_isDistanceShown, isDistanceShown, (meters));
  };
  test(kTurnHereMeters, false, true);
  // Not told by the voice, as one right after another.
  test(kTurnHereMeters - 0.1, true, false);
  test(0, true, false);
  input.m_route->m_isTurnDue = true;
  test(kTurnHereMeters, true, true);
  test(3, true, false);
  // The finish, its distance not in the large number.
  input.m_route->m_isTurnFinish = true;
  test(3, true, false);
  input.m_isRecording = false;
  input.m_route->m_metersLeft = {};
  test(3, true, false);
  input.m_isPositionLost = true;
  test(3, false, false);
}

// The distance to the finish is in the panel once.
UNIT_TEST(SidePanel_FinishIsTheTurn)
{
  auto input = Known(true);
  input.m_route->m_isTurnFinish = true;
  input.m_route->m_metersToTurn = input.m_route->m_metersLeft;
  auto panel = GetSidePanel(input);
  TEST_EQUAL(panel.m_turn->m_meters, 7800, ());
  TEST(panel.m_turn->m_isDistanceShown, ());
  TestLines(panel, {{Metric::RemainingAscent, 540}, {Metric::Arrival, 9000}});
  // To the route's start too.
  input.m_route->m_isOnApproach = true;
  TestLines(GetSidePanel(input), {{Metric::Arrival, 9000}});
  input.m_route->m_isOnApproach = false;
  // Not told by the turn: off the route it is not shown.
  input.m_route->m_isOffRoute = true;
  TestLines(GetSidePanel(input), {{Metric::RemainingAscent, 540}, {Metric::RemainingDistance, 7800}});
  input.m_route->m_isOffRoute = false;
  input.m_route->m_arrivalSeconds = {};
  TestLines(GetSidePanel(input), {{Metric::RemainingAscent, 540}});

  // Along the phone's route it is the large number: the finish's sign is alone, but where that is a dash.
  input.m_isRecording = false;
  TEST(!GetSidePanel(input).m_turn->m_isDistanceShown, ());
  input.m_route->m_metersLeft = {};
  TEST(GetSidePanel(input).m_turn->m_isDistanceShown, ());
}

UNIT_TEST(SidePanel_SpeedText)
{
  using measurement_utils::ToStringPrecision, measurement_utils::Units;
  auto const metric = [](double kmph) { return GetSpeedText(kmph / 3.6, Units::Metric); };
  TEST_EQUAL(metric(0), ToStringPrecision(0, 1), ());
  TEST_EQUAL(metric(5.54), ToStringPrecision(5.5, 1), ());
  TEST_EQUAL(metric(9.94), ToStringPrecision(9.9, 1), ());
  // Never "10.0".
  TEST_EQUAL(metric(9.96), "10", ());
  TEST_EQUAL(metric(15.4), "15", ());
  TEST_EQUAL(metric(104.6), "105", ());
  // By the number shown: 15 km/h are 9.3 mph.
  TEST_EQUAL(GetSpeedText(15 / 3.6, Units::Imperial), ToStringPrecision(9.3, 1), ());
  TEST_EQUAL(GetSpeedText(20 / 3.6, Units::Imperial), "12", ());
}

UNIT_TEST(SidePanel_KeepSign)
{
  for (std::string const text : {"-48 m", "+4 min", "9:45 +1", "\u22124 \u043C\u0438\u043D"})
    for (auto const language : {"en", "ru", "hy"})
      TEST_EQUAL(KeepSign(text, language), text, ());
  // No sign of a number.
  for (std::string const text : {"", "+", "- 4", "48 \u0645", "12:50+1", "4-3 \u0645", "\u2013 \u0645"})
    TEST_EQUAL(KeepSign(text, "ar"), text, ());

  TEST_EQUAL(KeepSign("-48 \u0645\u062A\u0631", "ar"), "\u2066-48\u2069 \u0645\u062A\u0631", ());
  TEST_EQUAL(KeepSign("\u221215\u05D3\u05E7", "he"), "\u2066\u221215\u2069\u05D3\u05E7", ());
  TEST_EQUAL(KeepSign("\u221215\u05D3\u05E7", "iw"), "\u2066\u221215\u2069\u05D3\u05E7", ());
  // After an arrival's time, with its "AM" and without.
  TEST_EQUAL(KeepSign("9:45 \u0635 +1", "ar"), "9:45 \u0635 \u2066+1\u2069", ());
  TEST_EQUAL(KeepSign("9:45 +1", "he"), "9:45 \u2066+1\u2069", ());
  // A fraction and thousands.
  TEST_EQUAL(KeepSign("+1.2 \u0643\u0645", "ar"), "\u2066+1.2\u2069 \u0643\u0645", ());
  TEST_EQUAL(KeepSign("+\u06F1\u066B\u06F2", "fa"), "\u2066+\u06F1\u066B\u06F2\u2069", ());
  TEST_EQUAL(KeepSign("-1,411 \u0642\u062F\u0645", "ar"), "\u2066-1,411\u2069 \u0642\u062F\u0645", ());
  TEST_EQUAL(KeepSign("-11\u00A0411\u00A0\u0645", "ar"), "\u2066-11\u00A0411\u2069\u00A0\u0645", ());
  TEST_EQUAL(KeepSign("+1.", "ar"), "\u2066+1\u2069.", ());
  // The sign is of the hours alone.
  TEST_EQUAL(KeepSign("+1 \u0633 20 \u062F", "ar"), "\u2066+1\u2069 \u0633 20 \u062F", ());
}

UNIT_TEST(SidePanel_ArrivalText)
{
  time_t constexpr kMidnight = 20'000 * 86'400;
  auto const at = [](int hours, int minutes, bool is24Hours, int32_t offset = 0)
  { return GetArrivalText(kMidnight + hours * 3600 + minutes * 60 + 59, offset, is24Hours); };
  TEST_EQUAL(at(9, 5, true), "9:05", ());
  TEST_EQUAL(at(22, 45, true), "22:45", ());
  TEST_EQUAL(at(22, 45, false), "10:45", ());
  TEST_EQUAL(at(0, 5, true), "0:05", ());
  TEST_EQUAL(at(0, 5, false), "12:05", ());
  TEST_EQUAL(at(12, 0, false), "12:00", ());
  // The local time, also a day before or after.
  TEST_EQUAL(at(23, 30, true, 5 * 3600 + 1800), "5:00", ());
  TEST_EQUAL(at(1, 0, true, -3 * 3600), "22:00", ());
}

UNIT_TEST(SidePanel_Approach)
{
  // To the start: the climb left is the route's, not this way's.
  auto input = Known(true);
  input.m_route->m_isOnApproach = true;
  auto const panel = GetSidePanel(input);
  TEST(panel.m_isToStart, ());
  TestLines(panel, {{Metric::RemainingDistance, 7800}});
}

UNIT_TEST(SidePanel_State)
{
  // The sign is in the heart rate's place while it holds.
  auto const test = [](SidePanelInput const & input, OutingState state, bool isTold)
  {
    auto const panel = GetSidePanel(input);
    TEST_EQUAL(panel.m_state, state, ());
    TEST_EQUAL(panel.m_heartRate.has_value(), state == OutingState::Current, (state));
    TEST_EQUAL(panel.m_heartZone.has_value(), state == OutingState::Current, (state));
    TEST_EQUAL(panel.m_isPositionLostTold, isTold, (state));
  };
  auto input = Known(false);
  test(input, OutingState::Current, false);
  input.m_isAutoPaused = true;
  test(input, OutingState::AutoPaused, false);
  // A pause the GPS's silence began reads as the silence, in no words: a short gap is no notice.
  input.m_isPauseProvisional = true;
  test(input, OutingState::PositionLost, false);
  // Standing still, once the position is lost.
  input.m_isPositionLost = true;
  test(input, OutingState::PositionLost, true);
  input.m_isAutoPaused = input.m_isPauseProvisional = false;
  test(input, OutingState::PositionLost, true);
  input.m_isPositionLost = false;
  input.m_isPausedByUser = true;
  test(input, OutingState::Paused, false);
  // Continue of a recovered navigation: until the first position.
  input.m_isWaitingToResume = true;
  test(input, OutingState::PositionLost, true);
}

UNIT_TEST(SidePanel_HeartZone)
{
  auto input = Known(false);
  auto const test = [&input](double heartRate, std::optional<size_t> zone)
  {
    input.m_heartRate = heartRate;
    auto const panel = GetSidePanel(input);
    TEST_EQUAL(panel.m_heartRate, heartRate, ());
    TEST_EQUAL(panel.m_heartZone, zone, (heartRate));
  };
  test(89, 0);
  test(90, 1);
  test(131, 3);
  test(180, 5);
  input.m_maxHeartRate = {};
  test(131, {});
}

// The panel gives way to the mark while a way to go is chosen or a card lies over it.
UNIT_TEST(SidePanel_Show)
{
  using enum OutingPhase;
  using enum PanelShow;
  auto const test = [](MapState state, PanelShow show)
  {
    TEST_EQUAL(GetPanelShow(state), show, (state.m_phase, state.m_isRecording));
    // A card alone brings no panel, and puts the mark in the place of any.
    state.m_hasCard = true;
    TEST_EQUAL(GetPanelShow(state), show == Hidden ? Hidden : Mark, (state.m_phase, state.m_isRecording));
  };
  test({.m_phase = Idle}, Hidden);
  test({.m_phase = Building}, Hidden);
  test({.m_phase = Preview}, Hidden);
  test({.m_phase = Navigating}, Whole);
  test({.m_phase = Idle, .m_isRecording = true}, Whole);
  test({.m_phase = Building, .m_isRecording = true}, Mark);
  test({.m_phase = Preview, .m_isRecording = true}, Mark);
  test({.m_phase = Navigating, .m_isRecording = true}, Whole);
  // The phone's guidance: not while a route of the watch's own is planned, but for the phone's taken over.
  test({.m_phase = Idle, .m_isPhoneGuiding = true}, Whole);
  test({.m_phase = Building, .m_isPhoneGuiding = true}, Hidden);
  test({.m_phase = Building, .m_isStartingAtOnce = true, .m_isPhoneGuiding = true}, Whole);
  test({.m_phase = Building, .m_isStartingAtOnce = true}, Hidden);
  test({.m_phase = Preview, .m_isPhoneGuiding = true}, Hidden);
  // The same with a recording: a route of the watch's own, one that starts by itself, the phone's taken over.
  test({.m_phase = Idle, .m_isRecording = true, .m_isPhoneGuiding = true}, Whole);
  test({.m_phase = Building, .m_isRecording = true, .m_isPhoneGuiding = true}, Mark);
  test({.m_phase = Preview, .m_isRecording = true, .m_isPhoneGuiding = true}, Mark);
  test({.m_phase = Building, .m_isStartingAtOnce = true, .m_isRecording = true}, Mark);
  test({.m_phase = Building, .m_isStartingAtOnce = true, .m_isRecording = true, .m_isPhoneGuiding = true}, Whole);
}

// Along the phone's route with nothing measured here there is no speed to show.
UNIT_TEST(SidePanel_PhoneRouteWithoutWorkout)
{
  auto input = Known(true);
  input.m_isRecording = false;
  input.m_heartRate = input.m_metersDone = input.m_ascent = input.m_averageSpeed = {};
  auto const panel = GetSidePanel(input);
  TestMain(panel, Metric::RemainingDistance, 7800);
  TestLines(panel, {{Metric::RemainingAscent, 540}, {Metric::Arrival, 9000}});
  TEST(panel.m_turn->m_isDistanceShown, ());
}

UNIT_TEST(SidePanel_Progress)
{
  auto input = Known(true);
  for (auto const & [completion, progress] : {std::pair{-0.1, 0.0}, {0.0, 0.0}, {1.0, 1.0}, {1.2, 1.0}})
  {
    input.m_route->m_completion = completion;
    TEST_EQUAL(GetSidePanel(input).m_progress, progress, ());
  }
  input.m_route->m_completion = {};
  TEST(!GetSidePanel(input).m_progress, ());
}

// The panel is wide enough for the large number.
UNIT_TEST(SidePanel_FitsTheSmallestScreens)
{
  // The Apple Watch SE of 40 mm, in points, and the small round Wear OS screen, in dp.
  TEST_GREATER_OR_EQUAL(162 * GetPanelShare(false), 61, ());
  TEST_GREATER_OR_EQUAL(192 * GetPanelShare(true), 61, ());
}

UNIT_TEST(MinimalPanel_NumberOrTurn)
{
  auto input = Known(false);
  auto const get = [&input] { return GetMinimalPanel(input, false /* isRerouting */); };
  auto const testNumber = [&get](Metric metric, std::optional<double> value)
  {
    auto const panel = get();
    TEST_EQUAL(panel.m_state, MinimalState::Usual, ());
    TEST_EQUAL(panel.m_main.m_metric, metric, ());
    TEST_EQUAL(panel.m_main.m_value, value, ());
    TEST(!panel.m_turn, ());
  };
  // Without a route no rim.
  testNumber(Metric::AverageSpeed, 5.5);
  TEST(!get().m_progress, ());
  input.m_averageSpeed = {};
  testNumber(Metric::AverageSpeed, {});

  input = Known(true);
  testNumber(Metric::AverageSpeed, 5.5);
  TEST_EQUAL(get().m_progress, 0.35, ());

  // At the usual panel's distance: farther by bicycle, and as the voice tells it.
  auto & route = *input.m_route;
  auto const isTurn = [&](double meters, bool isBicycle, double secondsSinceTold = -1)
  {
    route.m_metersToTurn = meters;
    route.m_isTurnDue = IsTurnPanelDue(meters, isBicycle, secondsSinceTold);
    auto const turn = get().m_turn;
    TEST_EQUAL(turn.has_value(), GetSidePanel(input).m_turn->m_isEmphasised, (meters));
    return turn && turn->m_meters == meters && turn->m_isDistanceShown == (meters >= kTurnHereMeters);
  };
  TEST(!isTurn(100, false) && isTurn(100, true), ());
  TEST(!isTurn(400, true) && isTurn(400, true, 2), ());
  TEST(isTurn(50, false) && isTurn(4, false), ());

  // The finish with its distance also along the phone's route, whose number tells the same.
  input.m_isRecording = false;
  TEST(!isTurn(300, false), ());
  testNumber(Metric::RemainingDistance, 7800);
  route.m_isTurnFinish = true;
  route.m_metersLeft = 50;
  TEST(isTurn(50, false) && isTurn(4, false), ());
}

UNIT_TEST(MinimalPanel_State)
{
  using enum MinimalState;
  auto input = Known(true);
  auto & route = *input.m_route;
  route.m_isTurnDue = true;
  auto const test = [&input](MinimalState state, bool hasTurn, bool isRerouting = false)
  {
    auto const panel = GetMinimalPanel(input, isRerouting);
    TEST_EQUAL(panel.m_state, state, ());
    TEST_EQUAL(panel.m_turn.has_value(), hasTurn, (state));
    // The number stays, whatever goes wrong.
    TEST_EQUAL(panel.m_main.m_value, 5.5, (state));
    TEST_EQUAL(panel.m_progress, 0.35, (state));
    TEST_EQUAL(panel.m_isSignAlone, state == WrongWay, (state));
  };
  test(Usual, true);
  // A turn comes on foot too, while the pause has not ended by itself.
  input.m_isAutoPaused = true;
  test(AutoPaused, true);
  input.m_isAutoPaused = false;
  input.m_isPausedByUser = true;
  test(Paused, true);

  // Each over all before it. From the first position off the route, and once it is sure without the distance to it.
  route.m_metersToRoute = 35;
  test(OffRoute, false);
  route.m_metersToRoute = {};
  route.m_isOffRoute = true;
  test(OffRoute, false);
  route.m_isOffRoute = false;
  route.m_isWrongWay = true;
  test(WrongWay, false);
  input.m_isPositionLost = true;
  test(PositionLost, false);
  test(Rerouting, false, true);

  input = Known(true);
  input.m_route->m_isTurnDue = true;
  // Not the old route's turn.
  test(Rerouting, false, true);
  input.m_isPauseProvisional = input.m_isAutoPaused = true;
  test(PositionLost, false);
  input.m_isPauseProvisional = input.m_isAutoPaused = false;
  input.m_isWaitingToResume = true;
  test(PositionLost, false);

  input = Known(false);
  input.m_isPausedByUser = true;
  TEST_EQUAL(GetMinimalPanel(input, false).m_state, Paused, ());
  input.m_isPositionLost = true;
  TEST_EQUAL(GetMinimalPanel(input, false).m_state, PositionLost, ());
}

UNIT_TEST(MinimalPanel_WayBack)
{
  using enum MinimalState;
  auto input = Known(true);
  auto & route = *input.m_route;
  auto const test = [&input](MinimalState state, std::optional<double> metersToRoute, bool isRerouting = false)
  {
    auto const panel = GetMinimalPanel(input, isRerouting);
    TEST_EQUAL(panel.m_state, state, ());
    TEST_EQUAL(panel.m_metersToRoute, metersToRoute, (state));
  };
  test(Usual, {});
  // As far as the usual panel tells.
  route.m_metersToRoute = 35;
  test(OffRoute, 35);
  TEST_EQUAL(GetSidePanel(input).m_metersToRoute, 35, ());
  input.m_isPausedByUser = true;
  test(OffRoute, 35);
  // A new route is not that far, a lost position's distance is not of now, and against the route the user is on it.
  test(Rerouting, {}, true);
  input.m_isPositionLost = true;
  test(PositionLost, {});
  input.m_isPositionLost = false;
  route.m_isWrongWay = true;
  test(WrongWay, {});
}

// A distance left under a sign would be read as the way back to the route, and has no unit there.
UNIT_TEST(MinimalPanel_SignAlone)
{
  auto input = Known(true);
  auto & route = *input.m_route;
  auto const isSignAlone = [&input](bool isRerouting = false)
  { return GetMinimalPanel(input, isRerouting).m_isSignAlone; };
  for (bool const isRecording : {true, false})
  {
    input.m_isRecording = isRecording;
    route = *Known(true).m_route;
    TEST(!isSignAlone(), (isRecording));
    TEST_EQUAL(isSignAlone(true /* isRerouting */), !isRecording, ());
    // The phone tells that it is off the route, not how far.
    route.m_isOffRoute = true;
    TEST_EQUAL(isSignAlone(), !isRecording, ());
    route.m_metersToRoute = 35;
    TEST(!isSignAlone(), (isRecording));
    route.m_isWrongWay = true;
    TEST(isSignAlone(), (isRecording));
  }
  // Beside a near turn as well as over a speed.
  route = *Known(true).m_route;
  route.m_isTurnDue = true;
  input.m_isPausedByUser = true;
  TEST(GetMinimalPanel(input, false /* isRerouting */).m_turn, ());
  TEST(!isSignAlone(), ());
}

UNIT_TEST(MinimalPanel_Color)
{
  using enum MinimalState;
  for (int i = 0; i < static_cast<int>(View::Count); ++i)
  {
    auto const view = static_cast<View>(i);
    auto const & look = GetLook(view);
    TEST(!GetMinimalColor(look, Usual), (view));
    TEST_EQUAL(GetMinimalColor(look, Rerouting), look.m_accent, (view));
    TEST_EQUAL(GetMinimalColor(look, PositionLost), look.m_accent, (view));
    TEST_EQUAL(GetMinimalColor(look, WrongWay), look.m_danger, (view));
    TEST_EQUAL(GetMinimalColor(look, OffRoute), look.m_danger, (view));
    TEST_EQUAL(GetMinimalColor(look, Paused), look.m_pause, (view));
    TEST_EQUAL(GetMinimalColor(look, AutoPaused), look.m_pause, (view));
  }
}

// The map has its width back: the position is in the middle of the screen, or low in its middle.
UNIT_TEST(MinimalPanel_Anchor)
{
  m2::PointD const size(384, 384);
  for (bool const isRound : {false, true})
  {
    auto input = Known(true);
    input.m_isRoundScreen = isRound;
    double const share = GetMinimalPanel(input, false).m_share;
    TEST_EQUAL(share, GetPanelShare(isRound, PanelForm::Minimal), ());
    TEST_EQUAL(GetFollowedAnchor(size, isRound, share, false /* isLow */), m2::PointD(0.5, 0.5), ());
    TEST_EQUAL(GetFollowedAnchor(size, isRound, share, true /* isLow */), m2::PointD(0.5, kAheadHeight), ());
    TEST_EQUAL(GetPanelShare(isRound, PanelForm::Usual), GetSidePanel(input).m_share, ());
  }
}

UNIT_TEST(SidePanel_Notice)
{
  using enum Notice;
  std::vector<Notice> const order = {RouteNotRestored, Rerouting,    PositionLost, WrongWay, OffRoute, RouteStart,
                                     StopReached,      PointReached, OnTrail,      Lap,      Mark,     Daylight,
                                     PlaceAhead};
  TEST_EQUAL(GetNotice({}, {}), None, ());
  TEST_EQUAL(GetNotice({None}, {}), None, ());
  // Each before all that come after it, however they are listed.
  for (size_t i = 0; i < order.size(); ++i)
  {
    std::vector<Notice> waiting(order.begin() + i, order.end());
    TEST_EQUAL(GetNotice(waiting, {}), order[i], ());
    std::reverse(waiting.begin(), waiting.end());
    TEST_EQUAL(GetNotice(waiting, {}), order[i], ());
  }

  // Over an emphasised turn only what is wrong with the guidance.
  SidePanel::Turn const near{40, true};
  for (size_t i = 0; i < order.size(); ++i)
    TEST_EQUAL(GetNotice({order[i]}, near), order[i] <= OffRoute ? order[i] : None, (order[i]));
  TEST_EQUAL(GetNotice({Lap, OffRoute}, near), OffRoute, ());

  // While the card asks about a stop, only what leads back to it is not told and hides nothing else.
  TEST_EQUAL(GetNotice({Rerouting, WrongWay, OffRoute}, {}, true /* isStopAsked */), None, ());
  for (auto const notice : order)
  {
    bool const leadsBack = notice == Rerouting || notice == WrongWay || notice == OffRoute;
    TEST_EQUAL(GetNotice({Rerouting, WrongWay, OffRoute, notice}, {}, true), leadsBack ? None : notice, ());
  }
  TEST_EQUAL(GetNotice({Rerouting, Lap}, near, true), None, ());

  // What was told stays until the turn is emphasised, however near it is.
  SidePanel::Turn const close{kCloseTurnWalkMeters + 1, false};
  for (auto const notice : {Lap, Daylight, PlaceAhead})
    TEST_EQUAL(GetNotice({notice}, close), notice, ());
  TEST_EQUAL(GetNotice({Lap, Daylight}, close), Lap, ());

  for (auto const notice : order)
  {
    TEST_EQUAL(TellsMark(notice, false), notice == Mark, (notice));
    TEST_EQUAL(TellsMark(notice, true), notice == Mark || notice == PositionLost, (notice));
  }
  TEST(!TellsMark(None, true), ());
}

// The committed answers are the core's; the inputs are every row of the table with each value missing, every state of
// the map and what recorded outings showed (their snapshots with the guidance's state then). Regenerated as the outings
// are (README.md).
UNIT_TEST(SidePanel_FixtureIsTheCore)
{
  using namespace side_panel_cases;
  auto const folder = parity::RegenerationFolder();
  if (!folder)
  {
    TestFixture("core", &Answer);
    return;
  }

  parity::Lines lines;
  auto const add = [&lines](parity::Line const & in)
  {
    lines.push_back(in);
    lines.push_back(Answer(in));
  };
  auto const addPanel = [&add](SidePanelInput const & input)
  {
    add(ToLine(input));
    add(ToLine(MinimalInput{input}));
  };

  for (bool const hasRoute : {false, true})
  {
    auto const known = Known(hasRoute);
    addPanel(known);
    add(ToLine(MinimalInput{known, true}));
    auto const with = [&](auto && change)
    {
      auto input = known;
      change(input);
      addPanel(input);
    };
    with([](auto & i) { i.m_isRoundScreen = true; });
    with([](auto & i) { i.m_heartRate = {}; });
    with([](auto & i) { i.m_maxHeartRate = {}; });
    for (double const heartRate : {60, 100, 120, 140, 150, 170})
      with([heartRate](auto & i) { i.m_heartRate = heartRate; });
    with([](auto & i) { i.m_metersDone = {}; });
    with([](auto & i) { i.m_ascent = {}; });
    with([](auto & i) { i.m_averageSpeed = {}; });
    with([](auto & i) { i.m_isPositionLost = i.m_isAutoPaused = true; });
    with([](auto & i) { i.m_isPauseProvisional = i.m_isAutoPaused = true; });
    with([](auto & i) { i.m_isWaitingToResume = true; });
    with([](auto & i) { i.m_isPausedByUser = true; });
    with([](auto & i) { i.m_isAutoPaused = true; });
    if (!hasRoute)
      continue;
    with([](auto & i) { i.m_route->m_metersToTurn = {}; });
    with([](auto & i) { i.m_route->m_isTurnDue = true; });
    with([](auto & i) { i.m_route->m_metersToTurn = 4; });
    with([](auto & i) { i.m_route->m_isTurnFinish = true; });
    with([](auto & i) { i.m_route->m_isTurnFinish = i.m_route->m_isOffRoute = true; });
    with([](auto & i)
    {
      i.m_route->m_isTurnFinish = true;
      i.m_route->m_metersLeft = {};
    });
    with([](auto & i)
    {
      i.m_route->m_isTurnFinish = true;
      i.m_isRecording = false;
    });
    with([](auto & i) { i.m_route->m_isTurnFinish = i.m_route->m_isOnApproach = true; });
    with([](auto & i)
    {
      i.m_route->m_isTurnFinish = true;
      i.m_route->m_arrivalSeconds = {};
    });
    with([](auto & i) { i.m_route->m_isTurnDue = i.m_isPositionLost = true; });
    with([](auto & i) { i.m_route->m_isOffRoute = true; });
    with([](auto & i) { i.m_route->m_metersToRoute = 35; });
    with([](auto & i)
    {
      i.m_route->m_isOffRoute = true;
      i.m_route->m_metersToRoute = 60;
    });
    with([](auto & i)
    {
      i.m_route->m_isWrongWay = true;
      i.m_route->m_metersToRoute = 35;
    });
    with([](auto & i) { i.m_route->m_isWrongWay = true; });
    with([](auto & i) { i.m_route->m_isOnApproach = true; });
    with([](auto & i) { i.m_route->m_metersLeft = {}; });
    with([](auto & i) { i.m_route->m_ascentLeft = {}; });
    with([](auto & i) { i.m_route->m_ascentLeft = i.m_route->m_arrivalSeconds = {}; });
    with([](auto & i) { i.m_route->m_completion = 1.5; });
    with([](auto & i) { i.m_route->m_completion = {}; });
    with([](auto & i) { i.m_isRecording = false; });
    with([](auto & i)
    {
      i.m_isRecording = false;
      i.m_route->m_isOffRoute = true;
    });
  }

  for (auto const phase : {OutingPhase::Idle, OutingPhase::Building, OutingPhase::Preview, OutingPhase::Navigating})
    for (int flags = 0; flags < 16; ++flags)
      add(ToLine(MapState{phase, (flags & 1) != 0, (flags & 2) != 0, (flags & 4) != 0, (flags & 8) != 0}));

  // The outings each minute, on a round and a rectangular screen in turn.
  for (auto const * name : {"walk_stops", "ride", "route_walk", "road_reroute", "gps_lost"})
  {
    auto const outing = parity::Parse(parity::ReadFile(*folder + name + ".expected"));
    auto const navs = parity::Select(outing, "nav");
    auto const arrivals = parity::Select(outing, "arrival");
    for (auto const & snapshot : parity::Select(outing, "snapshot"))
    {
      // The orders of SnapshotLine and NavLine.
      auto const & s = snapshot.m_values;
      double const seconds = *s[0];
      if (std::fmod(seconds, 60) != 0)
        continue;
      auto const state = static_cast<WorkoutSession::State>(*s[1]);
      SidePanelInput input;
      input.m_isRoundScreen = std::fmod(seconds, 120) != 0;
      input.m_metersDone = s[5];
      input.m_averageSpeed = s[7];
      input.m_ascent = s[9];
      input.m_heartRate = s[11];
      input.m_isPositionLost = *s[13] != 0;
      input.m_isPausedByUser = state == WorkoutSession::State::ManuallyPaused;
      input.m_isAutoPaused = state == WorkoutSession::State::AutoPaused;
      std::vector<Notice> waiting;
      if (input.m_isPositionLost)
        waiting.push_back(Notice::PositionLost);
      auto const next =
          std::find_if(navs.begin(), navs.end(), [&](auto const & nav) { return *nav.m_values[0] > seconds; });
      if (next != navs.begin())
      {
        size_t const i = next - navs.begin() - 1;
        auto const & n = navs[i].m_values;
        // The turn is the finish where it is as far as the route's end.
        input.m_route = {.m_metersToTurn = n[13],
                         .m_isTurnFinish = *n[13] == *n[16],
                         .m_isTurnDue = *n[12] != 0,
                         .m_isOffRoute = *n[7] != 0,
                         .m_isWrongWay = *n[5] != 0,
                         .m_isOnApproach = *n[8] != 0,
                         .m_metersLeft = n[14],
                         .m_arrivalSeconds = arrivals[i].m_values[1],
                         .m_completion = n[17]};
        // The way back to it.
        if (input.m_route->m_isOffRoute)
          input.m_route->m_metersToRoute = n[18];
        if (input.m_route->m_isOffRoute)
          waiting.push_back(Notice::OffRoute);
        if (input.m_route->m_isWrongWay)
          waiting.push_back(Notice::WrongWay);
      }
      addPanel(input);
      waiting.insert(waiting.end(), {Notice::PlaceAhead, Notice::Lap});
      add(ToLine(NoticeInput{GetSidePanel(input).m_turn, waiting}));
    }
  }

  for (std::optional<SidePanel::Turn> const & turn :
       {std::optional<SidePanel::Turn>(), {{40, true}}, {{140, false}}, {{151, false}}})
  {
    std::vector<Notice> waiting;
    add(ToLine(NoticeInput{turn, waiting}));
    for (auto notice = Notice::PlaceAhead; notice != Notice::None;
         notice = static_cast<Notice>(static_cast<int>(notice) - 1))
    {
      add(ToLine(NoticeInput{turn, {notice}}));
      waiting.push_back(notice);
      add(ToLine(NoticeInput{turn, waiting}));
      add(ToLine(NoticeInput{turn, waiting, true /* m_isStopAsked */}));
    }
  }

  parity::WriteFile(
      *folder + kFixture + ".expected",
      "# side_panel: what the core tells for each input (side_panel_cases.hpp)\n" + parity::ToText(lines));
}
}  // namespace side_panel_tests
