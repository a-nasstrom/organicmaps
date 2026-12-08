#include "testing/testing.hpp"

#include "wearable/maps_catalog.hpp"

#include "platform/platform.hpp"

#include "coding/file_writer.hpp"
#include "coding/internal/file_data.hpp"

#include "geometry/mercator.hpp"
#include "geometry/region2d.hpp"

#include "base/file_name_utils.hpp"

#include <algorithm>

namespace maps_catalog_tests
{
using namespace wearable;

UNIT_TEST(MapsCatalog_Tree)
{
  MapsCatalog const catalog("en");
  TEST_GREATER(catalog.GetDataVersion(), 0, ());

  auto const countries = catalog.GetChildren("");
  TEST_GREATER(countries.size(), 100, ());
  auto const belarus =
      std::find_if(countries.begin(), countries.end(), [](auto const & n) { return n.m_id == "Belarus"; });
  TEST(belarus != countries.end(), ());
  TEST(!belarus->m_isMap, ());
  TEST_GREATER(belarus->m_mapsCount, 1, ());

  auto const regions = catalog.GetChildren("Belarus");
  TEST_EQUAL(regions.size(), belarus->m_mapsCount, ());
  uint64_t size = 0;
  for (auto const & region : regions)
  {
    TEST(region.m_isMap, (region.m_id));
    TEST_EQUAL(region.m_mapsCount, 1, ());
    size += region.m_sizeBytes;
  }
  TEST_EQUAL(size, belarus->m_sizeBytes, ());
}

UNIT_TEST(MapsCatalog_NamesAndSearch)
{
  MapsCatalog const catalog("ru");
  auto const map = catalog.GetMap("Belarus_Minsk Region");
  TEST(map, ());
  TEST(map->m_isMap, ());
  TEST_EQUAL(map->m_name, "Минская область", ());
  TEST_GREATER(map->m_sizeBytes, 0, ());
  TEST(!catalog.GetMap("Belarus"), ("A group is not a map"));

  // By the localized name and by the id, maps only.
  for (auto const * query : {"минская", "minsk region"})
  {
    auto const found = catalog.Search(query, 10);
    TEST(std::any_of(found.begin(), found.end(), [](auto const & n) { return n.m_id == "Belarus_Minsk Region"; }),
         (query));
    for (auto const & node : found)
      TEST(node.m_isMap, (node.m_id));
  }
  TEST(catalog.Search("", 10).empty(), ());
  TEST_LESS_OR_EQUAL(catalog.Search("a", 5).size(), 5, ());
}

UNIT_TEST(MapsCatalog_MapAt)
{
  MapsCatalog catalog("en");
  auto const map = catalog.GetMapAt(mercator::FromLatLon(53.9, 27.56));
  TEST(map, ());
  TEST_EQUAL(map->m_id, "Belarus_Minsk Region", ());
  // Far from any country map. The open oceans have no maps, unlike some coastal waters.
  auto const ocean = catalog.GetMapAt(mercator::FromLatLon(-50, -120));
  TEST(!ocean, (ocean ? ocean->m_id : ""));
}

UNIT_TEST(MapsCatalog_Country)
{
  MapsCatalog catalog("en");
  // A map of a region gives its country, with all its maps.
  auto const austria = catalog.GetCountry("Austria_Carinthia");
  TEST(austria, ());
  TEST_EQUAL(austria->m_id, "Austria", ());
  TEST(!austria->m_isMap, ());
  auto const maps = catalog.GetMaps(austria->m_id);
  TEST_EQUAL(maps.size(), austria->m_mapsCount, ());
  TEST(std::any_of(maps.begin(), maps.end(), [](auto const & map) { return map.m_id == "Austria_Carinthia"; }), ());
  for (auto const & map : maps)
    TEST(map.m_isMap, (map.m_id));

  // A whole country in one map is its own country.
  auto const andorra = catalog.GetCountry("Andorra");
  TEST(andorra, ());
  TEST_EQUAL(andorra->m_id, "Andorra", ());
  TEST_EQUAL(catalog.GetMaps("Andorra").size(), 1, ());
  TEST(!catalog.GetCountry("No such map"), ());
  auto const group = catalog.GetNode("Austria");
  TEST(group && !group->m_isMap && !group->m_name.empty(), ());
}

UNIT_TEST(MapsCatalog_Borders)
{
  MapsCatalog catalog("en");
  auto const rings = catalog.GetBorders("Belarus_Minsk Region");
  TEST(!rings.empty(), ());
  // Minsk is inside the region, Vilnius is not.
  auto const inside = [&](ms::LatLon const & latLon)
  {
    m2::PointD const point = mercator::FromLatLon(latLon);
    return std::any_of(rings.begin(), rings.end(),
                       [&](auto const & ring) { return m2::RegionD(ring).Contains(point); });
  };
  TEST(inside({53.9, 27.56}), ());
  TEST(!inside({54.69, 25.28}), ());
  TEST(catalog.GetBorders("No such map").empty(), ());
}

UNIT_TEST(MapsCatalog_Download)
{
  MapsCatalog const catalog("en");
  auto const url = catalog.GetFileUrl("Belarus_Minsk Region");
  TEST_EQUAL(url, "maps/" + std::to_string(catalog.GetDataVersion()) + "/Belarus_Minsk%20Region.mwm", ());

  // The test map is not of this data version.
  std::string const path = base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm");
  TEST(!catalog.CheckFile("Belarus_Minsk Region", path), ());
  TEST(!catalog.CheckFile("No such map", path), ());

  auto const servers = MapsCatalog::GetServers("not json");
  TEST(!servers.empty(), ("The built-in servers"));
  for (auto const & server : servers)
    TEST(server.starts_with("https://"), (server));
  TEST_EQUAL(MapsCatalog::GetServers(R"({"servers":["https://a.example/"]})"),
             std::vector<std::string>{"https://a.example/"}, ());
}
UNIT_TEST(MapsCatalog_Terrain)
{
  MapsCatalog const catalog("en");
  // As the phone downloads them with the map: the blocks of twm_grid.json covering it.
  auto const blocks = catalog.GetTerrainBlocks("Austria_Carinthia");
  TEST(!blocks.empty(), ());
  for (auto const & block : blocks)
  {
    TEST_GREATER(block.m_sizeBytes, 0, (block.m_id));
    TEST(!block.m_hash.empty(), (block.m_id));
    auto const url = MapsCatalog::GetTerrainFileUrl(block);
    TEST_EQUAL(url, "terrain/" + std::to_string(block.m_version) + "/" + block.m_id + ".twm", ());
    TEST_EQUAL(MapsCatalog::GetTerrainLocalPath(block), std::to_string(block.m_version) + "/" + block.m_id + ".twm",
               ());
    auto const found = catalog.GetTerrainBlock(block.m_id);
    TEST(found && found->m_hash == block.m_hash, (block.m_id));
  }
  TEST(catalog.GetTerrainBlocks("World").empty(), ());
  TEST(!catalog.GetTerrainBlock("N91E000"), ());

  // The file must be the block.
  auto const path = base::JoinPath(GetPlatform().WritableDir(), "terrain-check.twm");
  {
    FileWriter writer(path);
    writer.Write("not a block", 11);
  }
  TEST(!catalog.CheckTerrainFile(blocks.front(), path), ());
  base::DeleteFileX(path);
}
}  // namespace maps_catalog_tests
