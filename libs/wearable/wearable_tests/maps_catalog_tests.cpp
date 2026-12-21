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

UNIT_TEST(MapsCatalog_NameOfUnknownFile)
{
  MapsCatalog const catalog("ru");
  TEST_EQUAL(catalog.GetName("Belarus_Minsk Region"), "Минская область", ());
  // A renamed or foreign file is named by its words and is not a map of the catalog.
  TEST_EQUAL(catalog.GetName("My_Own_Region"), "My Own Region", ());
  TEST(!catalog.GetMap("My_Own_Region"), ());
  // A map of an older data version keeps its localized name, though it is no map of the catalog any more.
  TEST_EQUAL(catalog.GetName("Austria_Styria"), "Штирия", ());
  TEST(!catalog.GetMap("Austria_Styria"), ());
}

UNIT_TEST(MapsCatalog_PartialNames)
{
  MapsCatalog const catalog("en");
  auto const map = catalog.GetMap("Belarus_Minsk Region");
  TEST(map, ());
  auto const version = std::to_string(catalog.GetDataVersion());

  // A map's partial file carries the data version and the size of the file it is a part of.
  auto const name = catalog.GetPartialName("Belarus_Minsk Region");
  TEST_EQUAL(name, "Belarus_Minsk Region." + version + "." + std::to_string(map->m_sizeBytes), ());
  TEST_EQUAL(catalog.GetPartialDownloadId(name), std::optional<std::string>("Belarus_Minsk Region"), ());

  // A terrain block's carries the block's own version; the slash of its download id is not in the name.
  auto const block = catalog.GetTerrainBlocks("Austria_Carinthia").front();
  auto const terrainId = std::string(map_download::kTerrainPrefix) + block.m_id;
  auto const terrainName = catalog.GetPartialName(terrainId);
  TEST_EQUAL(terrainName,
             "terrain~" + block.m_id + "." + std::to_string(block.m_version) + "." + std::to_string(block.m_sizeBytes),
             ());
  TEST_EQUAL(catalog.GetPartialDownloadId(terrainName), std::optional<std::string>(terrainId), ());

  // A part of another version or size, or of a file the catalog does not have, is not continued.
  auto const sizeText = std::to_string(map->m_sizeBytes);
  TEST(!catalog.GetPartialDownloadId("Belarus_Minsk Region.1." + sizeText), ());
  TEST(!catalog.GetPartialDownloadId("Belarus_Minsk Region." + version + ".12"), ());
  TEST(!catalog.GetPartialDownloadId("My_Own_Region." + version + ".12"), ());
  for (auto const * junk : {"", ".", "..", "Belarus_Minsk Region", "a.b.c", ".1.2", "x..2", "x.1."})
    TEST(!catalog.GetPartialDownloadId(junk), (junk));
  TEST(catalog.GetPartialName("My_Own_Region").empty(), ());
  TEST(catalog.GetPartialName("terrain/N91E000").empty(), ());
}

