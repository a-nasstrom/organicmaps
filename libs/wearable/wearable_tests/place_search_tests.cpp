#include "testing/testing.hpp"

#include "wearable/place_search.hpp"
#include "wearable/wearable_framework.hpp"

#include "indexer/categories_holder.hpp"
#include "indexer/classificator.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_algo.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/ftypes_matcher.hpp"
#include "indexer/scales.hpp"

#include "platform/platform.hpp"

#include "search/utils.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/stl_helpers.hpp"

#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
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

// Around a bus stop with a shelter.
m2::RectD GetRectAtBusShelter(WearableFramework & framework)
{
  auto const bus = classif().GetTypeByPath({"amenity", "shelter", "public_transport"});
  std::optional<m2::PointD> stop;
  framework.GetDataSource().ForEachInRect([&](FeatureType & f)
  {
    if (!stop && f.GetGeomType() == feature::GeomType::Point && feature::TypesHolder(f).Has(bus))
      stop = f.GetCenter();
  }, framework.GetCountryMapsBounds(), scales::GetUpperScale());
  TEST(stop, ());
  return mercator::RectByCenterXYAndSizeInMeters(*stop, 1000);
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

  // Right at a bus stop: its shelter is the nearest one, and is not listed; in the user's language, and in English
  // where the categories do not have it.
  auto const viewport = GetRectAtBusShelter(framework);
  for (auto const & [locale, name] : {std::pair{"en", "Shelter "}, {"ru", "Укрытие "}, {"af", "Shelter "}})
  {
    PlaceSearch search(dataSource, locale);
    search.OnMapsChanged();
    for (auto const & place : Find(search, name, true /* isCategory */, viewport))
      dataSource.ReadFeature([&](FeatureType & f) { TEST(!feature::TypesHolder(f).Has(bus), (locale, f.GetID())); },
                             place.m_featureId);
  }
}

UNIT_TEST(PlaceSearch_MeantByCategory)
{
  WearableFramework framework({});
  using Paths = std::vector<base::StringIL>;
  auto const isMeant = [](std::string const & key, Paths const & paths)
  {
    feature::TypesHolder types;
    for (auto const & path : paths)
      types.Add(classif().GetTypeByPath(path));
    return IsMeantByCategory(key, types);
  };

  // As the maps have them (Carinthia, Andorra). Water: a place to fill a bottle.
  TEST(isMeant("category_water", {{"amenity", "drinking_water"}}), ());
  TEST(isMeant("category_water", {{"natural", "spring"}}), ());
  TEST(isMeant("category_water", {{"amenity", "fountain"}, {"drinking_water", "yes"}}), ());
  TEST(isMeant("category_water", {{"man_made", "water_tap"}, {"amenity", "drinking_water"}}), ());
  TEST(!isMeant("category_water", {{"amenity", "fountain"}}), ());
  TEST(!isMeant("category_water", {{"man_made", "water_well"}}), ());
  TEST(!isMeant("category_water", {{"natural", "spring", "drinking_water_no"}, {"drinking_water", "no"}}), ());
  TEST(!isMeant("category_water", {{"leisure", "dog_park"}, {"drinking_water", "yes"}}), ());
  TEST(!isMeant("category_water", {{"tourism", "caravan_site"}, {"amenity", "water_point"}}), ());

  TEST(isMeant("category_toilet", {{"amenity", "toilets"}}), ());
  TEST(!isMeant("category_toilet", {{"amenity", "restaurant"}, {"toilets", "yes"}}), ());

  TEST(isMeant("category_shelter", {{"amenity", "shelter"}, {"amenity", "bench"}}), ());
  TEST(isMeant("category_shelter", {{"amenity", "shelter", "lean_to"}}), ());
  TEST(isMeant("category_shelter", {{"tourism", "alpine_hut"}, {"amenity", "restaurant"}}), ());
  TEST(!isMeant("category_shelter", {{"amenity", "shelter", "public_transport"}}), ());
  TEST(!isMeant("category_shelter", {{"amenity", "shelter"}, {"highway", "bus_stop"}}), ());
  TEST(!isMeant("category_shelter", {{"amenity", "shelter"}, {"railway", "platform"}}), ());
  TEST(!isMeant("category_shelter", {{"amenity", "shelter"}, {"amenity", "hunting_stand"}}), ());

  TEST(isMeant("category_food", {{"shop", "supermarket"}}), ());
  TEST(!isMeant("category_food", {{"shop", "wine"}}), ());
  // No rule: all that the search finds.
  TEST(isMeant("category_bicycle", {{"shop", "bicycle"}}), ());
}

