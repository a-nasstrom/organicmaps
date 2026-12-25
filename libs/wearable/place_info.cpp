#include "wearable/place_info.hpp"

#include "descriptions/loader.hpp"

#include "editor/ui2oh.hpp"

#include "search/reverse_geocoder.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/ftypes_matcher.hpp"
#include "indexer/map_object.hpp"

#include "platform/localization.hpp"
#include "platform/measurement_utils.hpp"
#include "platform/utm_mgrs_utils.hpp"

#include "coding/string_utf8_multilang.hpp"

#include "base/assert.hpp"
#include "base/string_utils.hpp"

namespace wearable
{
namespace
{
// The protected MapObject::GetLocalizedType is what the phone shows for an object without a name.
class PlaceObject : public osm::MapObject
{
public:
  using MapObject::GetLocalizedType;
};

std::string GetOsmDescription(osm::MapObject const & object, int8_t lang)
{
  auto const value = object.GetMetadata(feature::Metadata::FMD_DESCRIPTION);
  if (value.empty())
    return {};
  auto const descriptions = StringUtf8Multilang::FromBuffer(std::string(value));
  LangsBufferT langs = {lang, StringUtf8Multilang::kDefaultCode, StringUtf8Multilang::kEnglishCode};
  auto description = descriptions.GetBestString(langs);
  if (description.empty())
    description = descriptions.GetFirstString();
  return std::string(description);
}

feature::NameParamsOut GetNames(StringUtf8Multilang const & names, FeatureID const & id, int8_t lang)
{
  feature::NameParamsOut out;
  feature::GetPreferredNames({names, id.m_mwmId.GetInfo()->GetRegionData(), lang, true /* allowTranslit */}, out);
  return out;
}

// "Main Street, 7" of a house, as the search calls it, or its number alone when the street is not known. Empty for the
// rest: a café without a name is told by its type, though it has a number too.
std::string GetHouseAddress(DataSource const & dataSource, FeatureType & feature, int8_t lang)
{
  feature::TypesHolder types(feature);
  types.SortBySpec();
  if (!ftypes::IsAddressChecker::Instance()(types.GetBestType()))
    return {};
  search::ReverseGeocoder::Address address;
  if (!search::ReverseGeocoder(dataSource).GetExactAddress(feature, address, true /* placeAsStreet */))
    return feature.GetHouseNumber();
  auto const street = GetNames(address.m_street.m_multilangName, feature.GetID(), lang);
  return address.FormatStreetHN(std::string(street.GetPrimary()));
}

struct Title
{
  std::string m_primary;
  std::string m_secondary;
  bool m_isType = false;
};

Title GetTitle(DataSource const & dataSource, FeatureType & feature, PlaceObject const & object, int8_t lang)
{
  auto const names = GetNames(object.GetNameMultilang().ToBuffer(), feature.GetID(), lang);
  if (auto const name = names.GetPrimary(); !name.empty())
    return {std::string(name), std::string(names.secondary)};
  if (auto address = GetHouseAddress(dataSource, feature, lang); !address.empty())
    return {std::move(address), {}};
  return {object.GetLocalizedType(), {}, true /* m_isType */};
}

int ToMinutes(osmoh::Time const & time)
{
  return static_cast<int>(time.GetHoursCount() * 60 + time.GetMinutesCount());
}

// Splits the opening time into open shifts around its breaks, as the phone does.
std::vector<std::pair<int, int>> GetShifts(editor::ui::TimeTable const & table)
{
  auto const & opening = table.GetOpeningTime();
  // Equal bounds without breaks are a whole 24-hour span, not an empty shift.
  if (table.GetExcludeTime().empty())
    return {{ToMinutes(opening.GetStart()), ToMinutes(opening.GetEnd())}};

  std::vector<std::pair<int, int>> shifts;
  auto const add = [&shifts](int start, int end)
  {
    // A start later than the end is a shift over midnight.
    if (start != end)
      shifts.emplace_back(start, end);
  };
  int start = ToMinutes(opening.GetStart());
  for (auto const & closed : table.GetExcludeTime())
  {
    add(start, ToMinutes(closed.GetStart()));
    start = ToMinutes(closed.GetEnd());
  }
  add(start, ToMinutes(opening.GetEnd()));
  return shifts;
}

editor::ui::TimeTable const * FindTimeTable(editor::ui::TimeTableSet const & tables, osmoh::Weekday day)
{
  for (auto const & table : tables)
    if (table.GetOpeningDays().contains(day))
      return &table;
  return nullptr;
}
}  // namespace

std::optional<PlaceInfo> GetPlaceInfo(DataSource const & dataSource, FeatureID const & id, std::string const & lang)
{
  if (!id.IsValid() || !id.m_mwmId.IsAlive())
    return {};
  FeaturesLoaderGuard guard(dataSource, id.m_mwmId);
  auto feature = guard.GetFeatureByIndex(id.m_index);
  if (!feature)
    return {};

  PlaceObject object;
  object.SetFromFeatureType(*feature);
  PlaceInfo info;

  auto const deviceLang = StringUtf8Multilang::GetLangIndex(lang);
  auto title = GetTitle(dataSource, *feature, object, deviceLang);
  info.m_title = std::move(title.m_primary);
  info.m_secondaryTitle = std::move(title.m_secondary);
  info.m_types = object.GetLocalizedAllTypes(!title.m_isType /* withMainType */);
  info.m_cuisines = object.FormatCuisines();

  using feature::Metadata;
  info.m_openingHours = object.GetOpeningHours();
  info.m_phones = strings::TokenizeAndTrim<std::string>(object.GetMetadata(Metadata::FMD_PHONE_NUMBER), ";");
  info.m_operator = object.GetMetadata(Metadata::FMD_OPERATOR);
  info.m_level = object.GetMetadata(Metadata::FMD_LEVEL);
  if (auto const wheelchair = object.GetMetadata(Metadata::FMD_WHEELCHAIR); !wheelchair.empty())
    info.m_wheelchair = platform::GetLocalizedTypeName(std::string(wheelchair));
  if (!object.GetMetadata(Metadata::FMD_INTERNET).empty())
    info.m_internet = object.GetInternet();
  info.m_hasAtm = object.HasAtm();
  info.m_elevation = object.GetMetadata(Metadata::FMD_ELE);

  info.m_description = GetOsmDescription(object, deviceLang);
  descriptions::Loader loader(dataSource);
  info.m_wikiDescription = loader.GetWikiDescription(
      id, feature::GetDescriptionLangPriority(id.m_mwmId.GetInfo()->GetRegionData(), deviceLang));
  return info;
}

std::string GetPlaceTitle(DataSource const & dataSource, FeatureID const & id, std::string const & lang)
{
  std::string title;
  if (!id.IsValid() || !id.m_mwmId.IsAlive())
    return title;
  dataSource.ReadFeature([&](FeatureType & feature)
  {
    PlaceObject object;
    object.SetFromFeatureType(feature);
    title = GetTitle(dataSource, feature, object, StringUtf8Multilang::GetLangIndex(lang)).m_primary;
  }, id);
  return title;
}

std::vector<std::string> FormatCoordinates(ms::LatLon const & latLon)
{
  std::vector<std::string> formats = {
      measurement_utils::FormatLatLonAsDMS(latLon.m_lat, latLon.m_lon, false /* withComma */, 2),
      measurement_utils::FormatLatLon(latLon.m_lat, latLon.m_lon, true /* withComma */, 6)};
  if (auto utm = utm_mgrs_utils::FormatUTM(latLon.m_lat, latLon.m_lon); !utm.empty())
    formats.push_back("UTM: " + utm);
  if (auto mgrs = utm_mgrs_utils::FormatMGRS(latLon.m_lat, latLon.m_lon, 5); !mgrs.empty())
    formats.push_back("MGRS: " + mgrs);
  return formats;
}

std::string DebugPrint(OpeningHoursStatus::State state)
{
  switch (state)
  {
  case OpeningHoursStatus::State::Unknown: return "Unknown";
  case OpeningHoursStatus::State::Open: return "Open";
  case OpeningHoursStatus::State::Closed: return "Closed";
  case OpeningHoursStatus::State::AllDay: return "AllDay";
  }
  UNREACHABLE();
}

OpeningHoursStatus GetOpeningHoursStatus(std::string const & openingHours, std::time_t now)
{
  OpeningHoursStatus status;
  if (openingHours.empty())
    return status;
  osmoh::OpeningHours const hours(openingHours);
  if (!hours.IsValid())
    return status;
  if (hours.IsTwentyFourHours())
  {
    status.m_state = OpeningHoursStatus::State::AllDay;
    return status;
  }

  auto const info = hours.GetInfo(now);
  switch (info.state)
  {
  case osmoh::RuleState::Open:
    status.m_state = OpeningHoursStatus::State::Open;
    status.m_nextChange = info.nextTimeClosed;
    break;
  case osmoh::RuleState::Closed:
    status.m_state = OpeningHoursStatus::State::Closed;
    status.m_nextChange = info.nextTimeOpen;
    break;
  case osmoh::RuleState::Unknown: break;
  }
  return status;
}

std::optional<std::vector<ScheduleRow>> GetWeekSchedule(std::string const & openingHours, osmoh::Weekday today)
{
  osmoh::OpeningHours const hours(openingHours);
  if (hours.IsTwentyFourHours())
    return std::vector<ScheduleRow>{};
  editor::ui::TimeTableSet tables;
  if (!editor::MakeTimeTableSet(hours, tables))
    return {};

  // As the phone's list: the week starts today, and a row joins the following days with the same time
  // table, or closed as it is.
  auto const dayAt = [today](int i) { return static_cast<osmoh::Weekday>((static_cast<int>(today) - 1 + i) % 7 + 1); };
  std::vector<ScheduleRow> rows;
  for (int first = 0, last = 0; first < 7; first = ++last)
  {
    auto const * table = FindTimeTable(tables, dayAt(first));
    while (last + 1 < 7 && FindTimeTable(tables, dayAt(last + 1)) == table)
      ++last;
    ScheduleRow & row = rows.emplace_back();
    row.m_firstDay = dayAt(first);
    row.m_lastDay = dayAt(last);
    if (table)
    {
      row.m_allDay = table->IsTwentyFourHours();
      if (!row.m_allDay)
        row.m_shifts = GetShifts(*table);
    }
  }
  return rows;
}
}  // namespace wearable
