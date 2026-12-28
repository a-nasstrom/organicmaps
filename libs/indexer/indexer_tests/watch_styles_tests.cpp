#include "testing/testing.hpp"

#include "indexer/classificator.hpp"
#include "indexer/classificator_loader.hpp"
#include "indexer/drawing_rules.hpp"
#include "indexer/drules_format.hpp"
#include "indexer/map_style.hpp"
#include "indexer/map_style_reader.hpp"

#include "base/scope_guard.hpp"

#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

// The styles of the watches' views: outdoors in other colors, from a file that the phone apps do not have.
namespace watch_styles_tests
{
using namespace drule;

MapStyle constexpr kWatchStyles[] = {MapStyleOutdoorsNeonBlue, MapStyleOutdoorsRoadster, MapStyleOutdoorsWatchLight,
                                     MapStyleOutdoorsWatchDark};

void ClearColors(std::optional<CaptionRule> & rule)
{
  if (!rule)
    return;
  for (auto * caption : {&rule->primary, &rule->secondary})
    if (*caption)
      (*caption)->color = (*caption)->stroke_color = 0;
}

// Everything but the colors, which are indices of the file's own palette.
std::vector<TypeEntry> GetStructure(DrulesFormat fmt)
{
  for (auto & type : fmt.types)
  {
    for (auto & e : type.elements)
    {
      for (auto & line : e.lines)
        line.color = 0;
      if (e.area)
      {
        e.area->color = 0;
        if (e.area->border)
          e.area->border->color = 0;
      }
      ClearColors(e.caption);
      ClearColors(e.pathText);
      if (e.shield)
        e.shield->color = e.shield->stroke_color = e.shield->text_color = e.shield->text_stroke_color = 0;
    }
  }
  return std::move(fmt.types);
}

UNIT_TEST(WatchStyles_DifferFromOutdoorsOnlyInColors)
{
  auto const outdoors = DecodeRules(MapStyleOutdoorsDark);
  auto const watch = DecodeRules(MapStyleOutdoorsNeonBlue);
  using StyleAndName = std::pair<MapStyle, std::string>;
  for (auto const & [style, name] :
       {StyleAndName{MapStyleOutdoorsNeonBlue, "neon"}, StyleAndName{MapStyleOutdoorsRoadster, "roadster"},
        StyleAndName{MapStyleOutdoorsWatchLight, "light"}, StyleAndName{MapStyleOutdoorsWatchDark, "dark"}})
    TEST_EQUAL(watch.variants.at(GetStyleReader().GetDrawingRulesVariant(style)), name, (style));

  TEST(watch.ruleCounts == outdoors.ruleCounts, ());
  for (auto const & overrides : watch.overrides)
    TEST(overrides.empty(), ());

  auto const expected = GetStructure(outdoors);
  auto const actual = GetStructure(watch);
  TEST_EQUAL(actual.size(), expected.size(), ());
  for (size_t i = 0; i < expected.size(); ++i)
    TEST(actual[i] == expected[i], (expected[i].name, actual[i].name));
}

UNIT_TEST(WatchStyles_LoadAloneAndOnlyWhenUsed)
{
  SCOPE_GUARD(restore, [] { classificator::Load(); });
  classificator::Load();
  // Each with its own background, and none like the phone's.
  std::set<uint32_t> backgrounds;
  auto const addBackground = [&](MapStyle style) { return backgrounds.insert(GetRules(style).GetBgColor(15)).second; };
  TEST(addBackground(MapStyleOutdoorsLight) && addBackground(MapStyleOutdoorsDark), ());
  for (size_t i = 0; i < std::size(kWatchStyles); ++i)
  {
    for (size_t j = i; j < std::size(kWatchStyles); ++j)
      TEST(!classificator::IsStyleLoaded(kWatchStyles[j]), (kWatchStyles[i], kWatchStyles[j]));
    classificator::EnsureStyleLoaded(kWatchStyles[i]);
    TEST(classificator::IsStyleLoaded(kWatchStyles[i]), ());
    TEST(addBackground(kWatchStyles[i]), (kWatchStyles[i]));
  }
}

UNIT_TEST(WatchStyles_FreedAndLoadedAgain)
{
  auto const current = GetStyleReader().GetCurrentStyle();
  SCOPE_GUARD(restore, [current]
  {
    GetStyleReader().SetCurrentStyle(current);
    classificator::Load();
  });
  GetStyleReader().SetCurrentStyle(MapStyleOutdoorsNeonBlue);
  classificator::Load();
  auto const & tree = classif(MapStyleOutdoorsNeonBlue);
  // Of a road, by the tree, as the renderer finds them.
  auto const type = tree.GetTypeByPath({"highway", "primary"});
  auto const getColors = [&]
  {
    std::vector<uint32_t> colors;
    KeysT keys;
    tree.GetObject(type)->GetSuitable(16, feature::GeomType::Line, keys);
    for (auto const & key : keys)
      if (auto const * line = GetRules(MapStyleOutdoorsNeonBlue).Find(key)->GetLine())
        colors.push_back(line->color);
    return colors;
  };
  auto const colors = getColors();
  TEST(!colors.empty(), ());

  // Never the current style or outdoors, which relations draw by.
  classificator::FreeStyleRules(MapStyleOutdoorsNeonBlue);
  classificator::FreeStyleRules(MapStyleOutdoorsDark);
  TEST(classificator::IsStyleLoaded(MapStyleOutdoorsNeonBlue), ());
  TEST(classificator::IsStyleLoaded(MapStyleOutdoorsDark), ());

  GetStyleReader().SetCurrentStyle(MapStyleOutdoorsLight);
  classificator::FreeStyleRules(MapStyleOutdoorsNeonBlue);
  TEST(!classificator::IsStyleLoaded(MapStyleOutdoorsNeonBlue), ());
  TEST_EQUAL(tree.GetTypeByPath({"highway", "primary"}), type, ("The tree stays"));

  classificator::EnsureStyleLoaded(MapStyleOutdoorsNeonBlue);
  TEST(classificator::IsStyleLoaded(MapStyleOutdoorsNeonBlue), ());
  TEST_EQUAL(getColors(), colors, ());
}

UNIT_TEST(WatchStyles_Kind)
{
  for (auto const style : kWatchStyles)
  {
    TEST(MapStyleIsOutdoors(style), (style));
    TEST(!MapStyleIsVehicle(style), (style));
    // The phones read their style from the settings and have no file for these.
    TEST_EQUAL(MapStyleFromSettings(MapStyleToString(style)), kDefaultMapStyle, ());
  }
  for (auto const style : {MapStyleOutdoorsNeonBlue, MapStyleOutdoorsRoadster})
  {
    TEST(MapStyleIsDark(style), (style));
    TEST_EQUAL(GetDarkMapStyleVariant(style), style, ());
    TEST_EQUAL(GetLightMapStyleVariant(style), MapStyleOutdoorsLight, ());
  }
  TEST(MapStyleIsDark(MapStyleOutdoorsWatchDark) && !MapStyleIsDark(MapStyleOutdoorsWatchLight), ());
  TEST_EQUAL(GetDarkMapStyleVariant(MapStyleOutdoorsWatchLight), MapStyleOutdoorsWatchDark, ());
  TEST_EQUAL(GetLightMapStyleVariant(MapStyleOutdoorsWatchDark), MapStyleOutdoorsWatchLight, ());
  TEST(MapStyleIsOutdoors(MapStyleOutdoorsLight) && MapStyleIsOutdoors(MapStyleOutdoorsDark), ());
  TEST(!MapStyleIsOutdoors(MapStyleDefaultDark) && !MapStyleIsOutdoors(MapStyleVehicleDark), ());
}
}  // namespace watch_styles_tests
