#pragma once

#include "wearable/route_ends.hpp"
#include "wearable/side_panel.hpp"
#include "wearable/way_back.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace wearable::screen
{
// What both watch apps list and in which order (docs/WEARABLES_RUN_FIXES.md, lane SCREEN): the menu, the settings,
// the workout's controls and pages, the search's categories. The lists live here once so that the apps cannot drift
// apart; each app only draws the entries in its own look.

// The main menu in three groups by what the user wants, each group's header a row of its own, as in the settings. What
// goes on now is above them, without a header.
enum class MenuEntry : uint8_t
{
  // Stopping what goes on (a recording, a navigation; a route not started is only dropped).
  Stop,
  // The phone's route, when the phone navigates and nothing goes on here.
  PhoneRoute,
  // Shown and guided by the phone: the watch follows it by itself.
  GoOnWithWatch,
  // The same: hidden on the watch or stopped on the phone, as asked then.
  StopPhone,
  // Of the direction to a point (point_direction.hpp), while one is shown.
  ClearDirection,
  // The next stop out of the route followed, passed by or not.
  SkipStop,
  StartGroup,
  // A walk or a ride without a route.
  Record,
  RoundTrip,
  // The ways to choose where to go.
  PlaceGroup,
  Search,
  // A point of the map under the mark in its middle (pick_point.hpp).
  PickPoint,
  Bookmarks,
  // The trails nearby.
  Trails,
  MoreGroup,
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
  // The phone's route is on the watch's map and the phone guides along it.
  bool m_isPhoneGuiding = false;
  // A workout runs: no second one is started.
  bool m_isRecording = false;
  // A position to share.
  bool m_hasPosition = false;
  // The direction to a point is shown.
  bool m_hasDirection = false;
  // There is a next stop and it may be taken out (MayRemoveStop).
  bool m_canSkipStop = false;
};

std::vector<MenuEntry> GetMenu(MenuState const & state);

// The menu's entries wanted during an outing, rows after its cards, without groups: the rest waits for its end.
std::vector<MenuEntry> GetOutingMenu(MenuState const & state);

// What can be done with the place chosen on the map, the rows of one list: each acts at once and closes it.
enum class PlaceAction : uint8_t
{
  // The place is the route's finish: from the start chosen, from the user without one. A planned route's finish moves.
  RouteTo,
  // The route's start; a planned one is built again from it.
  RouteFrom,
  // On the planned route's way, where it lengthens it least (GetStopIndex).
  AddStop,
  // The next destination, after the finish.
  AddDestination,
  // The place is a point of the route: it is taken out.
  RemovePoint,
  // Where it lies in a straight line (point_direction.hpp).
  Direction,
  // The place is where the direction leads: it is shown no more.
  ClearDirection,
  AddToMarks,
  RemoveFromMarks,
  // The first point of a route by points (route_draft.hpp).
  ByPoints,
};

struct PlaceState
{
  OutingPhase m_phase = OutingPhase::Idle;
  // A workout runs, with a route or without.
  bool m_isRecording = false;
  // The route goes along a track or a trail: it has no points of its own to change.
  bool m_isAlongTrack = false;
  // Chosen from the route's overview: the place is to be this end of the route.
  std::optional<RouteEnd> m_wantedEnd;
  // The place is the route's start, stop or finish.
  bool m_isRoutePoint = false;
  // The place is the point the direction to which is shown, by its mark on the map (IsOnDirectionMark, Pick).
  bool m_isDirectionTarget = false;
  // The phone's route is shown: no direction beside it.
  bool m_hasPhoneRoute = false;
  // The watch makes routes by points (Wear OS does not yet), the phone does not guide and no start is chosen.
  bool m_canGoByPoints = false;
  // Not the buttons over the map: the place's own page has room for the mark beside them.
  bool m_isOnPage = false;
  bool m_isMarked = false;
};

std::vector<PlaceAction> GetPlaceActions(PlaceState const & state);

// The settings in four groups, each group's header a row of its own.
enum class SettingsRow : uint8_t
{
  // What the map's screen shows during an outing.
  OutingScreenGroup,
  // The usual panel or the minimal one (PanelForm).
  Panel,
  Compass,
  // The +/- buttons, off by default: the double tap and the crown or the bezel zoom.
  ZoomButtons,
  Appearance,
  // 3, 2, 1 before an outing (start_countdown.hpp), on by default.
  StartCountdown,
  MapGroup,
  AutoZoom,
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
  // What Back does (BackSetting).
  BackLeads,
  SystemGroup,
  Units,
  MobileData,
  // Wear OS only: Health Connect has a switch of the app's own; watchOS asks Health by itself.
  HealthConnect,
  Version,
};

std::vector<SettingsRow> GetSettings(bool hasHealthConnect);

// The controls as small cards, two in a row, all reachable at once (docs/WEARABLES_PLAN_H.md, proposal 4).
enum class Card : uint8_t
{
  // On the approach to a route's start it waits (no workout counts yet): shown, not usable, so that nothing moves when
  // it can be.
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

// Back is disabled when GetBackChoices offers nothing by the user's setting, a mark before the first position. No
// session on the approach to a route's start: nothing to pause, to mark or to go back to yet.
std::vector<CardItem> GetCards(WorkoutSession const * session, BackSetting setting, bool countsLaps);

// The pages behind the map while a workout runs, in their order (pages on watchOS, sections of one list on Wear OS).
enum class Page : uint8_t
{
  // The cards first: Pause is wanted at once, one move from the map.
  Controls,
  // The first fields, with the hint on how to change them under them.
  Fields,
  // What lies ahead on the route: water and toilets with the way to them, wanted at a stop.
  Ahead,
  // The other pages of fields.
  MoreFields,
  // The followed route's heights, or those of the way done.
  Elevation,
  HeartRate,
};

// A line needs two points: with fewer there is no chart to open.
size_t constexpr kMinChartSamples = 2;

struct PagesState
{
  bool m_hasAhead = false;
  bool m_hasMoreFields = false;
  // The route followed has its heights; without them the way's own, as measured, are shown.
  bool m_hasRouteHeights = false;
  // Of the workout's samples, those with a height and with a heart rate.
  size_t m_heights = 0;
  size_t m_heartRates = 0;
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
std::string DebugPrint(PlaceAction action);
std::string DebugPrint(SettingsRow row);
std::string DebugPrint(Card card);
std::string DebugPrint(CardItem const & item);
std::string DebugPrint(Page page);
}  // namespace wearable::screen
