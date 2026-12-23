#pragma once

#include "wearable/way_back.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace wearable::screen
{
// What both watch apps list and in which order (docs/WEARABLES_RUN_FIXES.md, lane SCREEN): the menu, the settings,
// the workout's controls and pages, the search's categories. The lists live here once so that the apps cannot drift
// apart; each app only draws the entries in its own look.

// The main menu: what is done on the way first (the two ways to start an outing), what is set up once last.
enum class MenuEntry : uint8_t
{
  // Stopping what goes on (a recording, a navigation; a route not started is only dropped).
  Stop,
  // The phone's route, when the phone navigates and nothing goes on here.
  PhoneRoute,
  // A walk or a ride without a route.
  Record,
  // The trails nearby and the round trips.
  Trails,
  Search,
  Bookmarks,
  // The outings done.
  History,
  // The maps on the watch and the catalog.
  Maps,
  Layers,
  ShareLocation,
  Settings,
};

struct MenuState
{
  // A navigation, a planned route or a recording goes on.
  bool m_isActive = false;
  bool m_hasPhoneRoute = false;
  // A workout runs: no second one is started.
  bool m_isRecording = false;
  // A position to share.
  bool m_hasPosition = false;
};

std::vector<MenuEntry> GetMenu(MenuState const & state);

// The settings in three groups, each group's header a row of its own.
enum class SettingsRow : uint8_t
{
  MapGroup,
  Appearance,
  Compass,
  AutoZoom,
  // The +/- buttons, off by default: the double tap and the crown or the bezel zoom.
  ZoomButtons,
  LargeLabels,
  BookmarkNames,
  OutingGroup,
  AutoPause,
  Laps,
  StopConfirmation,
  TurnTaps,
  Voice,
  GpsAccuracy,
  MaxHeartRate,
  RoutingOptions,
  SystemGroup,
  Units,
  MobileData,
  // Wear OS only: Health Connect has a switch of the app's own; watchOS asks Health by itself.
  HealthConnect,
  Version,
};

std::vector<SettingsRow> GetSettings(bool hasHealthConnect);

// The workout's controls: Pause or Continue first and largest, used at every stop; Stop after Lap, away from the
// fields; the way back last, as it comes later and nothing moves under the finger then.
enum class Control : uint8_t
{
  // Pause, or Continue after the user's pause. On the approach to a route's start it waits (no workout counts yet):
  // shown, not usable, so that nothing moves when it can be.
  Pause,
  Lap,
  Stop,
  BackToStart,
};

std::vector<Control> GetControls(bool countsLaps, bool canGoBackToStart);

// The controls as small cards, two in a row, all reachable at once (docs/WEARABLES_PLAN_H.md, proposal 4); GetControls
// goes once both apps show them.
enum class Card : uint8_t
{
  // On the approach to a route's start it waits, as Control::Pause.
  Pause,
  // After the user's pause only: the automatic one ends by itself, and can still be made the user's.
  Continue,
  // "I was here": a mark at the position.
  Mark,
  // The way back to the start or a mark: always there, or Stop would move under the finger where it appears.
  Back,
  Stop,
  Lap,
};

struct CardItem
{
  bool operator==(CardItem const &) const = default;

  Card m_card = Card::Pause;
  // Shown pale and not pressed when not.
  bool m_isEnabled = true;
};

// Back is disabled when GetBackChoices offers nothing by the user's setting. No session on the approach to a route's
// start: nothing to go back to yet.
std::vector<CardItem> GetCards(WorkoutSession const * session, BackSetting setting, bool countsLaps);

// The pages behind the map while a workout runs, in their order (pages on watchOS, sections of one list on Wear OS).
enum class Page : uint8_t
{
  // The first fields, with the hint on how to change them under them.
  Fields,
  // What lies ahead on the route: water and toilets with the way to them, wanted at a stop.
  Ahead,
  Controls,
  // The other pages of fields.
  MoreFields,
  Elevation,
  HeartRate,
};

struct PagesState
{
  bool m_hasAhead = false;
  bool m_hasMoreFields = false;
  bool m_hasElevation = false;
  bool m_hasHeartRate = false;
  // Not with the wrist down (Always On): the controls are not touched then.
  bool m_hasControls = true;
};

std::vector<Page> GetPages(PagesState const & state);

// The search's categories, keys of the phone's (search::DisplayedCategories): a hiker's and a rider's first (water,
// toilets, shelters with huts, food, groceries, sights, bicycle shops and repair, pharmacy and hospital, lodging with
// huts and camp sites, transport), then the rest in the phone's order.
std::vector<std::string> GetSearchCategories(std::vector<std::string> const & phoneKeys);

// What tells round trips apart in their list (the full run: two results read alike): the place each goes round, the
// name of its stop nearest the middle of its way (the names of its stops in their order, empty where none); empty when
// none has a name.
std::string GetLoopPlace(std::vector<std::string> const & stopNames);

// The numbers of the wheels, each in its order.
// A round trip's length, kilometers or miles by the settings' units.
std::vector<int> GetLoopLengths(bool isBicycle);
// The offered length nearest this one, as the way of travel changes.
int GetLoopLength(bool isBicycle, int length);
// The heart's beats a minute the zones count from; 0, for the one by the age, comes first.
std::vector<int> GetMaxHeartRates();

std::string DebugPrint(MenuEntry entry);
std::string DebugPrint(SettingsRow row);
std::string DebugPrint(Control control);
std::string DebugPrint(Card card);
std::string DebugPrint(CardItem const & item);
std::string DebugPrint(Page page);
}  // namespace wearable::screen
