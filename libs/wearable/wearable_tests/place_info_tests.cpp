#include "testing/testing.hpp"

#include "wearable/place_info.hpp"
#include "wearable/wearable_framework.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/ftypes_matcher.hpp"
#include "indexer/scales.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/logging.hpp"

#include <ctime>
#include <string>
#include <utility>
#include <vector>

namespace place_info_tests
{
using namespace wearable;
using osmoh::Weekday;
using State = OpeningHoursStatus::State;

class FakeMeasurer : public cpu_render::TextMeasurer
{
public:
  m2::PointF Measure(std::string const & text, float fontSize) const override
  {
    return {fontSize * 0.5f * text.size(), fontSize};
  }
};

// Local time, as the opening hours are read.
std::time_t MakeTime(int year, int month, int day, int hour, int minute)
{
  std::tm tm = {};
  tm.tm_year = year - 1900;
  tm.tm_mon = month - 1;
  tm.tm_mday = day;
  tm.tm_hour = hour;
  tm.tm_min = minute;
  tm.tm_isdst = -1;
  return std::mktime(&tm);
}

UNIT_TEST(PlaceInfo_OpeningHoursStatus)
{
  // A Monday.
  auto const morning = MakeTime(2026, 12, 7, 8, 0);
  auto const noon = MakeTime(2026, 12, 7, 12, 0);

  TEST_EQUAL(GetOpeningHoursStatus("", noon).m_state, State::Unknown, ());
  TEST_EQUAL(GetOpeningHoursStatus("not hours", noon).m_state, State::Unknown, ());
  TEST_EQUAL(GetOpeningHoursStatus("24/7", noon).m_state, State::AllDay, ());

  auto status = GetOpeningHoursStatus("Mo-Fr 09:00-18:00", noon);
  TEST_EQUAL(status.m_state, State::Open, ());
  TEST_EQUAL(status.m_nextChange, MakeTime(2026, 12, 7, 18, 0), ());

  status = GetOpeningHoursStatus("Mo-Fr 09:00-18:00", morning);
  TEST_EQUAL(status.m_state, State::Closed, ());
  TEST_EQUAL(status.m_nextChange, MakeTime(2026, 12, 7, 9, 0), ());
}

UNIT_TEST(PlaceInfo_WeekSchedule)
{
  TEST(GetWeekSchedule("24/7", Weekday::Monday)->empty(), ());

  // From Wednesday: the working days with a lunch break, then the weekend closed, then Monday and Tuesday.
  auto const rows = GetWeekSchedule("Mo-Fr 09:00-18:00; Mo-Fr 13:00-14:00 off", Weekday::Wednesday);
  TEST(rows, ());
  TEST_EQUAL(rows->size(), 3, ());

  auto const & workdays = (*rows)[0];
  TEST_EQUAL(workdays.m_firstDay, Weekday::Wednesday, ());
  TEST_EQUAL(workdays.m_lastDay, Weekday::Friday, ());
  TEST(!workdays.m_allDay, ());
  std::vector<std::pair<int, int>> const shifts = {{9 * 60, 13 * 60}, {14 * 60, 18 * 60}};
  TEST_EQUAL(workdays.m_shifts, shifts, ());

  auto const & weekend = (*rows)[1];
  TEST_EQUAL(weekend.m_firstDay, Weekday::Saturday, ());
  TEST_EQUAL(weekend.m_lastDay, Weekday::Sunday, ());
  TEST(weekend.m_shifts.empty(), ());

  TEST_EQUAL((*rows)[2].m_firstDay, Weekday::Monday, ());
  TEST_EQUAL((*rows)[2].m_lastDay, Weekday::Tuesday, ());
  TEST_EQUAL((*rows)[2].m_shifts, shifts, ());

  // Over midnight, all day.
  auto const night = GetWeekSchedule("Fr 22:00-04:00; Sa 00:00-24:00", Weekday::Friday);
  TEST(night, ());
  TEST_EQUAL((*night)[0].m_shifts, (std::vector<std::pair<int, int>>{{22 * 60, 4 * 60}}), ());
  TEST((*night)[1].m_allDay, ());
}

UNIT_TEST(PlaceInfo_Coordinates)
{
  auto const formats = FormatCoordinates({53.9, 27.56});
  TEST_EQUAL(formats.size(), 4, (formats));
  TEST_EQUAL(formats[1], "53.9, 27.56", ());
  TEST(formats[2].starts_with("UTM: 35U"), (formats[2]));
  TEST(formats[3].starts_with("MGRS: 35U"), (formats[3]));

  // Near the pole only degrees: UTM and MGRS end at 84° north.
  TEST_EQUAL(FormatCoordinates({85, 10}).size(), 2, ());
}

UNIT_TEST(PlaceInfo_FromMap)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto const & dataSource = framework.GetDataSource();

