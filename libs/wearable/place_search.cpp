#include "wearable/place_search.hpp"

#include "wearable/screen_lists.hpp"

#include "search/displayed_categories.hpp"
#include "search/engine.hpp"
#include "search/mwm_context.hpp"
#include "search/result.hpp"
#include "search/reverse_geocoder.hpp"
#include "search/search_params.hpp"

#include "storage/country_info_getter.hpp"
#include "storage/country_tree.hpp"

#include "indexer/categories_holder.hpp"
#include "indexer/classificator.hpp"
#include "indexer/data_source.hpp"

#include "platform/platform.hpp"

#include "base/assert.hpp"

#include "defines.hpp"

#include <algorithm>
#include <cctype>

namespace wearable
{
namespace
{
// The watch searches one query at a time.
size_t constexpr kSearchThreads = 1;
}  // namespace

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

PlaceSearch::PlaceSearch(DataSource & dataSource, std::string const & locale)
  : m_countryInfo(storage::CountryInfoReader::CreateCountryInfoGetter(GetPlatform()))
  , m_locale(locale)
{
  storage::CountryTree countries;
  storage::CountriesInfo info;
  storage::LoadCountriesFromFile(COUNTRIES_FILE, countries, info);
  m_affiliations = std::move(info.m_affiliations);
  m_countryInfo->SetAffiliations(&m_affiliations);
  m_engine = std::make_unique<search::Engine>(dataSource, GetDefaultCategories(), *m_countryInfo,
                                              search::Engine::Params(locale, kSearchThreads));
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

  // As the phone's search everywhere (SearchAPI::SearchEverywhere).
  search::SearchParams params;
  params.m_query = std::move(query);
  params.m_inputLocale = m_locale;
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
  // A bus stop's shelter is no shelter on a hike. The maps index it as any shelter
  // (generator/search_index_builder.cpp), so that the category finds it too; only the found place tells.
  auto const busShelter = isCategory ? classif().GetTypeByPath({"amenity", "shelter", "public_transport"}) : 0;
  params.m_onResults = [busShelter, onResults = std::move(onResults)](search::Results const & results)
  {
    std::vector<FoundPlace> places;
    places.reserve(results.GetCount());
    for (auto const & result : results)
    {
      if (!result.HasPoint() || result.IsSuggest())
        continue;
      if (busShelter != 0 && result.GetResultType() == search::Result::Type::Feature &&
          result.GetFeatureType() == busShelter)
        continue;
      FoundPlace place;
      place.m_name = result.GetString();
      place.m_type = result.GetLocalizedFeatureType();
      place.m_address = result.GetAddress();
      place.m_point = result.GetFeatureCenter();
      place.m_isClosed = result.IsOpenNow() == osm::No;
      if (result.GetResultType() == search::Result::Type::Feature)
        place.m_featureId = result.GetFeatureID();
      places.push_back(std::move(place));
    }
    onResults(std::move(places), results.IsEndMarker());
  };
  m_handle = m_engine->Search(std::move(params));
}

void PlaceSearch::Cancel()
{
  if (auto const handle = m_handle.lock())
    handle->Cancel();
  m_handle.reset();
}
}  // namespace wearable
