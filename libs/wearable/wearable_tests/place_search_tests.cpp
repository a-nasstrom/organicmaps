#include "testing/testing.hpp"

#include "wearable/place_search.hpp"
#include "wearable/wearable_framework.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/ftypes_matcher.hpp"
#include "indexer/scales.hpp"

#include "platform/platform.hpp"

#include "base/file_name_utils.hpp"

#include <condition_variable>
#include <mutex>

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
  // The phone's order.
  TEST_EQUAL(keys.front(), "category_eat", ());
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
}  // namespace place_search_tests