// On the real map (Carinthia or Andorra, OMIM_ROUTE_MAP): the first is the nearest of all on the map, none is of
// another kind, each farther than the one before.
UNIT_TEST(PlaceSearch_NearestOnRealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  auto const at = std::string_view(path).contains("Andorra") ? mercator::FromLatLon(42.5063, 1.5218)
                                                             : mercator::FromLatLon(46.6135, 14.2955);
  auto & dataSource = framework.GetDataSource();
  PlaceSearch search(dataSource, "en");
  search.OnMapsChanged();
  auto const viewport = mercator::RectByCenterXYAndSizeInMeters(at, 1000);

  for (auto const & [key, name] : std::vector<std::pair<std::string, std::string>>{{"category_water", "Water"},
                                                                                   {"category_toilet", "Toilet"},
                                                                                   {"category_shelter", "Shelter"},
                                                                                   {"category_eat", "Where to eat"},
                                                                                   {"category_food", "Groceries"},
                                                                                   {"category_bicycle", "Bicycle"}})
  {
    auto const categoryTypes = search::GetCategoryTypes(name, "en", GetDefaultCategories());
    double nearest = std::numeric_limits<double>::max();
    dataSource.ForEachInRect([&](FeatureType & f)
    {
      feature::TypesHolder const types(f);
      if (IsMeantByCategory(key, types) && std::any_of(categoryTypes.begin(), categoryTypes.end(),
                                                       [&](uint32_t type) { return types.HasWithSubclass(type); }))
        nearest = std::min(nearest, mercator::DistanceOnEarth(at, feature::GetCenter(f)));
    }, mercator::RectByCenterXYAndSizeInMeters(at, 3000), scales::GetUpperScale());

    auto const found = Find(search, name + " ", true /* isCategory */, viewport);
    TEST(!found.empty(), (key));
    TEST_ALMOST_EQUAL_ABS(mercator::DistanceOnEarth(at, found.front().m_point), nearest, 1.0, (key));
    double last = 0;
    size_t parkings = 0;
    for (auto const & place : found)
    {
      auto const distance = mercator::DistanceOnEarth(at, place.m_point);
      TEST_GREATER_OR_EQUAL(distance, last, (key, place.m_name));
      last = distance;
      dataSource.ReadFeature([&](FeatureType & f)
      {
        feature::TypesHolder const types(f);
        TEST(IsMeantByCategory(key, types), (key, types));
        parkings += types.HasWithSubclass(classif().GetTypeByPath({"amenity", "bicycle_parking"}));
      }, place.m_featureId);
    }
    if (key == "category_bicycle")
      TEST_LESS(parkings, found.size(), ("Racks do not crowd the shops out"));
  }
}

