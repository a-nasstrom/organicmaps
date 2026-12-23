#pragma once

#include "wearable/wearable_tests/parity_fixtures.hpp"

#include "wearable/screen_lists.hpp"
#include "wearable/side_panel.hpp"

#include <optional>
#include <string>
#include <vector>

// The parity fixture of the side panel, the cards and the notices: side_panel.expected in the parity folder, pairs of
// lines, what goes in and what the core tells for it. Both bridges are asked the same (watch_bridge_tests.mm,
// wear_bridge_tests.cpp); the values of "panel_in" and "panel" are in the order of the Wear OS bridge's arrays
// (SidePanelNative.kt), which the Kotlin test reads them by.
namespace side_panel_cases
{
std::string const kFixture = "side_panel";

// The kind, the screen's width, height and roundness, the accent's mode, the heart rate, the meters done, the climb,
// the speed, the position lost, paused by the user, paused by itself, a route followed and its: meters to the turn,
// the turn due, off it, against it, on the approach, meters left, climb left, seconds to the arrival, completion;
// measured on this watch.
parity::Line ToLine(wearable::screen::SidePanelInput const & input);
wearable::screen::SidePanelInput ToPanelInput(parity::Line const & line);
// The state, the heart rate, the turn's meters and emphasis, the large number's metric and value, the accent's, to the
// start, the progress, the share of the width, the large number dimmed.
parity::Line ToLine(wearable::screen::SidePanel const & panel);

// "cards_in": paused by the user, the meters from the start, laps on; "cards": each card and whether it is enabled.
parity::Line ToLine(wearable::screen::CardsState const & state);
wearable::screen::CardsState ToCardsState(parity::Line const & line);
parity::Line ToLine(std::vector<wearable::screen::CardItem> const & cards);

// "notice_in": the turn's meters and emphasis, then the notices that wait; "notice": the one told.
struct NoticeInput
{
  std::optional<wearable::screen::SidePanel::Turn> m_turn;
  std::vector<wearable::screen::Notice> m_waiting;
};
parity::Line ToLine(NoticeInput const & input);
NoticeInput ToNoticeInput(parity::Line const & line);
parity::Line ToLine(wearable::screen::Notice notice);

// The answer of the core for a line of what goes in.
parity::Line Answer(parity::Line const & in);
// The committed pairs, checked to be such; `answer` is asked for each.
void TestFixture(std::string const & who, parity::Line (*answer)(parity::Line const & in));
}  // namespace side_panel_cases
