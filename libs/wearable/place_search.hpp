#pragma once

#include "storage/storage_defines.hpp"

#include "indexer/feature_decl.hpp"

#include "platform/localization.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class DataSource;

namespace feature
{
class TypesHolder;
}  // namespace feature

namespace search
{
class Engine;
class ProcessorHandle;
}  // namespace search

namespace storage
{
class CountryInfoGetter;
}  // namespace storage

namespace wearable
{
// A found object, as a row of the phone's search results.
struct FoundPlace
{
  std::string m_name;
  // Localized, as "Cafe".
  std::string m_type;
  std::string m_address;
  m2::PointD m_point;  // mercator
  // Invalid for coordinates typed as the query.
  FeatureID m_featureId;
  // By its opening hours now, as the phone marks results; unknown hours are not closed.
  bool m_isClosed = false;
};

// Whether a name tells where a place is: it has a letter, not only a number (a forest road's) or coordinates.
bool IsTellingName(std::string const & name);

// What a point of the way is called: the nearest street, or the town or its quarter around it, in the
// language of the app; empty where there is neither.
std::string GetNameNear(DataSource & dataSource, m2::PointD const & point);

// What an outing of the history is called: its own name when it tells something (a destination), else the place
// nearest its start (a free recording, an old one named by its coordinates); empty where neither.
std::string GetOutingName(DataSource & dataSource, std::string const & name, m2::PointD const & start);

// Whether a place is what a hiker or a rider means by a category (its key, "category_water"), not only of a type the
// phone's search finds by it: for water a place to fill a bottle, not a camp site that has it; for a shelter no bus
// stop's one. The categories without a rule of their own mean all that the search finds.
bool IsMeantByCategory(std::string const & key, feature::TypesHolder const & types);

// The language a typed or dictated query is in, for the search to know the words of a category and the names in it. The
// phone passes its keyboard's one, the watches' systems do not tell it: the app's, unless the query is in a script that
// language is not written in ("Кафе" with the interface in English), then the script's one that has such a category, or
// the most spoken one. A word in the same script stays the app's: "Lahti" is a town, not the Finnish for a bay.
std::string GetInputLocale(std::string const & query, std::string const & locale);

// Search over the maps registered in the data source, as the phone's search everywhere: by a name, an
// address, coordinates or a category. Results come on the search thread.
class PlaceSearch
{
public:
  // Called with all the results found so far, the last time with `finished`.
  using OnResults = std::function<void(std::vector<FoundPlace> results, bool finished)>;

  // A string of the app by its key, in the language of the interface.
  using GetString = std::function<std::string(std::string const & key)>;

  // `locale` is a language tag of the interface, with the script or the region where they matter: "zh-Hant-TW".
  PlaceSearch(DataSource & dataSource, std::string const & locale, GetString getString = &platform::GetLocalizedString);
  ~PlaceSearch();

  // Keys of the phone's categories, a hiker's and a rider's first: the strings of the app by them are the names of the
  // lists and the queries.
  static std::vector<std::string> const & GetCategoryKeys();

  // Call when maps are registered, as the phone does after loading them.
  void OnMapsChanged();

  // Cancels the previous search. A category is searched as the phone does: its translated name followed by
  // a space, with `isCategory`, for objects of the category only. Around the position when it is known, else around
  // the viewport's center; the viewport's size either way. What a category means on a watch only (IsMeantByCategory),
  // the nearest first and all at once: the phone's ranking puts the important before the near.
  // A typed query that is exactly a category's name in the list, whatever its case, is that category: "Wasser" is the
  // water around, not the town of Wasserburg.
  void Search(std::string query, bool isCategory, std::optional<m2::PointD> const & position,
              m2::RectD const & viewport, OnResults onResults);
  void Cancel();

private:
  // The category the query names as the lists do, whatever its case: in the language of the interface, or in the one
  // the query is in. Empty for any other query.
  std::string GetCategoryKey(std::string query, std::string const & inputLocale) const;

  DataSource & m_dataSource;
  // The regions each map belongs to (countries.json), for queries with a region's name, as Storage gives them.
  storage::Affiliations m_affiliations;
  std::unique_ptr<storage::CountryInfoGetter> m_countryInfo;
  std::unique_ptr<search::Engine> m_engine;
  std::weak_ptr<search::ProcessorHandle> m_handle;
  // Of the interface, and the one the engine is set to now.
  std::string m_locale;
  std::string m_engineLocale;
  GetString m_getString;
};
}  // namespace wearable
