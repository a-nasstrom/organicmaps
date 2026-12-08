#include "wearable/place_search.hpp"

#include "search/displayed_categories.hpp"
#include "search/engine.hpp"
#include "search/result.hpp"
#include "search/search_params.hpp"

#include "storage/country_info_getter.hpp"

#include "indexer/categories_holder.hpp"

#include "platform/platform.hpp"

#include "base/assert.hpp"

namespace wearable
{
namespace
{
// The watch searches one query at a time.
size_t constexpr kSearchThreads = 1;
}  // namespace

PlaceSearch::PlaceSearch(DataSource & dataSource, std::string const & locale)
  : m_countryInfo(storage::CountryInfoReader::CreateCountryInfoGetter(GetPlatform()))
  , m_locale(locale)
{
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
  static search::DisplayedCategories const categories(GetDefaultCategories());
  return categories.GetKeys();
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
  params.m_viewport = viewport;
  params.m_maxNumResults = search::SearchParams::kDefaultNumResultsEverywhere;
  params.m_needAddress = true;
  params.m_categorialRequest = isCategory;
  params.m_onResults = [onResults = std::move(onResults)](search::Results const & results)
  {
    std::vector<FoundPlace> places;
    places.reserve(results.GetCount());
    for (auto const & result : results)
    {
      if (!result.HasPoint() || result.IsSuggest())
        continue;
      FoundPlace place;
      place.m_name = result.GetString();
      place.m_type = result.GetLocalizedFeatureType();
      place.m_address = result.GetAddress();
      place.m_point = result.GetFeatureCenter();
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
