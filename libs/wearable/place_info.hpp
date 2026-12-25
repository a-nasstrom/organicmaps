#pragma once

#include "indexer/feature_decl.hpp"
#include "indexer/feature_utils.hpp"

#include "geometry/latlon.hpp"

#include "opening_hours/opening_hours.hpp"

#include <ctime>
#include <optional>
#include <string>
#include <vector>

class DataSource;

namespace wearable
{
// What the phone's place page tells about a map object, without editing.
struct PlaceInfo
{
  // See GetPlaceTitle.
  std::string m_title;
  // The name in another language, as the phone's second title.
  std::string m_secondaryTitle;
  // Localized types separated by feature::kFieldsSeparator, without the one in the title.
  std::string m_types;
  std::string m_cuisines;
  // As in OSM, see GetOpeningHoursStatus.
  std::string m_openingHours;
  std::vector<std::string> m_phones;
  std::string m_operator;
  std::string m_level;
  // Localized, as "Wheelchair accessible"; empty when not known.
  std::string m_wheelchair;
  feature::Internet m_internet = feature::Internet::Unknown;
  bool m_hasAtm = false;
  // Meters, as in OSM.
  std::string m_elevation;
  std::string m_description;
  // HTML of the Wikipedia article's beginning, from the map.
  std::string m_wikiDescription;
};

// Nothing when the feature cannot be read. `lang` is the language of the names, as of the map labels.
std::optional<PlaceInfo> GetPlaceInfo(DataSource const & dataSource, FeatureID const & id, std::string const & lang);

// What a map object is called wherever it is told: its name; of a house without one its address, "Main Street, 7", as
// in the search; else its localized type. Empty when the feature cannot be read.
std::string GetPlaceTitle(DataSource const & dataSource, FeatureID const & id, std::string const & lang);

struct OpeningHoursStatus
{
  enum class State
  {
    Unknown,
    Open,
    Closed,
    // Open 24/7.
    AllDay,
  };

  State m_state = State::Unknown;
  // When it closes while open, or opens while closed; 0 when not known.
  std::time_t m_nextChange = 0;
};

// The point in the formats the phone's place page cycles through, as it shows them: degrees, minutes and
// seconds; decimal degrees; UTM; MGRS. A format unavailable there is skipped.
std::vector<std::string> FormatCoordinates(ms::LatLon const & latLon);

std::string DebugPrint(OpeningHoursStatus::State state);

// As the phone's place page shows the opening hours now.
OpeningHoursStatus GetOpeningHoursStatus(std::string const & openingHours, std::time_t now);

// A row of the week as the phone lists it: a day, or the following days with the same hours.
struct ScheduleRow
{
  osmoh::Weekday m_firstDay = osmoh::Weekday::None;
  osmoh::Weekday m_lastDay = osmoh::Weekday::None;
  bool m_allDay = false;
  // Minutes from midnight of the open shifts around the breaks; none when closed.
  std::vector<std::pair<int, int>> m_shifts;
};

// The week from today; no rows when open 24/7; nothing when the hours cannot be listed so.
std::optional<std::vector<ScheduleRow>> GetWeekSchedule(std::string const & openingHours, osmoh::Weekday today);
}  // namespace wearable
