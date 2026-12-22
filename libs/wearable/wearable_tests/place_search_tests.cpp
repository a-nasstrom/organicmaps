#include "testing/testing.hpp"

#include "wearable/place_search.hpp"
#include "wearable/wearable_framework.hpp"

#include "indexer/categories_holder.hpp"
#include "indexer/classificator.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/ftypes_matcher.hpp"
#include "indexer/scales.hpp"

#include "platform/platform.hpp"

#include "search/utils.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/stl_helpers.hpp"

#include <condition_variable>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace place_search_tests
{
using namespace wearable;

// Waits for the last results of a search.
std::vector<FoundPlace> Find(PlaceSearch & search, std::string const & query, bool isCategory,
                             m2::RectD const & viewport)
{
  std::mutex mutex;
  std::condition_variable done;
  bool finished = false;
  std::vector<FoundPlace> found;
  search.Search(query, isCategory, viewport.Center(), viewport, [&](std::vector<FoundPlace> results, bool last)
  {
    std::lock_guard lock(mutex);
    found = std::move(results);
    finished = last;
    if (last)
      done.notify_one();
  });
  std::unique_lock lock(mutex);
  done.wait(lock, [&] { return finished; });
  return found;
}

UNIT_TEST(PlaceSearch_CategoryKeys)
{
  // The categories are read with the classificator, which the framework loads.
  WearableFramework framework({});
  auto const & keys = PlaceSearch::GetCategoryKeys();
  TEST(!keys.empty(), ());
  // A hiker's and a rider's first (wearable::screen::GetSearchCategories), none of the phone's left out.
  TEST_EQUAL(keys.front(), "category_water", ());
  TEST_EQUAL(keys[1], "category_toilet", ());
  TEST_EQUAL(keys[2], "category_shelter", ());
  TEST(base::IsExist(keys, std::string("category_fuel")), ());
}

UNIT_TEST(PlaceSearch_ShelterAndBicycleTypes)
{
  // What the two categories find (data/categories.txt), and nothing else.
  WearableFramework framework({});
  auto const types = [](std::string const & name, std::string const & locale)
  {
    auto found = search::GetCategoryTypes(name, locale, GetDefaultCategories());
    base::SortUnique(found);
    std::set<std::string> names;
    for (auto const type : found)
      names.insert(classif().GetReadableObjectName(type));
    return names;
  };
  std::set<std::string> const shelters = {"amenity-shelter", "amenity-shelter-basic_hut", "amenity-shelter-lean_to",
                                          "tourism-alpine_hut", "tourism-wilderness_hut"};
  std::set<std::string> const bicycles = {"amenity-bicycle_parking", "amenity-bicycle_rental",
                                          "amenity-bicycle_repair_station", "shop-bicycle"};
  for (auto const & [name, locale] : {std::pair{"Shelter", "en"}, {"Укрытие", "ru"}, {"Schutzhütte", "de"}})
    TEST_EQUAL(types(name, locale), shelters, (name));
  for (auto const & [name, locale] : {std::pair{"Bicycle", "en"}, {"Велосипед", "ru"}, {"Fahrrad", "de"}})
    TEST_EQUAL(types(name, locale), bicycles, (name));
}

UNIT_TEST(PlaceSearch_NoBusShelters)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto & dataSource = framework.GetDataSource();
  auto const bus = classif().GetTypeByPath({"amenity", "shelter", "public_transport"});
  std::optional<m2::PointD> stop;
  dataSource.ForEachInRect([&](FeatureType & f)
  {
    if (!stop && f.GetGeomType() == feature::GeomType::Point && feature::TypesHolder(f).Has(bus))
      stop = f.GetCenter();
  }, framework.GetCountryMapsBounds(), scales::GetUpperScale());
  TEST(stop, ());

  // Right at a bus stop: its shelter is the nearest one, and is not listed.
  PlaceSearch search(dataSource, "en");
  search.OnMapsChanged();
  auto const viewport = mercator::RectByCenterXYAndSizeInMeters(*stop, 1000);
  for (auto const & place : Find(search, "Shelter ", true /* isCategory */, viewport))
    dataSource.ReadFeature([&](FeatureType & f) { TEST(!feature::TypesHolder(f).Has(bus), (f.GetID())); },
                           place.m_featureId);
}

