#include "testing/testing.hpp"

#include "wearable/wearable_tests/side_panel_cases.hpp"

#include "wearable/navigation_screen.hpp"
#include "wearable/side_panel.hpp"
#include "wearable/workout_session.hpp"

#include "platform/measurement_utils.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace side_panel_tests
{
using namespace wearable;
using namespace wearable::screen;

ScreenSize constexpr kWatch40{162, 197, false};
ScreenSize constexpr kWatchUltra{205, 251, false};
ScreenSize constexpr kWearSmall{192, 192, true};
ScreenSize constexpr kWearLarge{227, 227, true};
ScreenSize constexpr kWearXl{240, 240, true};

// Every value known and told apart from the others.
SidePanelInput Known(WorkoutKind kind, bool hasRoute)
{
  SidePanelInput input;
  input.m_kind = kind;
  input.m_screen = kWatch40;
  input.m_heartRate = 131;
  input.m_metersDone = 4200;
  input.m_ascent = 310;
  input.m_speed = 5.5;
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

void TestField(std::optional<SidePanel::Field> const & field, Metric metric, std::optional<double> value)
{
  TEST(field, (metric));
  TEST_EQUAL(field->m_metric, metric, ());
  TEST_EQUAL(field->m_value, value, (metric));
}

UNIT_TEST(SidePanel_Table)
{
  auto panel = GetSidePanel(Known(WorkoutKind::Walk, true));
  TestField(panel.m_main, Metric::RemainingDistance, 7800);
  TestField(panel.m_accent, Metric::RemainingAscent, 540);
  TEST_EQUAL(panel.m_heartRate, 131, ());
  TEST(panel.m_turn, ());
  TEST_EQUAL(panel.m_turn->m_meters, 120, ());
  TEST_EQUAL(panel.m_progress, 0.35, ());

  panel = GetSidePanel(Known(WorkoutKind::Ride, true));
  TestField(panel.m_main, Metric::CurrentSpeed, 5.5);
  TestField(panel.m_accent, Metric::RemainingDistance, 7800);
  TEST(panel.m_turn, ());

  panel = GetSidePanel(Known(WorkoutKind::Walk, false));
  TestField(panel.m_main, Metric::Distance, 4200);
  TestField(panel.m_accent, Metric::Ascent, 310);
  TEST(!panel.m_turn && !panel.m_progress && !panel.m_isToStart, ());

  panel = GetSidePanel(Known(WorkoutKind::Ride, false));
  TestField(panel.m_main, Metric::CurrentSpeed, 5.5);
  TestField(panel.m_accent, Metric::Distance, 4200);
  TEST(!panel.m_turn && !panel.m_progress, ());
}

UNIT_TEST(SidePanel_MissingData)
{
  // A walk on a route without heights: the arrival; neither: no line. A climb left of 0 is known.
  auto input = Known(WorkoutKind::Walk, true);
  input.m_route->m_ascentLeft = 0;
  TestField(GetSidePanel(input).m_accent, Metric::RemainingAscent, 0);
  input.m_route->m_ascentLeft = {};
  TestField(GetSidePanel(input).m_accent, Metric::Arrival, 9000);
  input.m_route->m_arrivalSeconds = {};
  TEST(!GetSidePanel(input).m_accent, ());

  // The large number stays what it is, a dash without its value: never the distance in place of the speed.
  for (bool const hasRoute : {false, true})
  {
    input = Known(WorkoutKind::Ride, hasRoute);
    input.m_speed = {};
    TestField(GetSidePanel(input).m_main, Metric::CurrentSpeed, {});
  }
  input = Known(WorkoutKind::Walk, true);
  input.m_route->m_metersLeft = {};
  TestField(GetSidePanel(input).m_main, Metric::RemainingDistance, {});
  input = Known(WorkoutKind::Walk, false);
  input.m_metersDone = {};
  TestField(GetSidePanel(input).m_main, Metric::Distance, {});

  // The other kinds have nothing in the accent's place.
  input = Known(WorkoutKind::Ride, true);
  input.m_route->m_metersLeft = {};
  TEST(!GetSidePanel(input).m_accent, ());
  input = Known(WorkoutKind::Walk, false);
  input.m_ascent = {};
  TEST(!GetSidePanel(input).m_accent, ());
  input = Known(WorkoutKind::Ride, false);
  input.m_metersDone = {};
  TEST(!GetSidePanel(input).m_accent, ());

  // No reading, no heart; nothing at all known yet.
  input = {};
  input.m_screen = kWatch40;
  input.m_route = FollowedRoute();
  auto const panel = GetSidePanel(input);
  TEST(!panel.m_heartRate && !panel.m_turn && !panel.m_accent && !panel.m_progress, ());
}

UNIT_TEST(SidePanel_Turn)
{
  auto input = Known(WorkoutKind::Walk, true);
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

// The distance to the finish is in the panel once.
UNIT_TEST(SidePanel_FinishIsTheTurn)
{
  auto input = Known(WorkoutKind::Ride, true);
  input.m_route->m_isTurnFinish = true;
  input.m_route->m_metersToTurn = input.m_route->m_metersLeft;
  TEST_EQUAL(GetSidePanel(input).m_turn->m_meters, 7800, ());
  TestField(GetSidePanel(input).m_accent, Metric::Arrival, 9000);
  // To the route's start too.
  input.m_route->m_isOnApproach = true;
  TestField(GetSidePanel(input).m_accent, Metric::Arrival, 9000);
  input.m_route->m_isOnApproach = false;
  // Not told by the turn: off the route it is not shown.
  input.m_route->m_isOffRoute = true;
  TestField(GetSidePanel(input).m_accent, Metric::RemainingDistance, 7800);
  input.m_route->m_isOffRoute = false;
  input.m_route->m_arrivalSeconds = {};
  TEST(!GetSidePanel(input).m_accent, ());

  // A walk has its climb left there.
  input = Known(WorkoutKind::Walk, true);
  input.m_route->m_isTurnFinish = true;
  TestField(GetSidePanel(input).m_accent, Metric::RemainingAscent, 540);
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
  auto input = Known(WorkoutKind::Walk, true);
  input.m_route->m_isOnApproach = true;
  auto const panel = GetSidePanel(input);
  TEST(panel.m_isToStart, ());
  TestField(panel.m_main, Metric::RemainingDistance, 7800);
  TestField(panel.m_accent, Metric::Arrival, 9000);
}

UNIT_TEST(SidePanel_State)
{
  // The sign is in the heart rate's place while it holds; the number is dimmed while paused only.
  auto const test = [](SidePanelInput const & input, OutingState state, bool isDimmed)
  {
    auto const panel = GetSidePanel(input);
    TEST_EQUAL(panel.m_state, state, ());
    TEST_EQUAL(panel.m_heartRate.has_value(), state == OutingState::Current, (state));
    TEST_EQUAL(panel.m_isMainDimmed, isDimmed, (state));
  };
  auto input = Known(WorkoutKind::Walk, false);
  test(input, OutingState::Current, false);
  input.m_isAutoPaused = true;
  test(input, OutingState::AutoPaused, true);
  input.m_isPausedByUser = true;
  test(input, OutingState::Paused, true);
  // A pause the GPS's silence began reads as the silence.
  input.m_isPositionLost = true;
  test(input, OutingState::PositionLost, true);
  input.m_isPausedByUser = input.m_isAutoPaused = false;
  test(input, OutingState::PositionLost, false);
}

// Along the phone's route with nothing measured here: a ride has no speed to show.
UNIT_TEST(SidePanel_PhoneRouteWithoutWorkout)
{
  auto input = Known(WorkoutKind::Ride, true);
  input.m_isRecording = false;
  input.m_heartRate = input.m_metersDone = input.m_ascent = input.m_speed = {};
  auto panel = GetSidePanel(input);
  TestField(panel.m_main, Metric::RemainingDistance, 7800);
  TEST(!panel.m_accent, ());
  TEST(panel.m_turn, ());

  input.m_kind = WorkoutKind::Walk;
  panel = GetSidePanel(input);
  TestField(panel.m_main, Metric::RemainingDistance, 7800);
  TestField(panel.m_accent, Metric::RemainingAscent, 540);
}

UNIT_TEST(SidePanel_Progress)
{
  auto input = Known(WorkoutKind::Walk, true);
  for (auto const & [completion, progress] : {std::pair{-0.1, 0.0}, {0.0, 0.0}, {1.0, 1.0}, {1.2, 1.0}})
  {
    input.m_route->m_completion = completion;
    TEST_EQUAL(GetSidePanel(input).m_progress, progress, ());
  }
  input.m_route->m_completion = {};
  TEST(!GetSidePanel(input).m_progress, ());
}

UNIT_TEST(SidePanel_Accent)
{
  // By the screen: not on the smallest round one, where the column with it is higher than the circle leaves.
  TEST(!ShowsAccent(kWearSmall, AccentMode::ByScreen), ());
  TEST(ShowsAccent(kWearLarge, AccentMode::ByScreen), ());
  TEST(ShowsAccent(kWearXl, AccentMode::ByScreen), ());
  TEST(ShowsAccent(kWatch40, AccentMode::ByScreen), ());
  TEST(ShowsAccent(kWatchUltra, AccentMode::ByScreen), ());
  TEST(!ShowsAccent({156, 189, false}, AccentMode::ByScreen), ());
  TEST(ShowsAccent({225, 225, true}, AccentMode::ByScreen), ());
  TEST(!ShowsAccent({224, 224, true}, AccentMode::ByScreen), ());
  for (auto const & screen : {kWearSmall, kWatchUltra})
  {
    TEST(ShowsAccent(screen, AccentMode::Always), ());
    TEST(!ShowsAccent(screen, AccentMode::Never), ());
  }

  auto input = Known(WorkoutKind::Walk, true);
  input.m_screen = kWearSmall;
  TEST(!GetSidePanel(input).m_accent, ());
  TestField(GetSidePanel(input).m_main, Metric::RemainingDistance, 7800);
  input.m_accentMode = AccentMode::Always;
  TestField(GetSidePanel(input).m_accent, Metric::RemainingAscent, 540);
  input.m_screen = kWatchUltra;
  input.m_accentMode = AccentMode::Never;
  TEST(!GetSidePanel(input).m_accent, ());
}

// The geometry the constants are from: the panel is wide enough for the number, and the circle high enough at the
// panel's outermost row (the heart rate, 35 wide, 4 from the edge line) for the column.
UNIT_TEST(SidePanel_FitsTheSmallestScreens)
{
  for (auto const & screen : {kWatch40, kWatchUltra, kWearSmall, kWearLarge, kWearXl})
    TEST_GREATER_OR_EQUAL(screen.m_width * GetPanelShare(screen.m_isRound), 61, (screen.m_width));

  auto const height = [](ScreenSize const & screen)
  {
    double const radius = screen.m_width / 2;
    double const x = radius - (screen.m_width * kPanelShareRound - 4 - 35);
    return 2 * std::sqrt(radius * radius - x * x);
  };
  double constexpr kColumn = 155, kColumnWithoutAccent = 115;
  TEST_GREATER_OR_EQUAL(height(kWearSmall), kColumnWithoutAccent, ());
  TEST_LESS(height(kWearSmall), kColumn, ());
  TEST_GREATER_OR_EQUAL(height({kMinAccentHeightRound, kMinAccentHeightRound, true}), kColumn, ());
}

UNIT_TEST(SidePanel_Notice)
{
  using enum Notice;
  std::vector<Notice> const order = {RouteNotRestored, Rerouting,   PositionLost, WrongWay, OffRoute,
                                     RouteStart,       StopReached, Lap,          Daylight, PlaceAhead};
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
    TEST_EQUAL(GetNotice({order[i]}, near), i < 5 ? order[i] : None, (order[i]));
  TEST_EQUAL(GetNotice({Lap, OffRoute}, near), OffRoute, ());

  // Of passing only over a far turn; a lap from where the turn is not emphasised.
  SidePanel::Turn const close{kNoticeTurnMeters, false}, far{kNoticeTurnMeters + 1, false};
  for (auto const notice : {Daylight, PlaceAhead})
  {
    TEST_EQUAL(GetNotice({notice}, close), None, ());
    TEST_EQUAL(GetNotice({notice}, far), notice, ());
  }
  TEST_EQUAL(GetNotice({Lap, Daylight}, close), Lap, ());
}

// The committed answers are the core's; the inputs are every row of the table with each value missing, on each screen,
// and what recorded outings showed (their snapshots with the guidance's state then). Regenerated as the outings are
// (README.md).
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

  for (auto const kind : {WorkoutKind::Walk, WorkoutKind::Ride})
  {
    for (bool const hasRoute : {false, true})
    {
      auto const known = Known(kind, hasRoute);
      for (auto const & screen : {kWatch40, kWatchUltra, kWearSmall, kWearLarge, kWearXl})
      {
        for (auto const mode : {AccentMode::ByScreen, AccentMode::Always, AccentMode::Never})
        {
          auto input = known;
          input.m_screen = screen;
          input.m_accentMode = mode;
          add(ToLine(input));
        }
      }
      auto const with = [&](auto && change)
      {
        auto input = known;
        change(input);
        add(ToLine(input));
      };
      with([](auto & i) { i.m_heartRate = {}; });
      with([](auto & i) { i.m_metersDone = {}; });
      with([](auto & i) { i.m_ascent = {}; });
      with([](auto & i) { i.m_speed = {}; });
      with([](auto & i) { i.m_isPositionLost = i.m_isAutoPaused = true; });
      with([](auto & i) { i.m_isPausedByUser = true; });
      with([](auto & i) { i.m_isAutoPaused = true; });
      if (!hasRoute)
        continue;
      with([](auto & i) { i.m_route->m_metersToTurn = {}; });
      with([](auto & i) { i.m_route->m_isTurnDue = true; });
      with([](auto & i) { i.m_route->m_isTurnFinish = true; });
      with([](auto & i) { i.m_route->m_isTurnFinish = i.m_route->m_isOffRoute = true; });
      with([](auto & i) { i.m_route->m_isTurnFinish = i.m_route->m_isOnApproach = true; });
      with([](auto & i)
      {
        i.m_route->m_isTurnFinish = true;
        i.m_route->m_arrivalSeconds = {};
      });
      with([](auto & i) { i.m_route->m_isTurnDue = i.m_isPositionLost = true; });
      with([](auto & i) { i.m_route->m_isOffRoute = true; });
      with([](auto & i) { i.m_route->m_isWrongWay = true; });
      with([](auto & i) { i.m_route->m_isOnApproach = true; });
      with([](auto & i) { i.m_route->m_metersLeft = {}; });
      with([](auto & i) { i.m_route->m_ascentLeft = {}; });
      with([](auto & i) { i.m_route->m_ascentLeft = i.m_route->m_arrivalSeconds = {}; });
      with([](auto & i) { i.m_route->m_completion = 1.5; });
      with([](auto & i) { i.m_route->m_completion = {}; });
      with([](auto & i) { i.m_isRecording = false; });
    }
  }

  // The outings each minute, on the smallest watch of each platform in turn.
  for (auto const * name : {"walk_stops", "ride", "route_walk", "road_reroute", "gps_lost"})
  {
    auto const outing = parity::Parse(parity::ReadFile(*folder + name + ".expected"));
    auto const kind = static_cast<WorkoutKind>(*parity::Select(outing, "header").front().m_values[0]);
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
      input.m_kind = kind;
      input.m_screen = std::fmod(seconds, 120) == 0 ? kWatch40 : kWearSmall;
      input.m_metersDone = s[5];
      input.m_speed = s[6];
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
        input.m_route = {n[13], *n[13] == *n[16],        *n[12] != 0, *n[7] != 0, *n[5] != 0, *n[8] != 0, n[14],
                         {},    arrivals[i].m_values[1], n[17]};
        if (input.m_route->m_isOffRoute)
          waiting.push_back(Notice::OffRoute);
        if (input.m_route->m_isWrongWay)
          waiting.push_back(Notice::WrongWay);
      }
      add(ToLine(input));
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
    }
  }

  parity::WriteFile(
      *folder + kFixture + ".expected",
      "# side_panel: what the core tells for each input (side_panel_cases.hpp)\n" + parity::ToText(lines));
}
}  // namespace side_panel_tests
