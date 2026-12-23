#include "testing/testing.hpp"

#include "indexer/classificator_loader.hpp"
#include "indexer/drawing_rules.hpp"
#include "indexer/drules_format.hpp"
#include "indexer/map_style.hpp"
#include "indexer/map_style_reader.hpp"

#include "base/scope_guard.hpp"

#include <optional>
#include <vector>

// The styles of the watches' views: outdoors dark in other colors, from a file that the phone apps do not have.
namespace watch_styles_tests
{
using namespace drule;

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
  TEST_EQUAL(watch.variants, (std::vector<std::string>{"neon", "roadster"}), ());
  TEST_EQUAL(GetStyleReader().GetDrawingRulesVariant(MapStyleOutdoorsNeonBlue), 0, ());
  TEST_EQUAL(GetStyleReader().GetDrawingRulesVariant(MapStyleOutdoorsRoadster), 1, ());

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
  TEST(!classificator::IsStyleLoaded(MapStyleOutdoorsNeonBlue), ());
  TEST(!classificator::IsStyleLoaded(MapStyleOutdoorsRoadster), ());

  classificator::EnsureStyleLoaded(MapStyleOutdoorsNeonBlue);
  TEST(classificator::IsStyleLoaded(MapStyleOutdoorsNeonBlue), ());
  TEST(!classificator::IsStyleLoaded(MapStyleOutdoorsRoadster), ());

  classificator::EnsureStyleLoaded(MapStyleOutdoorsRoadster);
  auto const background = [](MapStyle style) { return GetRules(style).GetBgColor(15); };
  TEST_NOT_EQUAL(background(MapStyleOutdoorsNeonBlue), background(MapStyleOutdoorsRoadster), ());
  TEST_NOT_EQUAL(background(MapStyleOutdoorsNeonBlue), background(MapStyleOutdoorsDark), ());
}

UNIT_TEST(WatchStyles_Kind)
{
  for (auto const style : {MapStyleOutdoorsNeonBlue, MapStyleOutdoorsRoadster})
  {
    TEST(MapStyleIsDark(style), (style));
    TEST(MapStyleIsOutdoors(style), (style));
    TEST(!MapStyleIsVehicle(style), (style));
    TEST_EQUAL(GetDarkMapStyleVariant(style), style, ());
    TEST_EQUAL(GetLightMapStyleVariant(style), MapStyleOutdoorsLight, ());
    // The phones read their style from the settings and have no file for these.
    TEST_EQUAL(MapStyleFromSettings(MapStyleToString(style)), kDefaultMapStyle, ());
  }
  TEST(MapStyleIsOutdoors(MapStyleOutdoorsLight) && MapStyleIsOutdoors(MapStyleOutdoorsDark), ());
  TEST(!MapStyleIsOutdoors(MapStyleDefaultDark) && !MapStyleIsOutdoors(MapStyleVehicleDark), ());
}
}  // namespace watch_styles_tests
