#include "wearable/place_search.hpp"

#include "wearable/screen_lists.hpp"

#include "search/displayed_categories.hpp"
#include "search/engine.hpp"
#include "search/mwm_context.hpp"
#include "search/result.hpp"
#include "search/reverse_geocoder.hpp"
#include "search/search_params.hpp"
#include "search/utils.hpp"

#include "storage/country_info_getter.hpp"
#include "storage/country_tree.hpp"

#include "indexer/categories_holder.hpp"
#include "indexer/classificator.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"

#include "platform/platform.hpp"
#include "platform/preferred_languages.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"
#include "base/stl_helpers.hpp"
#include "base/string_utils.hpp"

#include "defines.hpp"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <map>
#include <utility>

namespace wearable
{
namespace
{
// The watch searches one query at a time.
size_t constexpr kSearchThreads = 1;
// Found by a category before the watch chooses: as many as the search keeps of the nearest ones
// (search::PreRanker::Params::m_everywhereBatchSize).
size_t constexpr kCategoryCandidates = 1000;
// Racks stand everywhere in a town: they do not crowd the shops and the repair stations out.
size_t constexpr kMaxBicycleParkings = 10;

using Types = std::vector<uint32_t>;

Types GetTypes(std::initializer_list<base::StringIL> const & paths)
{
  Types types;
  types.reserve(paths.size());
  for (auto const & path : paths)
    types.push_back(classif().GetTypeByPath(path));
  return types;
}

struct CategoryRule
{
  // One of these, with its subtypes, makes the place.
  Types m_meant;
  // These only with the drinking water told.
  Types m_meantIfDrinkable;
  // None of these: the place is something else.
  Types m_excluded;
};

CategoryRule const * GetRule(std::string const & key)
{
  // The classificator is loaded by the framework, before any search.
  static std::map<std::string, CategoryRule> const rules = {
      // A spring drinks unless it is told not to; a tap, a well or a fountain when told so.
      {"category_water",
       {.m_meant = GetTypes({{"amenity", "drinking_water"}, {"amenity", "water_point"}, {"natural", "spring"}}),
        .m_meantIfDrinkable =
            GetTypes({{"amenity", "fountain"}, {"man_made", "water_tap"}, {"man_made", "water_well"}}),
        .m_excluded = GetTypes({{"drinking_water", "no"}, {"tourism", "camp_site"}, {"tourism", "caravan_site"}})}},
      // Not the toilets of a restaurant or a shop, for its guests (toilets-yes).
      {"category_toilet", {.m_meant = GetTypes({{"amenity", "toilets"}}), .m_meantIfDrinkable = {}, .m_excluded = {}}},
      // A stop, a platform, a hunting stand or a bicycle parking with a roof (shelter=yes) is typed as a shelter too.
      {"category_shelter",
       {.m_meant = GetTypes({{"amenity", "shelter"}, {"tourism", "alpine_hut"}, {"tourism", "wilderness_hut"}}),
        .m_meantIfDrinkable = {},
        .m_excluded = GetTypes({{"amenity", "shelter", "public_transport"},
                                {"amenity", "shelter", "bomb_shelter"},
                                {"highway"},
                                {"public_transport"},
                                {"railway"},
                                {"amenity", "hunting_stand"},
                                {"amenity", "bicycle_parking"}})}},
      // Provisions, not a wine or a sweet shop.
      {"category_food",
       {.m_meant = GetTypes({{"shop", "supermarket"},
                             {"shop", "convenience"},
                             {"shop", "grocery"},
                             {"shop", "greengrocer"},
                             {"shop", "bakery"},
                             {"shop", "pastry"},
                             {"shop", "butcher"},
                             {"shop", "deli"},
                             {"shop", "farm"},
                             {"shop", "dairy"},
                             {"shop", "cheese"},
                             {"shop", "seafood"},
                             {"shop", "health_food"},
                             {"shop", "beverages"},
                             {"amenity", "marketplace"},
                             {"amenity", "vending_machine", "food"}}),
        .m_meantIfDrinkable = {},
        .m_excluded = {}}},
  };
  auto const it = rules.find(key);
  return it == rules.end() ? nullptr : &it->second;
}

bool HasAny(feature::TypesHolder const & types, Types const & wanted)
{
  return std::any_of(wanted.begin(), wanted.end(), [&](uint32_t type) { return types.HasWithSubclass(type); });
}

// The first of a category's names in the language (data/categories.txt), which the lists show; the rest are only words
// the search knows, some of them of two categories. Empty where the language has none.
std::string GetFirstName(search::DisplayedCategories const & categories, std::string const & key,
                         std::string const & locale)
{
  auto const language = CategoriesHolder::MapLocaleToInteger(locale);
  std::string result;
  categories.ForEachSynonym(key, [&](std::string const & name, std::string const & nameLocale)
  {
    if (result.empty() && CategoriesHolder::MapLocaleToInteger(nameLocale) == language)
      result = name;
  });
  return result;
}

struct Script
{
  strings::UniChar m_first;
  strings::UniChar m_last;
  // Of data/categories.txt, the most spoken first.
  std::vector<std::string> m_languages;
};

// The scripts a keyboard of another language has not.
std::vector<Script> const & GetScripts()
{
  static std::vector<Script> const scripts = {
      {0x0370, 0x03FF, {"el"}},
      {0x0400, 0x052F, {"ru", "uk", "be", "bg", "sr"}},
      {0x0590, 0x05FF, {"he"}},
      {0x0600, 0x06FF, {"ar", "fa"}},
      {0x0900, 0x097F, {"hi", "mr"}},
      {0x0E00, 0x0E7F, {"th"}},
      {0x3040, 0x30FF, {"ja"}},                        // Kana
      {0x4E00, 0x9FFF, {"zh-Hans", "zh-Hant", "ja"}},  // Han
      {0xAC00, 0xD7A3, {"ko"}},
  };
  return scripts;
}

// A kitchen ("Pizza") is a category for the search as well.
bool IsCategoryName(std::string const & query, std::string const & locale)
{
  return !search::GetCategoryTypes(query, locale, GetDefaultCategories()).empty() ||
         !search::GetCategoryTypes(query, locale, GetDefaultCuisineCategories()).empty();
}

std::string GetLanguage(std::string const & locale)
{
  return locale.substr(0, locale.find_first_of("-_"));
}
}  // namespace

std::string GetInputLocale(std::string const & query, std::string const & locale)
{
  for (auto const c : strings::MakeUniString(query))
  {
    for (auto const & script : GetScripts())
    {
      if (c < script.m_first || c > script.m_last)
        continue;
      auto const & languages = script.m_languages;
      auto const isOwn = [&locale](std::string const & l) { return GetLanguage(l) == GetLanguage(locale); };
      if (std::any_of(languages.begin(), languages.end(), isOwn))
        return locale;
      auto const it = std::find_if(languages.begin(), languages.end(),
                                   [&query](std::string const & l) { return IsCategoryName(query, l); });
      return it == languages.end() ? languages.front() : *it;
    }
  }
  return locale;
}

namespace
{
FoundPlace MakePlace(search::Result const & result)
{
  FoundPlace place;
  place.m_name = result.GetString();
  place.m_type = result.GetLocalizedFeatureType();
  place.m_address = result.GetAddress();
  place.m_point = result.GetFeatureCenter();
  place.m_isClosed = result.IsOpenNow() == osm::No;
  if (result.GetResultType() == search::Result::Type::Feature)
    place.m_featureId = result.GetFeatureID();
  return place;
}

// The nearest places of those found by a category that are what it means.
std::vector<FoundPlace> GetNearest(search::Results const & results, DataSource & dataSource, std::string const & key,
                                   m2::PointD const & from)
{
  std::vector<std::pair<double, search::Result const *>> found;
  found.reserve(results.GetCount());
  for (auto const & result : results)
    if (result.GetResultType() == search::Result::Type::Feature)
      found.emplace_back(mercator::DistanceOnEarth(from, result.GetFeatureCenter()), &result);
  std::stable_sort(found.begin(), found.end(), base::LessBy(&std::pair<double, search::Result const *>::first));

  auto const parking = classif().GetTypeByPath({"amenity", "bicycle_parking"});
  bool const isBicycle = key == "category_bicycle";
  search::ReverseGeocoder const geocoder(dataSource);
  size_t parkings = 0;
  std::vector<FoundPlace> places;
  for (auto const & [_, result] : found)
  {
    bool isMeant = false;
    dataSource.ReadFeature([&](FeatureType & f)
    {
      feature::TypesHolder const types(f);
      isMeant = IsMeantByCategory(key, types);
      if (isMeant && isBicycle && types.HasWithSubclass(parking))
        isMeant = ++parkings <= kMaxBicycleParkings;
    }, result->GetFeatureID());
    if (!isMeant)
      continue;
    places.push_back(MakePlace(*result));
    search::ReverseGeocoder::Address address;
    if (geocoder.GetExactAddress(result->GetFeatureID(), address))
      places.back().m_address = address.FormatAddress();
    if (places.size() == search::SearchParams::kDefaultNumResultsEverywhere)
      break;
  }
  return places;
}
}  // namespace

bool IsMeantByCategory(std::string const & key, feature::TypesHolder const & types)
{
  auto const * rule = GetRule(key);
  if (!rule)
    return true;
  if (HasAny(types, rule->m_excluded))
    return false;
  return HasAny(types, rule->m_meant) ||
         (HasAny(types, rule->m_meantIfDrinkable) && types.Has(classif().GetTypeByPath({"drinking_water", "yes"})));
}

bool IsTellingName(std::string const & name)
{
  // A letter: an ASCII one, or any of another script (its UTF-8 bytes are all above ASCII).
  return std::any_of(name.begin(), name.end(), [](char c)
  {
    auto const byte = static_cast<unsigned char>(c);
    return byte >= 0x80 || std::isalpha(byte);
  });
}

std::string GetNameNear(DataSource & dataSource, m2::PointD const & point)
{
  // A town is named from farther than a street: the points of a loop may be out of it.
  double constexpr kPlaceRadiusMeters = 3000;
  std::vector<std::shared_ptr<MwmInfo>> infos;
  dataSource.GetMwmsInfo(infos);
  search::ReverseGeocoderBase const geocoder;
  for (auto const & info : infos)
  {
    if (info->GetType() != MwmInfo::COUNTRY || !info->m_bordersRect.IsPointInside(point))
      continue;
    auto handle = dataSource.GetMwmHandleByCountryFile(info->GetLocalFile().GetCountryFile());
    if (!handle.IsAlive())
      continue;
    search::MwmContext context(std::move(handle));
    for (auto const & street : geocoder.GetNearbyStreets(context, point))
      if (IsTellingName(street.m_name))
        return street.m_name;
    for (auto const & place : geocoder.GetNearbyPlaces(context, point, kPlaceRadiusMeters))
      if (IsTellingName(place.m_name))
        return place.m_name;
  }
  return {};
}

std::string GetOutingName(DataSource & dataSource, std::string const & name, m2::PointD const & start)
{
  return IsTellingName(name) ? name : GetNameNear(dataSource, start);
}

PlaceSearch::PlaceSearch(DataSource & dataSource, std::string const & locale, GetString getString)
  : m_dataSource(dataSource)
  , m_countryInfo(storage::CountryInfoReader::CreateCountryInfoGetter(GetPlatform()))
  , m_locale(languages::GetTwine(locale))
  , m_engineLocale(m_locale)
  , m_getString(std::move(getString))
{
  storage::CountryTree countries;
  storage::CountriesInfo info;
  storage::LoadCountriesFromFile(COUNTRIES_FILE, countries, info);
  m_affiliations = std::move(info.m_affiliations);
  m_countryInfo->SetAffiliations(&m_affiliations);
  m_engine = std::make_unique<search::Engine>(dataSource, GetDefaultCategories(), *m_countryInfo,
                                              search::Engine::Params(m_locale, kSearchThreads));
}

PlaceSearch::~PlaceSearch()
{
  Cancel();
  // The engine's thread may still use the country info.
  m_engine.reset();
}

std::vector<std::string> const & PlaceSearch::GetCategoryKeys()
{
  // A hiker's and a rider's first, the same on both watches (wearable::screen::GetSearchCategories).
  static std::vector<std::string> const keys =
      screen::GetSearchCategories(search::DisplayedCategories(GetDefaultCategories()).GetKeys());
  return keys;
}

std::string PlaceSearch::GetCategoryKey(std::string query, std::string const & inputLocale) const
{
  strings::Trim(query);
  search::DisplayedCategories const categories(GetDefaultCategories());
  for (auto const & key : categories.GetKeys())
    if (strings::EqualNoCase(query, m_getString(key)) ||
        strings::EqualNoCase(query, GetFirstName(categories, key, inputLocale)))
      return key;
  return {};
}

void PlaceSearch::OnMapsChanged()
{
  m_engine->ClearCaches();
  m_engine->InitAfterWorldLoaded();
}

void PlaceSearch::Search(std::string query, bool isCategory, std::optional<m2::PointD> const & position,
                         m2::RectD const & viewport, OnResults onResults)
{
  CHECK(onResults, ());
  Cancel();

  auto inputLocale = isCategory ? m_locale : GetInputLocale(query, m_locale);
  auto const categoryKey = GetCategoryKey(query, inputLocale);
  auto engineLocale = m_locale;
  if (!categoryKey.empty())
  {
    // In English only, which the search always knows: some of the languages of the lists have no names of the
    // categories, and in others the English word is of another one, as "bank" is a bench in Swedish and Turkish.
    isCategory = true;
    inputLocale = engineLocale = "en";
    query = GetFirstName(search::DisplayedCategories(GetDefaultCategories()), categoryKey, "en") + ' ';
  }

  // Done in the order of the calls; reads the regions' names, so only when it changes.
  if (m_engineLocale != engineLocale)
  {
    m_engine->SetLocale(engineLocale);
    m_engineLocale = engineLocale;
  }

  // As the phone's search everywhere (SearchAPI::SearchEverywhere).
  search::SearchParams params;
  params.m_inputLocale = inputLocale;
  params.m_query = std::move(query);
  params.m_mode = search::Mode::Everywhere;
  params.m_position = position;
  // Around the user when a position is known, not around the map's center the user may have moved far off (the full
  // run: "Sights" listed Andorra from Klagenfurt); the viewport's size is kept.
  params.m_viewport = viewport;
  if (position)
    params.m_viewport.SetCenter(*position);
  params.m_maxNumResults = search::SearchParams::kDefaultNumResultsEverywhere;
  params.m_needAddress = true;
  params.m_categorialRequest = isCategory;
  if (isCategory)
  {
    params.m_maxNumResults = kCategoryCandidates;
    params.m_batchSize = kCategoryCandidates;
    // Long to find for so many: only the ones shown get theirs.
    params.m_needAddress = false;
    auto const from = params.m_viewport.Center();
    params.m_onResults = [&dataSource = m_dataSource, key = categoryKey, from,
                          onResults = std::move(onResults)](search::Results const & results)
    {
      if (!results.IsEndMarker())
        return;
      onResults(GetNearest(results, dataSource, key, from), true /* finished */);
    };
  }
  else
  {
    params.m_onResults = [onResults = std::move(onResults)](search::Results const & results)
    {
      std::vector<FoundPlace> places;
      places.reserve(results.GetCount());
      for (auto const & result : results)
        if (result.HasPoint() && !result.IsSuggest())
          places.push_back(MakePlace(result));
      onResults(std::move(places), results.IsEndMarker());
    };
  }
  m_handle = m_engine->Search(std::move(params));
}

void PlaceSearch::Cancel()
{
  if (auto const handle = m_handle.lock())
    handle->Cancel();
  m_handle.reset();
}
}  // namespace wearable