UNIT_TEST(PlaceSearch_ByNameAndCategory)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto const viewport = framework.GetCountryMapsBounds();

  // A named cafe of the map, to look for by its name and by its category. In the interface's script:
  // a name in another one is searched in its language.
  std::string name;
  framework.GetDataSource().ForEachInRect([&](FeatureType & f)
  {
    if (!name.empty() || f.GetGeomType() != feature::GeomType::Point)
      return;
    auto const featureName = f.GetName(StringUtf8Multilang::kDefaultCode);
    if (featureName.empty() || !ftypes::IsEatChecker::Instance()(f) ||
        GetInputLocale(std::string(featureName), "en") != "en")
    {
      return;
    }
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

UNIT_TEST(PlaceSearch_InputLocale)
{
  // The categories are read with the classificator, which the framework loads.
  WearableFramework framework({});
  // In the app's language or its script: the app's, and a town of another language stays a town.
  for (std::string const query : {"Cafe", "Water", "Wasser", "Schutzhütte", "Lahti", "Cuenca", "46.6, 14.3", ""})
    for (std::string const locale : {"en", "de", "ru"})
      TEST_EQUAL(GetInputLocale(query, locale), locale, (query));
  for (std::string const query : {"Кафе", "Вода", "Гориво", "Городище"})
    for (std::string const locale : {"ru", "uk", "be-BY", "bg", "sr_RS"})
      TEST_EQUAL(GetInputLocale(query, locale), locale, (query));
  TEST_EQUAL(GetInputLocale("咖啡馆", "zh"), "zh", ());

  // In another script: the language of the category, a kitchen's too, else the most spoken one.
  for (std::string const locale : {"en", "de", "fr", "el"})
    for (auto const & [query, expected] : {std::pair{"Кафе", "ru"},
                                           {"Вода ", "ru"},
                                           {"укрытие", "ru"},
                                           {"Где поесть", "ru"},
                                           {"Суши", "ru"},
                                           {"Притулок", "uk"},
                                           {"Филлах", "ru"},
                                           {"בית קפה", "he"},
                                           {"カフェ", "ja"},
                                           {"카페", "ko"}})
      TEST_EQUAL(GetInputLocale(query, locale), expected, (query, locale));
  TEST_EQUAL(GetInputLocale("Καφετέρια", "en"), "el", ());
}

UNIT_TEST(PlaceSearch_TypedInAnotherScript)
{
  WearableFramework framework({});
  // The far places with names alike are the World map's.
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "World.mwm")), ());
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto const viewport = framework.GetCountryMapsBounds();
  auto const points = [&](std::string const & locale, std::string const & query)
  {
    PlaceSearch search(framework.GetDataSource(), locale);
    search.OnMapsChanged();
    std::vector<m2::PointD> result;
    for (auto const & place : Find(search, query, false /* isCategory */, viewport))
      result.push_back(place.m_point);
    TEST(!result.empty(), (locale, query));
    return result;
  };
  // A category's word finds the places around whatever the language of the interface is.
  auto const expected = points("ru", "Кафе");
  TEST(viewport.IsPointInside(expected.front()), ());
  for (std::string const locale : {"en", "de"})
    TEST_EQUAL(points(locale, "Кафе"), expected, (locale));
  // And a town's name the town.
  TEST_EQUAL(points("en", "Вена").front(), points("en", "Vienna").front(), ());
}

UNIT_TEST(PlaceSearch_TypedCategoryName)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto & dataSource = framework.GetDataSource();
  auto const viewport = GetRectAtBusShelter(framework);
  auto const find = [&](std::string const & locale, std::string const & query, bool isCategory)
  {
    PlaceSearch search(dataSource, locale);
    search.OnMapsChanged();
    std::vector<FeatureID> result;
    for (auto const & place : Find(search, query, isCategory, viewport))
      result.push_back(place.m_featureId);
    TEST(!result.empty(), (locale, query));
    return result;
  };

  // The name of the list is the category, in the language of the interface or of the query.
  auto const shelters = find("en", "Shelter ", true /* isCategory */);
  for (auto const & [locale, query] : {std::pair{"en", "Shelter"},
                                       {"en", " sHELTER  "},
                                       {"de", "schutzhütte"},
                                       {"ru", "УКРЫТИЕ"},
                                       {"en", "Укрытие"},
                                       {"af", "Shelter"}})
    TEST_EQUAL(find(locale, query, false /* isCategory */), shelters, (locale, query));

  auto const hasAny = [&](std::vector<FeatureID> const & ids, auto const & isWanted)
  {
    bool has = false;
    for (auto const & id : ids)
      dataSource.ReadFeature([&](FeatureType & f) { has |= isWanted(feature::TypesHolder(f)); }, id);
    return has;
  };

  // Another word for it is searched as usual: the bus stop's shelter is found too.
  auto const isBusShelter = [bus = classif().GetTypeByPath({"amenity", "shelter", "public_transport"})](
                                feature::TypesHolder const & types) { return types.Has(bus); };
  TEST(!hasAny(shelters, isBusShelter), ());
  TEST(hasAny(find("en", "Shelters", false /* isCategory */), isBusShelter), ());

  // The shopping's name in Korean is a word for the groceries too: not only they are found.
  TEST(hasAny(find("ko", "쇼핑 ", true /* isCategory */),
              [](feature::TypesHolder const & types) { return !IsMeantByCategory("category_food", types); }),
       ());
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
