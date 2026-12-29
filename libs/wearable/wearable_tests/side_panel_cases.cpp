#include "wearable/wearable_tests/side_panel_cases.hpp"

#include "testing/testing.hpp"

namespace side_panel_cases
{
using namespace parity;
using namespace wearable::screen;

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
  return MakeLine("panel_in", {B(input.m_isRoundScreen),
                               input.m_heartRate,
                               input.m_maxHeartRate,
                               input.m_metersDone,
                               input.m_ascent,
                               input.m_averageSpeed,
                               B(input.m_isPositionLost),
                               B(input.m_isPauseProvisional),
                               B(input.m_isWaitingToResume),
                               B(input.m_isPausedByUser),
                               B(input.m_isAutoPaused),
                               B(input.m_isRecording),
                               B(input.m_route.has_value()),
                               route.m_metersToTurn,
                               B(route.m_isTurnFinish),
                               B(route.m_isTurnDue),
                               B(route.m_isOffRoute),
                               B(route.m_isWrongWay),
                               B(route.m_isOnApproach),
                               route.m_metersLeft,
                               route.m_ascentLeft,
                               route.m_arrivalSeconds,
                               route.m_completion,
                               route.m_metersToRoute});
}

SidePanelInput ToPanelInput(Line const & line)
{
  auto const & v = line.m_values;
  TEST_EQUAL(v.size(), 24, ());
  auto const flag = [&v](size_t i) { return *v[i] != 0; };
  SidePanelInput input;
  input.m_isRoundScreen = flag(0);
  input.m_heartRate = v[1];
  input.m_maxHeartRate = v[2];
  input.m_metersDone = v[3];
  input.m_ascent = v[4];
  input.m_averageSpeed = v[5];
  input.m_isPositionLost = flag(6);
  input.m_isPauseProvisional = flag(7);
  input.m_isWaitingToResume = flag(8);
  input.m_isPausedByUser = flag(9);
  input.m_isAutoPaused = flag(10);
  input.m_isRecording = flag(11);
  if (flag(12))
    input.m_route = {v[13], flag(14), flag(15), flag(16), v[23], flag(17), flag(18), v[19], v[20], v[21], v[22]};
  return input;
}

Line ToLine(SidePanel const & panel)
{
  auto const & turn = panel.m_turn;
  auto const & lines = panel.m_lines;
  auto const metric = [&lines](size_t i) { return i < lines.size() ? E(lines[i].m_metric) : Value(); };
  auto const value = [&lines](size_t i) { return i < lines.size() ? lines[i].m_value : Value(); };
  return MakeLine(
      "panel", {E(panel.m_state), panel.m_heartRate, panel.m_heartZone ? E(*panel.m_heartZone) : Value(),
                B(panel.m_isPositionLostTold), turn ? Value(turn->m_meters) : Value(), B(turn && turn->m_isEmphasised),
                B(turn && turn->m_isDistanceShown), E(panel.m_main.m_metric), panel.m_main.m_value, metric(0), value(0),
                metric(1), value(1), B(panel.m_isToStart), panel.m_progress, panel.m_share, panel.m_metersToRoute});
}

Line ToLine(MinimalInput const & input)
{
  auto line = ToLine(input.m_panel);
  line.m_key = "minimal_in";
  line.m_values.push_back(B(input.m_isRerouting));
  return line;
}

MinimalInput ToMinimalInput(Line line)
{
  bool const isRerouting = *line.m_values.back() != 0;
  line.m_values.pop_back();
  return {ToPanelInput(line), isRerouting};
}

Line ToLine(MinimalPanel const & panel)
{
  auto const & turn = panel.m_turn;
  return MakeLine("minimal", {E(panel.m_state), E(panel.m_main.m_metric), panel.m_main.m_value,
                              turn ? Value(turn->m_meters) : Value(), B(turn && turn->m_isDistanceShown),
                              panel.m_progress, panel.m_share, B(panel.m_isSignAlone), panel.m_metersToRoute});
}

Line ToLine(MapState const & state)
{
  return MakeLine("map_in", {E(state.m_phase), B(state.m_isStartingAtOnce), B(state.m_isRecording),
                             B(state.m_isPhoneGuiding), B(state.m_hasCard)});
}

MapState ToMapState(Line const & line)
{
  auto const & v = line.m_values;
  TEST_EQUAL(v.size(), 5, ());
  return {static_cast<OutingPhase>(*v[0]), *v[1] != 0, *v[2] != 0, *v[3] != 0, *v[4] != 0};
}

Line ToLine(PanelShow show)
{
  return MakeLine("map", {E(show)});
}

Line ToLine(NoticeInput const & input)
{
  auto const & turn = input.m_turn;
  std::vector<Value> values = {turn ? Value(turn->m_meters) : Value(), B(turn && turn->m_isEmphasised),
                               B(input.m_isStopAsked)};
  for (auto const notice : input.m_waiting)
    values.push_back(E(notice));
  return MakeLine("notice_in", std::move(values));
}

NoticeInput ToNoticeInput(Line const & line)
{
  auto const & v = line.m_values;
  TEST_GREATER_OR_EQUAL(v.size(), 3, ());
  NoticeInput input;
  if (v[0])
    input.m_turn = SidePanel::Turn{*v[0], *v[1] != 0};
  input.m_isStopAsked = *v[2] != 0;
  for (size_t i = 3; i < v.size(); ++i)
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
  if (in.m_key == "minimal_in")
  {
    auto const input = ToMinimalInput(in);
    return ToLine(GetMinimalPanel(input.m_panel, input.m_isRerouting));
  }
  if (in.m_key == "map_in")
    return ToLine(GetPanelShow(ToMapState(in)));
  TEST_EQUAL(in.m_key, "notice_in", ());
  auto const input = ToNoticeInput(in);
  return ToLine(GetNotice(input.m_waiting, input.m_turn, input.m_isStopAsked));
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