UNIT_TEST(MapDownload_Space)
{
  using namespace map_download;
  uint64_t constexpr kMB = 1024 * 1024;
  static_assert(kReserveBytes == 100 * kMB);

  // The field report: 54 MB of Armenia with 46 MB free does not start; what to free covers the reserve too.
  TEST_EQUAL(GetMissingBytes(54 * kMB, 46 * kMB), 108 * kMB, ());
  // Exactly the download and the reserve fit; a byte less does not.
  TEST_EQUAL(GetMissingBytes(54 * kMB, 154 * kMB), 0, ());
  TEST_EQUAL(GetMissingBytes(54 * kMB, 154 * kMB - 1), 1, ());
  // Nothing to download still keeps the reserve: a full disk is not filled further.
  TEST_EQUAL(GetMissingBytes(0, 30 * kMB), 70 * kMB, ());
  TEST_EQUAL(GetMissingBytes(0, 0), kReserveBytes, ());
  // Download All and Update All: the sum of the files, the world maps and terrain with them.
  uint64_t const all = 120 * kMB + 73 * kMB + 40 * kMB;
  TEST_EQUAL(GetMissingBytes(all, 300 * kMB), all + kReserveBytes - 300 * kMB, ());
  TEST_EQUAL(GetMissingBytes(all, 10'000 * kMB), 0, ());
  // Sizes of a big country on a big disk do not overflow.
  TEST_EQUAL(GetMissingBytes(40'000 * kMB, 64'000 * kMB), 0, ());

  // While a download runs, its rest must fit over half the reserve.
  TEST(StillFits(10 * kMB, 60 * kMB), ());
  TEST(!StillFits(10 * kMB, 60 * kMB - 1), ());
  TEST(!StillFits(0, 0), ("A disk filled by other apps ends the download"));
}

UNIT_TEST(MapDownload_Failures)
{
  using namespace map_download;
  // What the platform saw on one server.
  TEST_EQUAL(GetFailure(0, true, false), Failure::NoSpace, ());
  TEST_EQUAL(GetFailure(200, true, false), Failure::NoSpace, ("A full disk wins over the answer"));
  TEST_EQUAL(GetFailure(0, false, true), Failure::NoNetwork, ());
  TEST_EQUAL(GetFailure(200, false, true), Failure::NoNetwork, ("The connection broke off mid-file"));
  TEST_EQUAL(GetFailure(0, false, false), Failure::Interrupted, ());
  TEST_EQUAL(GetFailure(404, false, false), Failure::NotOnServer, ());
  TEST_EQUAL(GetFailure(403, false, false), Failure::NotOnServer, ());
  TEST_EQUAL(GetFailure(410, false, false), Failure::NotOnServer, ());
  TEST_EQUAL(GetFailure(503, false, false), Failure::Interrupted, ());
  TEST_EQUAL(GetFailure(200, false, false), Failure::Interrupted, ("A whole answer that is not the catalog's file"));

  // Which answers bring the file: the whole of it, or its rest when a range was asked for (a resumed download).
  TEST_EQUAL(GetAnswer(200, false), Answer::FromStart, ());
  TEST_EQUAL(GetAnswer(200, true), Answer::FromStart, ("A server that ignores the range sends it all"));
  TEST_EQUAL(GetAnswer(206, true), Answer::Continues, ());
  TEST_EQUAL(GetAnswer(206, false), Answer::Fails, ("A part not asked for is not the file"));
  TEST_EQUAL(GetAnswer(416, true), Answer::Restart, ("The partial file is not a part of the server's file"));
  TEST_EQUAL(GetAnswer(416, false), Answer::Fails, ());
  TEST_EQUAL(GetAnswer(404, true), Answer::Fails, ());
  TEST_EQUAL(GetAnswer(503, false), Answer::Fails, ());

  // The next server for a missing or broken file only.
  TEST(TriesNextServer(Failure::NotOnServer), ());
  TEST(TriesNextServer(Failure::Interrupted), ());
  TEST(!TriesNextServer(Failure::NoSpace), ());
  TEST(!TriesNextServer(Failure::NoNetwork), ());

  // Over the servers: what all of them said, otherwise an interruption; a full disk stays.
  auto const combine = [](std::initializer_list<Failure> attempts)
  {
    Failure result = Failure::None;
    for (auto const attempt : attempts)
      result = Combine(result, attempt);
    return result;
  };
  TEST_EQUAL(combine({Failure::NotOnServer, Failure::NotOnServer, Failure::NotOnServer}), Failure::NotOnServer, ());
  TEST_EQUAL(combine({Failure::NotOnServer, Failure::Interrupted}), Failure::Interrupted, ());
  TEST_EQUAL(combine({Failure::Interrupted, Failure::NoNetwork}), Failure::Interrupted, ());
  TEST_EQUAL(combine({Failure::NotOnServer, Failure::NoSpace}), Failure::NoSpace, ());
  TEST_EQUAL(combine({Failure::NoNetwork}), Failure::NoNetwork, ());
  TEST_EQUAL(combine({}), Failure::None, ());

  // Retry where it can help.
  TEST(!CanRetry(Failure::NotOnServer), ());
  TEST(!CanRetry(Failure::None), ());
  for (auto const failure : {Failure::NoSpace, Failure::NoNetwork, Failure::Interrupted})
    TEST(CanRetry(failure), (failure));

  // One text per cause, a key of strings.txt.
  TEST_EQUAL(GetFailureKey(Failure::NoSpace), "watch_download_no_space", ());
  TEST_EQUAL(GetFailureKey(Failure::NoNetwork), "watch_download_no_network", ());
  TEST_EQUAL(GetFailureKey(Failure::NotOnServer), "watch_download_not_on_server", ());
  TEST_EQUAL(GetFailureKey(Failure::Interrupted), "watch_download_interrupted", ());
  TEST(GetFailureKey(Failure::None).empty(), ());
}
}  // namespace maps_catalog_tests
