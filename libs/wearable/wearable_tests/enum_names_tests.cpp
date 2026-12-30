#include "testing/testing.hpp"

#include "wearable/wearable_tests/parity_fixtures.hpp"

#include "wearable/look.hpp"
#include "wearable/pick_point.hpp"
#include "wearable/route_draft.hpp"
#include "wearable/route_ends.hpp"
#include "wearable/route_generator.hpp"
#include "wearable/screen_lists.hpp"
#include "wearable/side_panel.hpp"
#include "wearable/workout_metrics.hpp"

#include <string>

// The enums the watches follow by number, with their entries' names in the core's order: two swapped on one side have
// the same count and the same last entry, and only the names tell. enums.expected is read by EnumNamesTest.kt; the
// Objective-C enums are compared entry by entry as they are compiled (MWMWatchPosition.mm, MWMWatchSidePanel.mm).
namespace enum_names_tests
{
using namespace wearable;
using namespace wearable::screen;

template <typename Enum>
std::string Names(std::string line, Enum last)
{
  for (int i = 0; i <= static_cast<int>(last); ++i)
    line += " " + DebugPrint(static_cast<Enum>(i));
  return line + "\n";
}

UNIT_TEST(EnumNames_FixtureIsTheCore)
{
  using Draft = RouteDraft::Card;
  std::string const names = Names("Card", Card::Lap) + Names("DraftButton", Draft::Button::BuildFromFirstPoint) +
                            Names("DraftCross", RouteDraft::Cross::End) + Names("DraftDetails", Draft::Details::NoMap) +
                            Names("DraftOtherStart", Draft::OtherStart::FirstPoint) +
                            Names("DraftTitle", Draft::Title::Length) + Names("EndChoice", EndChoice::Marks) +
                            Names("LoopClimb", LoopClimb::Hilly) + Names("LoopSurface", LoopSurface::Paved) +
                            Names("MenuEntry", MenuEntry::Settings) + Names("Metric", Metric::RemainingAscent) +
                            Names("MinimalState", MinimalState::AutoPaused) + Names("Notice", Notice::PlaceAhead) +
                            Names("OutingPhase", OutingPhase::Navigating) +
                            Names("OutingState", OutingState::AutoPaused) + Names("Page", Page::HeartRate) +
                            Names("PanelForm", PanelForm::Minimal) + Names("PanelShow", PanelShow::Mark) +

                            Names("PickedKind", PickedPoint::Kind::Direction) +
                            Names("PlaceAction", PlaceAction::ByPoints) + Names("RouteEnd", RouteEnd::LoopTowards) +
                            Names("SettingsRow", SettingsRow::Version) + Names("View", View::Roadster);
  // Its last entry is the count's neighbour: one added is not left out here.
  TEST_EQUAL(static_cast<int>(Metric::RemainingAscent) + 1, static_cast<int>(Metric::Count), ());
  TEST_EQUAL(static_cast<int>(View::Roadster) + 1, static_cast<int>(View::Count), ());

  if (auto const folder = parity::RegenerationFolder())
    parity::WriteFile(*folder + "enums.expected", names);
  else
    TEST_EQUAL(parity::ReadFile(parity::FixturePath("enums", ".expected")), names, ());
}
}  // namespace enum_names_tests
