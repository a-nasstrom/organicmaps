#include "testing/testing.hpp"

#include "wearable/screen_lists.hpp"

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

namespace screen_lists_tests
{
using namespace wearable;
using namespace wearable::screen;

UNIT_TEST(ScreenLists_Menu)
{
  using enum MenuEntry;
  using Entries = std::vector<MenuEntry>;
  // Nothing goes on: the three groups alone.
  TEST_EQUAL(GetMenu({.m_hasPosition = true}),
             (Entries{StartGroup, Record, RoundTrip, PlaceGroup, Search, Bookmarks, Trails, MoreGroup, History, Maps,
                      Layers, ShareLocation, Settings}),
             ());
  // A recording runs: Stop on top, no second recording, the round trip stays; no position, nothing to share.
  TEST_EQUAL(GetMenu({.m_isActive = true, .m_hasPhoneRoute = true, .m_isRecording = true}),
             (Entries{Stop, StartGroup, RoundTrip, PlaceGroup, Search, Bookmarks, Trails, MoreGroup, History, Maps,
                      Layers, Settings}),
             ());

  // What goes on now, above the groups.
  auto const above = [](MenuState const & state)
  {
    auto const entries = GetMenu(state);
    return Entries(entries.begin(), std::find(entries.begin(), entries.end(), StartGroup));
  };
  TEST_EQUAL(above({}), Entries{}, ());
  // The phone navigates and nothing goes on here: its route on top.
  TEST_EQUAL(above({.m_hasPhoneRoute = true}), Entries{PhoneRoute}, ());
  // On the map already, guided by the phone: gone on with or ended from here, not opened again.
  TEST_EQUAL(above({.m_hasPhoneRoute = true, .m_isPhoneGuiding = true, .m_hasDirection = true}),
             (Entries{GoOnWithWatch, StopPhone, ClearDirection}), ());
  // A route planned on the watch over it: its own Stop only.
  TEST_EQUAL(above({.m_isActive = true, .m_hasPhoneRoute = true, .m_isPhoneGuiding = true}), Entries{Stop}, ());
  TEST_EQUAL(above({.m_hasDirection = true}), Entries{ClearDirection}, ());
  TEST_EQUAL(above({.m_isActive = true, .m_isRecording = true, .m_hasDirection = true}),
             (Entries{Stop, ClearDirection}), ());
}

// In every state: each group once, in one order, and none without a row.
UNIT_TEST(ScreenLists_MenuGroups)
{
  using enum MenuEntry;
  auto const isGroup = [](MenuEntry entry) { return entry == StartGroup || entry == PlaceGroup || entry == MoreGroup; };
  for (int bits = 0; bits < 64; ++bits)
  {
    auto const entries = GetMenu({.m_isActive = (bits & 1) != 0,
                                  .m_hasPhoneRoute = (bits & 2) != 0,
                                  .m_isPhoneGuiding = (bits & 4) != 0,
                                  .m_isRecording = (bits & 8) != 0,
                                  .m_hasPosition = (bits & 16) != 0,
                                  .m_hasDirection = (bits & 32) != 0});
    std::vector<MenuEntry> groups;
    std::copy_if(entries.begin(), entries.end(), std::back_inserter(groups), isGroup);
    TEST_EQUAL(groups, (std::vector<MenuEntry>{StartGroup, PlaceGroup, MoreGroup}), (bits));
    TEST(!isGroup(entries.back()), (bits));
    TEST(std::adjacent_find(entries.begin(), entries.end(), [&](auto l, auto r) { return isGroup(l) && isGroup(r); }) ==
             entries.end(),
         (bits, entries));
  }
}

UNIT_TEST(ScreenLists_OutingMenu)
{
  using enum MenuEntry;
  TEST_EQUAL(GetOutingMenu({.m_hasPosition = true}),
             (std::vector<MenuEntry>{PickPoint, Layers, ShareLocation, Settings}), ());
  TEST_EQUAL(GetOutingMenu({}), (std::vector<MenuEntry>{PickPoint, Layers, Settings}), ());
  TEST_EQUAL(GetOutingMenu({.m_hasPosition = true, .m_hasDirection = true}),
             (std::vector<MenuEntry>{ClearDirection, PickPoint, Layers, ShareLocation, Settings}), ());
  TEST_EQUAL(GetOutingMenu({.m_hasPosition = true, .m_canSkipStop = true}),
             (std::vector<MenuEntry>{SkipStop, PickPoint, Layers, ShareLocation, Settings}), ());
  // The watch records while the phone guides; its route alone, not on the map, waits for the outing's end.
  TEST_EQUAL(GetOutingMenu({.m_hasPhoneRoute = true, .m_isPhoneGuiding = true, .m_isRecording = true}),
             (std::vector<MenuEntry>{GoOnWithWatch, StopPhone, PickPoint, Layers, Settings}), ());
  TEST_EQUAL(GetOutingMenu({.m_hasPhoneRoute = true, .m_isRecording = true}),
             (std::vector<MenuEntry>{PickPoint, Layers, Settings}), ());
}

UNIT_TEST(ScreenLists_PlaceActions)
{
  using enum PlaceAction;
  using Actions = std::vector<PlaceAction>;
  // No route: a start chosen or not.
  TEST_EQUAL(GetPlaceActions({}), (Actions{RouteTo, RouteFrom, Direction, AddToMarks}), ());
  TEST_EQUAL(GetPlaceActions({.m_isMarked = true}), (Actions{RouteTo, RouteFrom, Direction, RemoveFromMarks}), ());
  TEST_EQUAL(GetPlaceActions({.m_hasPhoneRoute = true}), (Actions{RouteTo, RouteFrom, AddToMarks}), ());
  // A free walk or ride.
  TEST_EQUAL(GetPlaceActions({.m_isRecording = true}), (Actions{RouteTo, Direction, AddToMarks}), ());

  // By points, with nothing going on: over the map instead of the mark, beside the phone's route instead of the
  // direction.
  for (bool const isMarked : {false, true})
  {
    auto const mark = isMarked ? RemoveFromMarks : AddToMarks;
    PlaceState state = {.m_canGoByPoints = true, .m_isMarked = isMarked};
    TEST_EQUAL(GetPlaceActions(state), (Actions{RouteTo, RouteFrom, ByPoints, Direction}), ());
    state.m_isOnPage = true;
    TEST_EQUAL(GetPlaceActions(state), (Actions{RouteTo, RouteFrom, ByPoints, Direction, mark}), ());
    state.m_hasPhoneRoute = true;
    TEST_EQUAL(GetPlaceActions(state), (Actions{RouteTo, RouteFrom, ByPoints, mark}), ());
    state.m_isOnPage = false;
    TEST_EQUAL(GetPlaceActions(state), (Actions{RouteTo, RouteFrom, ByPoints, mark}), ());
  }
  TEST_EQUAL(GetPlaceActions({.m_isRecording = true, .m_canGoByPoints = true}),
             (Actions{RouteTo, Direction, AddToMarks}), ());
  TEST_EQUAL(GetPlaceActions({.m_isDirectionTarget = true, .m_canGoByPoints = true}), (Actions{ClearDirection}), ());
  for (auto const phase : {OutingPhase::Building, OutingPhase::Preview, OutingPhase::Navigating})
    TEST_EQUAL(GetPlaceActions({.m_phase = phase, .m_canGoByPoints = true}), GetPlaceActions({.m_phase = phase}),
               (phase));

  // Where the direction leads: only out of it, from a tap on its mark or picked during an outing.
  for (bool const isRecording : {false, true})
    for (bool const isMarked : {false, true})
      TEST_EQUAL(GetPlaceActions({.m_isRecording = isRecording, .m_isDirectionTarget = true, .m_isMarked = isMarked}),
                 (Actions{ClearDirection}), ());

  // Planned: no heart, no direction; the same with a free walk going on.
  for (bool const isRecording : {false, true})
  {
    PlaceState state = {.m_phase = OutingPhase::Preview, .m_isRecording = isRecording};
    TEST_EQUAL(GetPlaceActions(state), (Actions{RouteTo, AddStop, RouteFrom}), ());
    state.m_wantedEnd = RouteEnd::Start;
    TEST_EQUAL(GetPlaceActions(state), (Actions{RouteFrom, AddToMarks}), ());
    state.m_wantedEnd = RouteEnd::Finish;
    TEST_EQUAL(GetPlaceActions(state), (Actions{RouteTo, AddToMarks}), ());
    state.m_wantedEnd = RouteEnd::Next;
    TEST_EQUAL(GetPlaceActions(state), (Actions{AddDestination, AddToMarks}), ());
    state.m_isRoutePoint = true;
    TEST_EQUAL(GetPlaceActions(state), (Actions{RemovePoint}), ());
  }
  TEST_EQUAL(GetPlaceActions({.m_phase = OutingPhase::Preview, .m_isAlongTrack = true}), (Actions{RouteTo, AddToMarks}),
             ());

  // Of a route without a finish yet, only its start chosen.
  TEST_EQUAL(GetPlaceActions({.m_wantedEnd = RouteEnd::Start, .m_canGoByPoints = true}),
             (Actions{RouteFrom, AddToMarks}), ());
  TEST_EQUAL(GetPlaceActions({.m_phase = OutingPhase::Preview, .m_isAlongTrack = true, .m_wantedEnd = RouteEnd::Start}),
             (Actions{RouteTo, AddToMarks}), ("A track has its own ends"));
  // A round trip is looked for beside any planned route.
  for (bool const isAlongTrack : {false, true})
  {
    PlaceState loop = {.m_phase = OutingPhase::Preview, .m_isAlongTrack = isAlongTrack};
    loop.m_wantedEnd = RouteEnd::LoopStart;
    TEST_EQUAL(GetPlaceActions(loop), (Actions{RouteFrom, AddToMarks}), ());
    loop.m_wantedEnd = RouteEnd::LoopTowards;
    TEST_EQUAL(GetPlaceActions(loop), (Actions{RouteTo, AddToMarks}), ());
  }

  PlaceState guided = {.m_phase = OutingPhase::Navigating, .m_isRecording = true};
  TEST_EQUAL(GetPlaceActions(guided), (Actions{AddToMarks}), ());
  guided.m_isRoutePoint = true;
  TEST_EQUAL(GetPlaceActions(guided), (Actions{RemovePoint}), ("To skip it"));
}

UNIT_TEST(ScreenLists_Settings)
{
  using enum SettingsRow;
  std::vector<SettingsRow> const watch = {OutingScreenGroup,
                                          Panel,
                                          Compass,
                                          ZoomButtons,
                                          Appearance,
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
                                          BackLeads,
                                          SystemGroup,
                                          Units,
                                          MobileData,
                                          Version};
  TEST_EQUAL(GetSettings(false), watch, ());
  auto wear = watch;
  wear.insert(wear.end() - 1, HealthConnect);
  TEST_EQUAL(GetSettings(true), wear, ());
}

UNIT_TEST(ScreenLists_Cards)
{
  using enum Card;
  WorkoutSession::Config config;
  config.m_isFree = true;
  WorkoutSession session(config, "", 1000, 1'766'000'000'000);
  double mono = 1000;
  // The user walks to this many meters north of the start.
  double place = 0;
  auto const goTo = [&](double meters)
  {
    while (place != meters)
    {
      place += std::clamp(meters - place, -5.0, 5.0);
      activity_journal::Fix fix;
      fix.m_lat = 46.62 + place / 111'195;
      fix.m_lon = 14.30;
      fix.m_horizontalAccuracy = 5;
      fix.m_speed = 5;
      session.OnFix(++mono, fix);
    }
  };
  auto const drop = [&] { TEST(session.DropMark(mono, *session.GetLastPosition()), ()); };
  auto const isBackEnabled = [&](bool expected)
  {
    std::vector<CardItem> const cards = {
        {Pause}, {Mark, session.GetLastPosition().has_value()}, {Back, expected}, {Stop}};
    for (auto const setting : {BackSetting::Track, BackSetting::Shortest, BackSetting::Ask})
    {
      // One rule: the card is enabled exactly when Back has something to offer.
      TEST_EQUAL(GetBackChoices(session, setting).empty(), !expected, (place));
      TEST_EQUAL(GetCards(&session, setting, false), cards, (place));
    }
  };

  // On the approach only Stop is of use; no position yet, near the start: nothing moves.
  TEST_EQUAL(GetCards(nullptr, BackSetting::Ask, true),
             (std::vector<CardItem>{{Pause, false}, {Mark, false}, {Back, false}, {Stop}, {Lap, false}}), ());
  isBackEnabled(false);
  goTo(5);
  isBackEnabled(false);
  goTo(kMinBackMeters);
  isBackEnabled(false);
  goTo(200);
  isBackEnabled(true);
  // At the start again with the mark far: back to the mark, where the meters from the start alone would disable it.
  drop();
  goTo(5);
  isBackEnabled(true);
  // Near both the start and the last mark.
  drop();
  isBackEnabled(false);

  // Laps under the four; Continue in Pause's place.
  goTo(200);
  session.SetPaused(mono, true);
  TEST_EQUAL(GetCards(&session, BackSetting::Track, true),
             (std::vector<CardItem>{{Continue}, {Mark}, {Back}, {Stop}, {Lap}}), ());
}

UNIT_TEST(ScreenLists_Pages)
{
  using enum Page;
  // The cards at once; ahead right after the first fields: wanted at a stop.
  TEST_EQUAL(GetPages({.m_hasAhead = true, .m_hasMoreFields = true, .m_hasRouteHeights = true, .m_heartRates = 2}),
             (std::vector<Page>{Controls, Fields, Ahead, MoreFields, Elevation, HeartRate}), ());
  // A recording without a route, the wrist down: the fields and the charts.
  TEST_EQUAL(GetPages({.m_hasMoreFields = true, .m_heights = 9, .m_hasControls = false}),
             (std::vector<Page>{Fields, MoreFields, Elevation}), ());
  // A route without heights: the way's own, from two of them on. The heart's page the same.
  TEST_EQUAL(GetPages({.m_heights = 1, .m_heartRates = 1}), (std::vector<Page>{Controls, Fields}), ());
  TEST_EQUAL(GetPages({.m_heights = 2, .m_heartRates = 2}), (std::vector<Page>{Controls, Fields, Elevation, HeartRate}),
             ());
}

UNIT_TEST(ScreenLists_SearchCategories)
{
  // The phone's order (search::DisplayedCategories), city and car first.
  std::vector<std::string> const phone = {
      "category_eat",       "category_hotel",     "category_food",     "category_tourism",   "category_wifi",
      "category_transport", "category_fuel",      "category_parking",  "category_shopping",  "category_secondhand",
      "category_atm",       "category_nightlife", "category_children", "category_bank",      "category_entertainment",
      "category_water",     "category_hospital",  "category_pharmacy", "category_recycling", "category_rv",
      "category_police",    "category_toilet",    "category_shelter",  "category_bicycle",   "category_post"};
  auto const keys = GetSearchCategories(phone);
  TEST_EQUAL(keys.size(), phone.size(), ("All of the phone's, none twice"));
  std::vector<std::string> const first = {"category_water",   "category_toilet",   "category_shelter",
                                          "category_eat",     "category_food",     "category_tourism",
                                          "category_bicycle", "category_pharmacy", "category_hospital",
                                          "category_hotel",   "category_transport"};
  TEST_EQUAL(std::vector<std::string>(keys.begin(), keys.begin() + first.size()), first, ());
  // The rest in the phone's order.
  TEST_EQUAL(keys[first.size()], "category_wifi", ());
  TEST_EQUAL(keys.back(), "category_post", ());
  // A key the phone does not have is not made up.
  TEST_EQUAL(GetSearchCategories({"category_post", "category_water"}),
             (std::vector<std::string>{"category_water", "category_post"}), ());
}
UNIT_TEST(ScreenLists_LoopPlace)
{
  // The stop in the middle of the way, else the named one nearest it.
  TEST_EQUAL(GetLoopPlace({"Bahnhofstraße", "Kreuzbergl", "Schrottkogel", "Waidmannsdorf"}), "Schrottkogel", ());
  TEST_EQUAL(GetLoopPlace({"Bahnhofstraße", "", "", "Waidmannsdorf"}), "Waidmannsdorf", ());
  TEST_EQUAL(GetLoopPlace({"", "Kreuzbergl", ""}), "Kreuzbergl", ());
  TEST_EQUAL(GetLoopPlace({"", ""}), "", ());
  TEST_EQUAL(GetLoopPlace({}), "", ());
}

UNIT_TEST(ScreenLists_Numbers)
{
  auto const test = [](std::vector<int> const & numbers, int first, int last, int step)
  {
    TEST_EQUAL(numbers.front(), first, ());
    TEST_EQUAL(numbers.back(), last, ());
    for (size_t i = 1; i < numbers.size(); ++i)
      TEST_EQUAL(numbers[i] - numbers[i - 1], step, (i));
  };
  test(GetLoopLengths(false /* isBicycle */), 1, 60, 1);
  test(GetLoopLengths(true), 5, 200, 5);
  auto rates = GetMaxHeartRates();
  TEST_EQUAL(rates.front(), 0, ("by the age"));
  rates.erase(rates.begin());
  test(rates, 120, 220, 5);

  // From one way of travel to the other, and a length of an earlier build.
  TEST_EQUAL(GetLoopLength(false, 200), 60, ());
  TEST_EQUAL(GetLoopLength(false, 25), 25, ());
  TEST_EQUAL(GetLoopLength(true, 1), 5, ());
  TEST_EQUAL(GetLoopLength(true, 2), 5, ());
  TEST_EQUAL(GetLoopLength(true, 7), 5, ());
  TEST_EQUAL(GetLoopLength(true, 8), 10, ());
  TEST_EQUAL(GetLoopLength(false, 0), 1, ());
}
}  // namespace screen_lists_tests
