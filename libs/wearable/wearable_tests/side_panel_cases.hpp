#pragma once

#include "wearable/wearable_tests/parity_fixtures.hpp"

#include "wearable/side_panel.hpp"

#include <optional>
#include <string>
#include <vector>

// The parity fixture of the side panel and the notices: side_panel.expected in the parity folder, pairs of
// lines, what goes in and what the core tells for it. Both bridges are asked the same (watch_bridge_tests.mm,
// wear_bridge_tests.cpp); the values of "panel_in" and "panel" are in the order of the Wear OS bridge's arrays
// (SidePanelNative.kt), which the Kotlin test reads them by.
namespace side_panel_cases
{
std::string const kFixture = "side_panel";

// The screen round, the heart rate and its maximum, the meters done, the climb, the average speed, the position lost, a
// pause provisional, a recovered route waiting, paused by the user, paused by itself, measured on this watch, a route
// followed and its: meters to the turn, the turn the finish, the turn due, off it, against it, on the approach, meters
// left, climb left, seconds to the arrival, completion, meters to the route.
parity::Line ToLine(wearable::screen::SidePanelInput const & input);
wearable::screen::SidePanelInput ToPanelInput(parity::Line const & line);
// The state, the heart rate and its zone, the lost position told, the turn's meters, emphasis and distance shown, the
// large number's metric and value, the two lines', to the start, the progress, the share of the width, the meters to
// the route.
parity::Line ToLine(wearable::screen::SidePanel const & panel);

// "minimal_in": the values of "panel_in", then a route built again; "minimal": the state, the number's metric and
// value, the turn's meters and distance shown, the progress, the share of the width.
struct MinimalInput
{
  wearable::screen::SidePanelInput m_panel;
  bool m_isRerouting = false;
};
parity::Line ToLine(MinimalInput const & input);
MinimalInput ToMinimalInput(parity::Line line);
parity::Line ToLine(wearable::screen::MinimalPanel const & panel);

// "map_in": the phase, the phone's route taken over, measured on this watch, the phone guiding, a card over the map;
// "map": the panel shown.
parity::Line ToLine(wearable::screen::MapState const & state);
wearable::screen::MapState ToMapState(parity::Line const & line);
parity::Line ToLine(wearable::screen::PanelShow show);

// "notice_in": the turn's meters and emphasis, whether the card asks about a stop, then the notices that wait;
// "notice": the one told.
struct NoticeInput
{
  std::optional<wearable::screen::SidePanel::Turn> m_turn;
  std::vector<wearable::screen::Notice> m_waiting;
  bool m_isStopAsked = false;
};
parity::Line ToLine(NoticeInput const & input);
NoticeInput ToNoticeInput(parity::Line const & line);
parity::Line ToLine(wearable::screen::Notice notice);

// The answer of the core for a line of what goes in.
parity::Line Answer(parity::Line const & in);
// The committed pairs, checked to be such; `answer` is asked for each.
void TestFixture(std::string const & who, parity::Line (*answer)(parity::Line const & in));
}  // namespace side_panel_cases
