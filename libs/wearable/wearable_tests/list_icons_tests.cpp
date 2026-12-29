#include "testing/testing.hpp"

#include "wearable/list_icons.hpp"
#include "wearable/place_search.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/platform.hpp"

#include "coding/csv_reader.hpp"

#include "base/string_utils.hpp"

#include <map>
#include <string>
#include <vector>

namespace list_icons_tests
{
using namespace wearable;

// The rows of a table of data/styles/map_icons by their first column.
std::map<std::string, coding::CSVReader::Row> ReadTable(std::string const & name)
{
  std::map<std::string, coding::CSVReader::Row> rows;
  auto const file = GetPlatform().GetReader("styles/map_icons/" + name);
  coding::CSVReader reader(*file, true /* hasHeader */);
  reader.ForEachRow([&](auto const & row) { rows[row[0]] = row; });
  return rows;
}

std::string GetGroupName(IconGroup group)
{
  switch (group)
  {
  case IconGroup::Service: return "serv";
  case IconGroup::Medicine: return "med";
  default: return strings::MakeLowerCase(DebugPrint(group));
  }
}

// As on the map: the group of each icon is that of its circle there, its glyph is in the lists' picture.
UNIT_TEST(ListIcons_AsOnTheMap)
{
  WearableFramework framework({});
  std::vector<ListIcon> icons;
  for (auto const & key : PlaceSearch::GetCategoryKeys())
  {
    auto const icon = GetListIcon(key);
    TEST(icon, (key));
    icons.push_back(*icon);
  }
  for (uint8_t i = 0; i < static_cast<uint8_t>(AheadKind::Count); ++i)
  {
    auto const kind = static_cast<AheadKind>(i);
    auto const icon = GetListIcon(kind);
    TEST_EQUAL(!icon, kind == AheadKind::Mark || kind == AheadKind::Stop || kind == AheadKind::Finish, (kind));
    if (icon)
      icons.push_back(*icon);
  }
  TEST(!GetListIcon("category_unknown"), ());

  auto const rows = ReadTable("icons.csv");
  for (auto const & icon : icons)
  {
    auto const row = rows.find(icon.m_name);
    TEST(row != rows.end(), (icon.m_name));
    TEST_EQUAL(GetGroupName(icon.m_group), row->second[1], (icon.m_name));
    auto const rect = GetListGlyphRect(icon);
    TEST_EQUAL(rect.SizeX(), 64, (icon.m_name));
    TEST_EQUAL(rect.SizeY(), 64, (icon.m_name));
  }
  TEST(ReadListGlyphsPng().starts_with("\x89PNG"), ());
}

// The code's colors are the ones the map's icons are drawn in.
UNIT_TEST(ListIcons_Colors)
{
  auto const rows = ReadTable("colors.csv");
  TEST_EQUAL(rows.size(), static_cast<size_t>(IconGroup::Count) + 1, ());
  auto const parse = [](std::string const & color)
  {
    uint32_t rgb = 0;
    TEST(strings::to_uint(color.substr(1), rgb, 16), (color));
    return 0xFF000000 | rgb;
  };
  auto const & surfaces = rows.at("surface");
  for (uint8_t i = 0; i < static_cast<uint8_t>(IconGroup::Count); ++i)
  {
    auto const group = static_cast<IconGroup>(i);
    auto const & row = rows.at(GetGroupName(group));
    for (auto const view : {View::Light, View::Dark})
    {
      auto const colors = GetIconColors(view, group);
      TEST_EQUAL(colors.m_surface, parse(row[1]), (view, group));
      TEST_EQUAL(colors.m_glyph, 0xFFFFFFFF, (view, group));
      // As the small icons of the dark map.
      TEST_EQUAL(colors.m_onBlack, parse(row[3]), (view, group));
    }
    for (auto const & [view, column] : {std::pair{View::NeonBlue, 2}, {View::Roadster, 3}})
    {
      auto const colors = GetIconColors(view, group);
      TEST_EQUAL(colors.m_surface, parse(surfaces[column]), (view, group));
      for (auto const color : {colors.m_rim, colors.m_glyph, colors.m_onBlack})
        TEST_EQUAL(color, parse(row[column]), (view, group));
    }
  }
}
}  // namespace list_icons_tests
