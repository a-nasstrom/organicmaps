#include "testing/testing.hpp"

#include "wearable/screen_lists.hpp"

#include <string>
#include <vector>

namespace screen_lists_tests
{
using namespace wearable::screen;

UNIT_TEST(ScreenLists_Menu)
{
  using enum MenuEntry;
  // Nothing goes on: the two ways to start an outing first, what is set up once last.
  TEST_EQUAL(
      GetMenu({.m_hasPosition = true}),
      (std::vector<MenuEntry>{Record, Trails, Search, Bookmarks, History, Maps, Layers, ShareLocation, Settings}), ());
  // A recording runs: Stop on top, no second recording; no position, nothing to share.
  TEST_EQUAL(GetMenu({.m_isActive = true, .m_hasPhoneRoute = true, .m_isRecording = true}),
             (std::vector<MenuEntry>{Stop, Trails, Search, Bookmarks, History, Maps, Layers, Settings}), ());
  // The phone navigates and nothing goes on here: its route on top.
  TEST_EQUAL(GetMenu({.m_hasPhoneRoute = true}).front(), PhoneRoute, ());
}

UNIT_TEST(ScreenLists_Settings)
{
  using enum SettingsRow;
  std::vector<SettingsRow> const watch = {MapGroup,         Appearance,    Compass,     AutoZoom,    ZoomButtons,
                                          LargeLabels,      BookmarkNames, OutingGroup, AutoPause,   Laps,
                                          StopConfirmation, TurnTaps,      Voice,       GpsAccuracy, MaxHeartRate,
                                          RoutingOptions,   SystemGroup,   Units,       MobileData,  Version};
  TEST_EQUAL(GetSettings(false), watch, ());
  auto wear = watch;
  wear.insert(wear.end() - 1, HealthConnect);
  TEST_EQUAL(GetSettings(true), wear, ());
}

UNIT_TEST(ScreenLists_Controls)
{
  using enum Control;
  TEST_EQUAL(GetControls(false, false), (std::vector<Control>{Pause, Stop}), ());
  TEST_EQUAL(GetControls(true, true), (std::vector<Control>{Pause, Lap, Stop, BackToStart}), ());
}

UNIT_TEST(ScreenLists_Cards)
{
  using enum Card;
  // No position yet, at the start, just at the limit: the way back is disabled, and nothing moves.
  std::vector<CardItem> const atStart = {{Pause}, {Mark}, {Back, false}, {Stop}};
  TEST_EQUAL(GetCards({}), atStart, ());
  TEST_EQUAL(GetCards({.m_metersFromStart = 0}), atStart, ());
  TEST_EQUAL(GetCards({.m_metersFromStart = kMinBackMeters}), atStart, ());
  TEST_EQUAL(GetCards({.m_metersFromStart = kMinBackMeters + 1}),
             (std::vector<CardItem>{{Pause}, {Mark}, {Back}, {Stop}}), ());
  // Laps under the four; Continue in Pause's place.
  TEST_EQUAL(GetCards({.m_isPausedByUser = true, .m_metersFromStart = 900, .m_countsLaps = true}),
             (std::vector<CardItem>{{Continue}, {Mark}, {Back}, {Stop}, {Lap}}), ());
}

UNIT_TEST(ScreenLists_Pages)
{
  using enum Page;
  // Ahead right after the first fields: wanted at a stop.
  TEST_EQUAL(GetPages({.m_hasAhead = true, .m_hasMoreFields = true, .m_hasElevation = true, .m_hasHeartRate = true}),
             (std::vector<Page>{Fields, Ahead, Controls, MoreFields, Elevation, HeartRate}), ());
  // A recording without a route, the wrist down: the fields and the charts.
  TEST_EQUAL(GetPages({.m_hasMoreFields = true, .m_hasElevation = true, .m_hasControls = false}),
             (std::vector<Page>{Fields, MoreFields, Elevation}), ());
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
}  // namespace screen_lists_tests
