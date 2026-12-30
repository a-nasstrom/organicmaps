#include "wearable/screen_lists.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cstdlib>

namespace wearable::screen
{
namespace
{
std::vector<int> GetNumbers(int first, int last, int step)
{
  std::vector<int> numbers;
  for (int number = first; number <= last; number += step)
    numbers.push_back(number);
  return numbers;
}

// Nothing of the phone's guidance is over the map: here it is gone on with and ended.
void AddPhoneGuidance(std::vector<MenuEntry> & entries)
{
  entries.insert(entries.end(), {MenuEntry::GoOnWithWatch, MenuEntry::StopPhone});
}
}  // namespace

std::vector<MenuEntry> GetMenu(MenuState const & state)
{
  std::vector<MenuEntry> entries;
  if (state.m_isActive)
    entries.push_back(MenuEntry::Stop);
  else if (state.m_isPhoneGuiding)
    AddPhoneGuidance(entries);
  else if (state.m_hasPhoneRoute)
    entries.push_back(MenuEntry::PhoneRoute);
  if (state.m_hasDirection)
    entries.push_back(MenuEntry::ClearDirection);
  entries.push_back(MenuEntry::StartGroup);
  if (!state.m_isRecording)
    entries.push_back(MenuEntry::Record);
  entries.insert(entries.end(),
                 {MenuEntry::RoundTrip, MenuEntry::PlaceGroup, MenuEntry::Search, MenuEntry::Bookmarks,
                  MenuEntry::Trails, MenuEntry::MoreGroup, MenuEntry::History, MenuEntry::Maps, MenuEntry::Layers});
  if (state.m_hasPosition)
    entries.push_back(MenuEntry::ShareLocation);
  entries.push_back(MenuEntry::Settings);
  return entries;
}

std::vector<MenuEntry> GetOutingMenu(MenuState const & state)
{
  std::vector<MenuEntry> entries;
  if (state.m_isPhoneGuiding)
    AddPhoneGuidance(entries);
  if (state.m_hasDirection)
    entries.push_back(MenuEntry::ClearDirection);
  if (state.m_canSkipStop)
    entries.push_back(MenuEntry::SkipStop);
  entries.insert(entries.end(), {MenuEntry::PickPoint, MenuEntry::Layers});
  if (state.m_hasPosition)
    entries.push_back(MenuEntry::ShareLocation);
  entries.push_back(MenuEntry::Settings);
  return entries;
}

std::vector<PlaceAction> GetPlaceActions(PlaceState const & state)
{
  using enum PlaceAction;
  if (state.m_isRoutePoint)
    return {RemovePoint};
  if (state.m_isDirectionTarget)
    return {ClearDirection};
  auto const mark = state.m_isMarked ? RemoveFromMarks : AddToMarks;
  // A place does not change the route being followed.
  if (state.m_phase == OutingPhase::Navigating)
    return {mark};
  if (state.m_wantedEnd && (!state.m_isAlongTrack || IsOfLoop(*state.m_wantedEnd)))
  {
    switch (*state.m_wantedEnd)
    {
    case RouteEnd::Start:
    case RouteEnd::LoopStart: return {RouteFrom, mark};
    case RouteEnd::Finish:
    case RouteEnd::LoopTowards: return {RouteTo, mark};
    case RouteEnd::Next: return {AddDestination, mark};
    }
  }
  if (state.m_phase != OutingPhase::Idle && !state.m_isAlongTrack)
    return {RouteTo, AddStop, RouteFrom};
  if (state.m_phase == OutingPhase::Idle && !state.m_isRecording && state.m_canGoByPoints)
  {
    // Four over the map: a fifth has no room there.
    if (state.m_hasPhoneRoute)
      return {RouteTo, RouteFrom, ByPoints, mark};
    if (state.m_isOnPage)
      return {RouteTo, RouteFrom, ByPoints, Direction, mark};
    return {RouteTo, RouteFrom, ByPoints, Direction};
  }
  std::vector<PlaceAction> actions = {RouteTo};
  // An outing goes from where the user is; a track has its own start.
  if (state.m_phase == OutingPhase::Idle && !state.m_isRecording)
    actions.push_back(RouteFrom);
  if (state.m_phase == OutingPhase::Idle && !state.m_hasPhoneRoute)
    actions.push_back(Direction);
  actions.push_back(mark);
  return actions;
}

std::vector<SettingsRow> GetSettings(bool hasHealthConnect)
{
  using enum SettingsRow;
  std::vector<SettingsRow> rows = {OutingScreenGroup,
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
                                   MobileData};
  if (hasHealthConnect)
    rows.push_back(HealthConnect);
  rows.push_back(Version);
  return rows;
}

std::vector<CardItem> GetCards(WorkoutSession const * session, BackSetting setting, bool countsLaps)
{
  bool const isPausedByUser = session && session->IsPausedByUser();
  bool const canMark = session && session->GetLastPosition();
  bool const canGoBack = session && !GetBackChoices(*session, setting).empty();
  std::vector<CardItem> cards = {{isPausedByUser ? Card::Continue : Card::Pause, session != nullptr},
                                 {Card::Mark, canMark},
                                 {Card::Back, canGoBack},
                                 {Card::Stop}};
  if (countsLaps)
    cards.push_back({Card::Lap, session != nullptr});
  return cards;
}

std::vector<Page> GetPages(PagesState const & state)
{
  std::vector<Page> pages;
  if (state.m_hasControls)
    pages.push_back(Page::Controls);
  pages.push_back(Page::Fields);
  if (state.m_hasAhead)
    pages.push_back(Page::Ahead);
  if (state.m_hasMoreFields)
    pages.push_back(Page::MoreFields);
  if (state.m_hasRouteHeights || state.m_heights >= kMinChartSamples)
    pages.push_back(Page::Elevation);
  if (state.m_heartRates >= kMinChartSamples)
    pages.push_back(Page::HeartRate);
  return pages;
}

std::vector<std::string> GetSearchCategories(std::vector<std::string> const & phoneKeys)
{
  // The huts are both a shelter and lodging, which holds the camp sites too (data/categories.txt).
  static char const * const kFirst[] = {"category_water",   "category_toilet",   "category_shelter",
                                        "category_eat",     "category_food",     "category_tourism",
                                        "category_bicycle", "category_pharmacy", "category_hospital",
                                        "category_hotel",   "category_transport"};
  std::vector<std::string> keys;
  for (char const * key : kFirst)
    if (std::find(phoneKeys.begin(), phoneKeys.end(), key) != phoneKeys.end())
      keys.emplace_back(key);
  for (auto const & key : phoneKeys)
    if (std::find(keys.begin(), keys.end(), key) == keys.end())
      keys.push_back(key);
  return keys;
}

std::string GetLoopPlace(std::vector<std::string> const & stopNames)
{
  // From the middle outward, the farther half first at a tie: the way's far side is what it goes round.
  auto const size = static_cast<int>(stopNames.size());
  for (int offset = 0; offset <= size / 2; ++offset)
  {
    for (int const i : {size / 2 + offset, size / 2 - offset})
      if (i >= 0 && i < size && !stopNames[i].empty())
        return stopNames[i];
  }
  return {};
}

std::vector<int> GetLoopLengths(bool isBicycle)
{
  return isBicycle ? GetNumbers(5, 200, 5) : GetNumbers(1, 60, 1);
}

int GetLoopLength(bool isBicycle, int length)
{
  auto const lengths = GetLoopLengths(isBicycle);
  return *std::min_element(lengths.begin(), lengths.end(),
                           [length](int l, int r) { return std::abs(l - length) < std::abs(r - length); });
}

std::vector<int> GetMaxHeartRates()
{
  // Of anyone from a long retired to a child.
  auto rates = GetNumbers(120, 220, 5);
  rates.insert(rates.begin(), 0);
  return rates;
}

std::string DebugPrint(MenuEntry entry)
{
  switch (entry)
  {
  case MenuEntry::Stop: return "Stop";
  case MenuEntry::PhoneRoute: return "PhoneRoute";
  case MenuEntry::GoOnWithWatch: return "GoOnWithWatch";
  case MenuEntry::StopPhone: return "StopPhone";
  case MenuEntry::ClearDirection: return "ClearDirection";
  case MenuEntry::SkipStop: return "SkipStop";
  case MenuEntry::StartGroup: return "StartGroup";
  case MenuEntry::Record: return "Record";
  case MenuEntry::RoundTrip: return "RoundTrip";
  case MenuEntry::PlaceGroup: return "PlaceGroup";
  case MenuEntry::Search: return "Search";
  case MenuEntry::PickPoint: return "PickPoint";
  case MenuEntry::Bookmarks: return "Bookmarks";
  case MenuEntry::Trails: return "Trails";
  case MenuEntry::MoreGroup: return "MoreGroup";
  case MenuEntry::History: return "History";
  case MenuEntry::Maps: return "Maps";
  case MenuEntry::Layers: return "Layers";
  case MenuEntry::ShareLocation: return "ShareLocation";
  case MenuEntry::Settings: return "Settings";
  }
  UNREACHABLE();
}

std::string DebugPrint(PlaceAction action)
{
  switch (action)
  {
  case PlaceAction::RouteTo: return "RouteTo";
  case PlaceAction::RouteFrom: return "RouteFrom";
  case PlaceAction::AddStop: return "AddStop";
  case PlaceAction::AddDestination: return "AddDestination";
  case PlaceAction::RemovePoint: return "RemovePoint";
  case PlaceAction::Direction: return "Direction";
  case PlaceAction::ClearDirection: return "ClearDirection";
  case PlaceAction::AddToMarks: return "AddToMarks";
  case PlaceAction::RemoveFromMarks: return "RemoveFromMarks";
  case PlaceAction::ByPoints: return "ByPoints";
  }
  UNREACHABLE();
}

std::string DebugPrint(SettingsRow row)
{
  switch (row)
  {
  case SettingsRow::MapGroup: return "MapGroup";
  case SettingsRow::Appearance: return "Appearance";
  case SettingsRow::StartCountdown: return "StartCountdown";
  case SettingsRow::Compass: return "Compass";
  case SettingsRow::AutoZoom: return "AutoZoom";
  case SettingsRow::ZoomButtons: return "ZoomButtons";
  case SettingsRow::LargeLabels: return "LargeLabels";
  case SettingsRow::BookmarkNames: return "BookmarkNames";
  case SettingsRow::OutingGroup: return "OutingGroup";
  case SettingsRow::AutoPause: return "AutoPause";
  case SettingsRow::Laps: return "Laps";
  case SettingsRow::StopConfirmation: return "StopConfirmation";
  case SettingsRow::TurnTaps: return "TurnTaps";
  case SettingsRow::Voice: return "Voice";
  case SettingsRow::GpsAccuracy: return "GpsAccuracy";
  case SettingsRow::MaxHeartRate: return "MaxHeartRate";
  case SettingsRow::RoutingOptions: return "RoutingOptions";
  case SettingsRow::BackLeads: return "BackLeads";
  case SettingsRow::OutingScreenGroup: return "OutingScreenGroup";
  case SettingsRow::Panel: return "Panel";
  case SettingsRow::SystemGroup: return "SystemGroup";
  case SettingsRow::Units: return "Units";
  case SettingsRow::MobileData: return "MobileData";
  case SettingsRow::HealthConnect: return "HealthConnect";
  case SettingsRow::Version: return "Version";
  }
  UNREACHABLE();
}

std::string DebugPrint(Card card)
{
  switch (card)
  {
  case Card::Pause: return "Pause";
  case Card::Continue: return "Continue";
  case Card::Mark: return "Mark";
  case Card::Back: return "Back";
  case Card::Stop: return "Stop";
  case Card::Lap: return "Lap";
  }
  UNREACHABLE();
}

std::string DebugPrint(CardItem const & item)
{
  return DebugPrint(item.m_card) + (item.m_isEnabled ? "" : " disabled");
}

std::string DebugPrint(Page page)
{
  switch (page)
  {
  case Page::Controls: return "Controls";
  case Page::Fields: return "Fields";
  case Page::Ahead: return "Ahead";
  case Page::MoreFields: return "MoreFields";
  case Page::Elevation: return "Elevation";
  case Page::HeartRate: return "HeartRate";
  }
  UNREACHABLE();
}
}  // namespace wearable::screen