  // A named place with opening hours, as the map has them.
  FeatureID id;
  std::string name, hours;
  dataSource.ForEachInRect([&](FeatureType & f)
  {
    if (id.IsValid() || f.GetGeomType() != feature::GeomType::Point)
      return;
    auto const featureHours = f.GetMetadata(feature::Metadata::FMD_OPEN_HOURS);
    auto const featureName = f.GetName(StringUtf8Multilang::kDefaultCode);
    if (featureHours.empty() || featureName.empty())
      return;
    id = f.GetID();
    name = featureName;
    hours = featureHours;
  }, framework.GetCountryMapsBounds(), scales::GetUpperScale());
  TEST(id.IsValid(), ());

  auto const info = GetPlaceInfo(dataSource, id, "en");
  TEST(info, ());
  TEST(!info->m_title.empty(), ());
  TEST(!info->m_types.empty(), (info->m_title));
  TEST_EQUAL(info->m_openingHours, hours, ());

  TEST(!GetPlaceInfo(dataSource, FeatureID(), "en"), ());
}

// A house is called by its address as the search calls it, not by its number or "Address".
UNIT_TEST(PlaceInfo_House)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto const & dataSource = framework.GetDataSource();

  std::vector<std::pair<FeatureID, std::string>> houses;
  dataSource.ForEachInRect(
      [&](FeatureType & f)
  {
    if (!f.GetHouseNumber().empty() && !f.HasName() && ftypes::IsBuildingChecker::Instance()(f))
      houses.emplace_back(f.GetID(), f.GetHouseNumber());
  }, mercator::RectByCenterXYAndSizeInMeters(mercator::FromLatLon(53.8983673, 27.560646), 500),
      scales::GetUpperScale());
  TEST_GREATER(houses.size(), 10, ());

  size_t withStreet = 0;
  for (auto const & [id, number] : houses)
  {
    auto const title = GetPlaceTitle(dataSource, id, "ru");
    auto const info = GetPlaceInfo(dataSource, id, "ru");
    TEST_EQUAL(title, info->m_title, ());
    if (title.ends_with(", " + number))
      ++withStreet;
    else
      LOG(LINFO, (number, "is", title));
  }
  TEST_GREATER(withStreet, houses.size() / 2, (houses.size()));

  TEST_EQUAL(GetPlaceTitle(dataSource, FeatureID(), "en"), "", ());
}

UNIT_TEST(PlaceInfo_TapTargets)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  Viewport const viewport{mercator::FromLatLon(53.8983673, 27.560646), 17, 416, 496};
  auto const tiles = framework.GetVisibleTiles(viewport);
  for (auto const & tile : tiles)
    framework.RenderTile(tile.m_key);
  auto const placed = framework.PlaceOverlays(viewport, tiles, FakeMeasurer());

  // A tap on an icon of the map tells about its object.
  size_t withFeature = 0;
  for (auto const & target : placed.m_targets)
  {
    if (!target.m_featureId.IsValid())
      continue;
    ++withFeature;
    TEST(GetPlaceInfo(framework.GetDataSource(), target.m_featureId, "en"), (target.m_name));
  }
  TEST_GREATER(withFeature, 0, ());
}
}  // namespace place_info_tests