UNIT_TEST(PlaceSearch_ByNameAndCategory)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto const viewport = framework.GetCountryMapsBounds();

  // A named cafe of the map, to look for by its name and by its category.
  std::string name;
  framework.GetDataSource().ForEachInRect([&](FeatureType & f)
  {
    if (!name.empty() || f.GetGeomType() != feature::GeomType::Point)
      return;
    auto const featureName = f.GetName(StringUtf8Multilang::kDefaultCode);
    if (featureName.empty() || !ftypes::IsEatChecker::Instance()(f))
      return;
    name = featureName;
  }, viewport, scales::GetUpperScale());
  TEST(!name.empty(), ());

  PlaceSearch search(framework.GetDataSource(), "en");
  search.OnMapsChanged();

  auto found = Find(search, name, false /* isCategory */, viewport);
  TEST(!found.empty(), (name));
  TEST_EQUAL(found.front().m_name, name, ());
  TEST(found.front().m_featureId.IsValid(), ());
  TEST(viewport.IsPointInside(found.front().m_point), ());

  found = Find(search, "Where to eat ", true /* isCategory */, viewport);
  TEST(!found.empty(), ());
  for (auto const & place : found)
    TEST(!place.m_type.empty(), (place.m_name));
}
// A query with the name of a region is matched against the regions the maps belong to (countries.json's
// affiliations), as Storage gives them to the phone's search.
UNIT_TEST(PlaceSearch_RegionName)
{
  WearableFramework framework({});
  // The regions are the World map's.
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "World.mwm")), ());
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto const viewport = framework.GetCountryMapsBounds();
  PlaceSearch search(framework.GetDataSource(), "en");
  search.OnMapsChanged();
  for (std::string const query : {"Belarus", "Minsk", "Andorra", "Papa"})
    Find(search, query, false /* isCategory */, viewport);
}

UNIT_TEST(PlaceSearch_TellingName)
{
  TEST(IsTellingName("Gailweg"), ());
  TEST(IsTellingName("A2"), ());
  TEST(!IsTellingName(""), ());
  TEST(!IsTellingName("8"), ());
  TEST(!IsTellingName("12 3"), ());
  // Coordinates are no name (the full run: old outings named "(46.618133 14.316736)").
  TEST(!IsTellingName("(46.618133 14.316736)"), ());
  TEST(!IsTellingName("-45.5, 120.25"), ());
  TEST(IsTellingName("Wörthersee"), ());
  TEST(IsTellingName("Клагенфурт"), ());
}

UNIT_TEST(PlaceSearch_NameNear)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto & dataSource = framework.GetDataSource();
  auto const bounds = framework.GetCountryMapsBounds();

  // A point of a named street of the map is called by it, or by a street nearer to it.
  m2::PointD point;
  std::string street;
  dataSource.ForEachInRect([&](FeatureType & f)
  {
    if (!street.empty() || f.GetGeomType() != feature::GeomType::Line ||
        !ftypes::IsStreetOrSquareChecker::Instance()(f))
      return;
    auto const name = f.GetName(StringUtf8Multilang::kDefaultCode);
    if (name.empty())
      return;
    f.ParseGeometry(scales::GetUpperScale());
    point = f.GetPoint(f.GetPointsCount() / 2);
    street = name;
  }, bounds, scales::GetUpperScale());
  TEST(!street.empty(), ());
  TEST(!GetNameNear(dataSource, point).empty(), (street));

  // Far out of the maps there is nothing.
  TEST(GetNameNear(dataSource, mercator::FromLatLon(-45, -120)).empty(), ());

  // An outing is called by its name when it tells something, else by the place nearest its start (the full run's
  // screen audit, S12), else not at all.
  TEST_EQUAL(GetOutingName(dataSource, "Wörthersee", point), "Wörthersee", ());
  TEST_EQUAL(GetOutingName(dataSource, "(53.9 27.5)", point), GetNameNear(dataSource, point), ());
  TEST_EQUAL(GetOutingName(dataSource, "", point), GetNameNear(dataSource, point), ());
  TEST_EQUAL(GetOutingName(dataSource, "", mercator::FromLatLon(-45, -120)), "", ());
}
}  // namespace place_search_tests
