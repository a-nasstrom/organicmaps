#include "wearable/wearable_tests/side_panel_cases.hpp"

#include "testing/testing.hpp"

namespace side_panel_cases
{
using namespace parity;
using namespace wearable::screen;
using wearable::Metric;
using wearable::WorkoutKind;

namespace
{
using Value = std::optional<double>;

Value B(bool value)
{
  return value ? 1.0 : 0.0;
}

template <typename T>
Value E(T value)
{
  return static_cast<double>(value);
}

Line MakeLine(std::string const & key, std::vector<Value> values)
{
  Line line;
  line.m_key = key;
  line.m_values = std::move(values);
  return line;
}
}  // namespace

Line ToLine(SidePanelInput const & input)
{
  auto const route = input.m_route.value_or(FollowedRoute());
  return MakeLine("panel_in", {E(input.m_kind),
                               input.m_screen.m_width,
                               input.m_screen.m_height,
                               B(input.m_screen.m_isRound),
                               E(input.m_accentMode),
                               input.m_heartRate,
                               input.m_metersDone,
                               input.m_ascent,
                               input.m_speed,
                               B(input.m_isPositionLost),
                               B(input.m_isPausedByUser),
                               B(input.m_isAutoPaused),
                               B(input.m_route.has_value()),
                               route.m_metersToTurn,
                               B(route.m_isTurnDue),
                               B(route.m_isOffRoute),
                               B(route.m_isWrongWay),
                               B(route.m_isOnApproach),
                               route.m_metersLeft,
                               route.m_ascentLeft,
                               route.m_arrivalSeconds,
                               route.m_completion,
                               B(input.m_isRecording)});
}

SidePanelInput ToPanelInput(Line const & line)
{
  auto const & v = line.m_values;
  TEST_EQUAL(v.size(), 23, ());
  auto const flag = [&v](size_t i) { return *v[i] != 0; };
  SidePanelInput input;
  input.m_kind = static_cast<WorkoutKind>(*v[0]);
  input.m_screen = {*v[1], *v[2], flag(3)};
  input.m_accentMode = static_cast<AccentMode>(*v[4]);
  input.m_heartRate = v[5];
  input.m_metersDone = v[6];
  input.m_ascent = v[7];
  input.m_speed = v[8];
  input.m_isPositionLost = flag(9);
  input.m_isPausedByUser = flag(10);
  input.m_isAutoPaused = flag(11);
  input.m_isRecording = flag(22);
  if (flag(12))
    input.m_route = {v[13], flag(14), flag(15), flag(16), flag(17), v[18], v[19], v[20], v[21]};
  return input;
}

Line ToLine(SidePanel const & panel)
{
  auto const & turn = panel.m_turn;
  auto const & accent = panel.m_accent;
  return MakeLine("panel", {E(panel.m_state), panel.m_heartRate, turn ? Value(turn->m_meters) : Value(),
                            B(turn && turn->m_isEmphasised), E(panel.m_main.m_metric), panel.m_main.m_value,
                            accent ? E(accent->m_metric) : Value(), accent ? accent->m_value : Value(),
                            B(panel.m_isToStart), panel.m_progress, panel.m_share, B(panel.m_isMainDimmed)});
}

Line ToLine(CardsState const & state)
{
  return MakeLine("cards_in", {B(state.m_isPausedByUser), state.m_metersFromStart, B(state.m_countsLaps)});
}

CardsState ToCardsState(Line const & line)
{
  auto const & v = line.m_values;
  TEST_EQUAL(v.size(), 3, ());
  return {*v[0] != 0, v[1], *v[2] != 0};
}

Line ToLine(std::vector<CardItem> const & cards)
{
  std::vector<Value> values;
  for (auto const & [card, isEnabled] : cards)
    values.insert(values.end(), {E(card), B(isEnabled)});
  return MakeLine("cards", std::move(values));
}

Line ToLine(NoticeInput const & input)
{
  auto const & turn = input.m_turn;
  std::vector<Value> values = {turn ? Value(turn->m_meters) : Value(), B(turn && turn->m_isEmphasised)};
  for (auto const notice : input.m_waiting)
    values.push_back(E(notice));
  return MakeLine("notice_in", std::move(values));
}

NoticeInput ToNoticeInput(Line const & line)
{
  auto const & v = line.m_values;
  TEST_GREATER_OR_EQUAL(v.size(), 2, ());
  NoticeInput input;
  if (v[0])
    input.m_turn = SidePanel::Turn{*v[0], *v[1] != 0};
  for (size_t i = 2; i < v.size(); ++i)
    input.m_waiting.push_back(static_cast<Notice>(*v[i]));
  return input;
}

Line ToLine(Notice notice)
{
  return MakeLine("notice", {E(notice)});
}

Line Answer(Line const & in)
{
  if (in.m_key == "panel_in")
    return ToLine(GetSidePanel(ToPanelInput(in)));
  if (in.m_key == "cards_in")
    return ToLine(GetCards(ToCardsState(in)));
  TEST_EQUAL(in.m_key, "notice_in", ());
  auto const input = ToNoticeInput(in);
  return ToLine(GetNotice(input.m_waiting, input.m_turn));
}

void TestFixture(std::string const & who, Line (*answer)(Line const & in))
{
  auto const lines = Parse(ReadFile(FixturePath(kFixture, ".expected")));
  TEST(!lines.empty() && lines.size() % 2 == 0, (lines.size()));
  for (size_t i = 0; i < lines.size(); i += 2)
  {
    TEST_EQUAL(lines[i].m_key, lines[i + 1].m_key + "_in", (i));
    TEST_EQUAL(Compare({lines[i + 1]}, {answer(lines[i])}), "", (who, ToText({lines[i]})));
  }
}
}  // namespace side_panel_cases
