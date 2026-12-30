#include "testing/testing.hpp"

#include "wearable/maps_catalog.hpp"

#include "platform/platform.hpp"

#include "coding/file_writer.hpp"
#include "coding/internal/file_data.hpp"

#include "geometry/mercator.hpp"
#include "geometry/region2d.hpp"

#include "base/file_name_utils.hpp"

#include <algorithm>
#include <limits>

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

  // The world's maps come by themselves: not to choose, though the catalog knows them.
  for (std::string const world : {"World", "WorldCoasts"})
  {
    TEST(catalog.GetMap(world), (world));
    TEST(std::none_of(countries.begin(), countries.end(), [&](auto const & n) { return n.m_id == world; }), (world));
  }
  TEST(catalog.Search("worldc", 10).empty(), ());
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

UNIT_TEST(MapsCatalog_ShownSize)
{
  MapsCatalog const catalog("en");
  std::string const terrainPrefix = map_download::kTerrainPrefix;
  auto const emptyDir = base::JoinPath(GetPlatform().WritableDir(), "no-terrain-here");
  auto const size = [&](std::string const & id) { return catalog.GetMap(id)->m_sizeBytes; };
  auto const blocks = catalog.GetTerrainBlocks("Austria_Carinthia");
  uint64_t terrain = 0;
  for (auto const & block : blocks)
    terrain += block.m_sizeBytes;
  TEST_GREATER(terrain, 0, ());

  // The first map: with the world maps and its terrain (the 57.6 MB of the run's card were only the map's).
  auto const first = catalog.GetShownSize("Austria_Carinthia", {}, emptyDir);
  TEST_EQUAL(first, size("Austria_Carinthia") + size("World") + size("WorldCoasts") + terrain, ());
  // The same set the free-space check counts.
  TEST_EQUAL(first, catalog.GetDownloadSet({"Austria_Carinthia"}, {}, {}, emptyDir).m_sizeBytes, ());

  // With the world maps on the watch: the map and its terrain.
  std::set<std::string> const world = {"World", "WorldCoasts"};
  TEST_EQUAL(catalog.GetShownSize("Austria_Carinthia", world, emptyDir), size("Austria_Carinthia") + terrain, ());

  // On the watch: what it takes.
  std::set<std::string> present = world;
  present.insert("Austria_Carinthia");
  TEST_EQUAL(catalog.GetShownSize("Austria_Carinthia", present, emptyDir), size("Austria_Carinthia"), ());

  // A group: the maps not on the watch with their terrain, each block once; a map of it on the watch is not counted.
  auto const austria = catalog.GetMaps("Austria");
  TEST_GREATER(austria.size(), 1, ());
  std::vector<std::string> rest;
  for (auto const & map : austria)
    if (map.m_id != "Austria_Carinthia")
      rest.push_back(map.m_id);
  auto const group = catalog.GetShownSize("Austria", present, emptyDir);
  TEST_EQUAL(group, catalog.GetDownloadSet(rest, present, {}, emptyDir).m_sizeBytes, ());
  TEST_GREATER(group, catalog.GetNode("Austria")->m_sizeBytes - size("Austria_Carinthia"), ("With its terrain"));
}

UNIT_TEST(MapDownload_FinishedNames)
{
  using namespace wearable::map_download;
  // A map and a terrain block, its slash kept out of the file name; read back to the same download id.
  for (std::string const id : {"Austria_Carinthia", "Belarus_Minsk Region", "terrain/N45E012", "World"})
  {
    auto const name = GetFinishedName(id);
    TEST(name.find('/') == std::string::npos, (name));
    TEST_EQUAL(GetFinishedDownloadId(name), std::optional<std::string>(id), ());
  }
  // A partial file, resume data or anything else is not a finished file.
  for (std::string const name : {"Austria_Carinthia", "Austria_Carinthia.tmp", "World.resume", ".done", ""})
    TEST(!GetFinishedDownloadId(name), (name));
}

UNIT_TEST(MapDownload_LaunchFiles)
{
  using namespace wearable::map_download;
  auto const map = GetFinishedName("Austria_Carinthia");
  auto const block = GetFinishedName("terrain/N45E012");
  // Finished while the app was gone, its task ended: taken.
  TEST_EQUAL(GetLaunchFile(map, {}, {}), LaunchFile::Adopt, ());
  TEST_EQUAL(GetLaunchFile(block, {"Austria_Carinthia"}, {}), LaunchFile::Adopt, ());
  // Its task is still listed (it finished as the app launched, its event yet to come): left to that event, never
  // deleted.
  TEST_EQUAL(GetLaunchFile(map, {"Austria_Carinthia"}, {}), LaunchFile::Leave, ());
  TEST_EQUAL(GetLaunchFile(block, {"terrain/N45E012"}, {}), LaunchFile::Leave, ());
  // Taken by this run already, from the session's event: not checked twice.
  TEST_EQUAL(GetLaunchFile(map, {}, {"Austria_Carinthia"}), LaunchFile::Leave, ());
  // A file of an older scheme.
  TEST_EQUAL(GetLaunchFile("Austria_Carinthia.tmp", {}, {}), LaunchFile::Delete, ());
  TEST_EQUAL(GetLaunchFile("CFNetworkDownload_1.tmp", {"Austria_Carinthia"}, {}), LaunchFile::Delete, ());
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

UNIT_TEST(MapsCatalog_DownloadSet)
{
  MapsCatalog const catalog("en");
  std::string const terrainPrefix = map_download::kTerrainPrefix;
  auto const ids = [](MapsCatalog::DownloadSet const & set)
  {
    std::vector<std::string> result;
    for (auto const & file : set.m_files)
      result.push_back(file.m_downloadId);
    return result;
  };
  auto const sum = [](MapsCatalog::DownloadSet const & set)
  {
    uint64_t bytes = 0;
    for (auto const & file : set.m_files)
      bytes += file.m_sizeBytes - file.m_keptBytes;
    return bytes;
  };
  auto const emptyDir = base::JoinPath(GetPlatform().WritableDir(), "no-terrain-here");

  // A country map brings the world maps and its terrain, as the phone downloads it.
  auto const blocks = catalog.GetTerrainBlocks("Austria_Carinthia");
  auto set = catalog.GetDownloadSet({"Austria_Carinthia"}, {}, {}, emptyDir);
  auto files = ids(set);
  TEST_EQUAL(files.size(), 3 + blocks.size(), (files));
  TEST_EQUAL(files[0], "Austria_Carinthia", ());
  TEST_EQUAL(files[1], "WorldCoasts", ());
  TEST_EQUAL(files[2], "World", ());
  TEST_EQUAL(files[3], terrainPrefix + blocks[0].m_id, ());
  TEST_EQUAL(set.m_restBytes, sum(set), ());
  TEST_EQUAL(set.m_files[0].m_sizeBytes, catalog.GetMap("Austria_Carinthia")->m_sizeBytes, ());

  // What is on the watch or being downloaded comes no more; the map asked for comes even when it is on the watch
  // (an update, a damaged map: "Download again").
  std::set<std::string> present = {"Austria_Carinthia", "World", "WorldCoasts"};
  for (auto const & block : blocks)
    present.insert(terrainPrefix + block.m_id);
  set = catalog.GetDownloadSet({"Austria_Carinthia"}, present, {}, emptyDir);
  TEST_EQUAL(ids(set), std::vector<std::string>{"Austria_Carinthia"}, ());

  // A terrain file on the disk is not downloaded again.
  auto const terrainDir = base::JoinPath(GetPlatform().WritableDir(), "download-set-terrain");
  auto const blockPath = base::JoinPath(terrainDir, MapsCatalog::GetTerrainLocalPath(blocks[0]));
  TEST(Platform::MkDirRecursively(base::GetDirectory(blockPath)), ());
  {
    FileWriter writer(blockPath);
  }
  set = catalog.GetDownloadSet({"Austria_Carinthia"}, {"World", "WorldCoasts"}, {}, terrainDir);
  files = ids(set);
  TEST(std::find(files.begin(), files.end(), terrainPrefix + blocks[0].m_id) == files.end(), (files));
  TEST_EQUAL(files.size(), blocks.size(), (files));
  TEST(Platform::RmDirRecursively(terrainDir), ());

  // The world maps alone, a terrain block alone: nothing more.
  TEST_EQUAL(ids(catalog.GetDownloadSet({"World"}, {}, {}, emptyDir)), std::vector<std::string>{"World"}, ());
  auto const blockId = terrainPrefix + blocks[0].m_id;
  set = catalog.GetDownloadSet({blockId}, {}, {}, emptyDir);
  TEST_EQUAL(ids(set), std::vector<std::string>{blockId}, ());
  TEST_EQUAL(set.m_restBytes, blocks[0].m_sizeBytes, ());

  // A kept partial file counts once: a retry of a map broken at 90 % needs its last 10 % only.
  uint64_t const size = catalog.GetMap("Austria_Carinthia")->m_sizeBytes;
  set = catalog.GetDownloadSet({"Austria_Carinthia"}, present, {{"Austria_Carinthia", size * 9 / 10}}, emptyDir);
  TEST_EQUAL(set.m_restBytes, size - size * 9 / 10, ());
  TEST_EQUAL(set.m_files[0].m_keptBytes, size * 9 / 10, ());
  // A kept file longer than the map is not more than the map.
  set = catalog.GetDownloadSet({"Austria_Carinthia"}, present, {{"Austria_Carinthia", size * 2}}, emptyDir);
  TEST_EQUAL(set.m_restBytes, 0, ());

  // Two maps of one country: the world maps and shared terrain blocks come once; unknown ids bring nothing.
  set = catalog.GetDownloadSet({"Austria_Carinthia", "Austria_Tyrol", "My_Own_Region"}, {}, {}, emptyDir);
  files = ids(set);
  std::set<std::string> const unique(files.begin(), files.end());
  TEST_EQUAL(unique.size(), files.size(), (files));
  TEST(std::find(files.begin(), files.end(), "My_Own_Region") == files.end(), ());
  TEST_EQUAL(std::count(files.begin(), files.end(), "World"), 1, ());
}

UNIT_TEST(MapDownload_Rows)
{
  using namespace map_download;
  auto const row = [](bool damaged, Known known, bool outdated, DownloadState download)
  { return GetLocalMapRow(damaged, known, outdated, download); };
  auto const tap = [](bool damaged, Known known, bool outdated, DownloadState download, Failure failure = Failure::None)
  { return GetLocalMapTap(damaged, known, outdated, download, failure); };
  auto constexpr kNone = DownloadState::None;

  // Fine, outdated: delete after asking, update.
  TEST_EQUAL(row(false, Known::Yes, false, kNone), MapRow::Stored, ());
  TEST_EQUAL(tap(false, Known::Yes, false, kNone), Tap::AskDelete, ());
  TEST_EQUAL(row(false, Known::Yes, true, kNone), MapRow::Outdated, ());
  TEST_EQUAL(tap(false, Known::Yes, true, kNone), Tap::Download, ());
  // Not damaged, a file the catalog does not know is a map like the others.
  TEST_EQUAL(row(false, Known::No, false, kNone), MapRow::Stored, ());

  // Damaged comes before outdated: downloaded again when the catalog has it, only deleted when it does not, nothing
  // until that is known (not "unknown, Delete only" while the catalog loads).
  TEST_EQUAL(row(true, Known::Yes, true, kNone), MapRow::Damaged, ());
  TEST_EQUAL(tap(true, Known::Yes, true, kNone), Tap::Download, ());
  TEST_EQUAL(row(true, Known::No, false, kNone), MapRow::DamagedUnknown, ());
  TEST_EQUAL(tap(true, Known::No, false, kNone), Tap::AskDelete, ());
  TEST_EQUAL(row(true, Known::NotYet, false, kNone), MapRow::Damaged, ());
  TEST_EQUAL(tap(true, Known::NotYet, false, kNone), Tap::None, ());

  // Its download first, in its row: cancelled while it downloads, not while it is checked, retried or dropped.
  TEST_EQUAL(row(true, Known::Yes, true, DownloadState::Downloading), MapRow::Downloading, ());
  TEST_EQUAL(tap(true, Known::Yes, true, DownloadState::Downloading), Tap::Cancel, ());
  TEST_EQUAL(row(false, Known::Yes, false, DownloadState::Checking), MapRow::Checking, ());
  TEST_EQUAL(tap(false, Known::Yes, false, DownloadState::Checking), Tap::None, ());
  TEST_EQUAL(row(true, Known::No, false, DownloadState::Failed), MapRow::Failed, ());
  TEST_EQUAL(tap(false, Known::Yes, true, DownloadState::Failed, Failure::NoNetwork), Tap::Download, ());
  TEST_EQUAL(tap(true, Known::Yes, false, DownloadState::Failed, Failure::NotOnServer), Tap::Dismiss, ());

  // Without a network it may use, a download going on waits, told so, and is cancelled as one going on; checking is
  // checking whatever the network.
  TEST_EQUAL(GetActiveState(false /* isChecking */, false /* hasNetwork */), DownloadState::Waiting, ());
  TEST_EQUAL(GetActiveState(false, true), DownloadState::Downloading, ());
  TEST_EQUAL(GetActiveState(true, false), DownloadState::Checking, ());
  TEST_EQUAL(row(false, Known::Yes, false, DownloadState::Waiting), MapRow::Waiting, ());
  TEST_EQUAL(tap(false, Known::Yes, false, DownloadState::Waiting), Tap::Cancel, ());
  TEST_EQUAL(GetDownloadTap(DownloadState::Waiting, Failure::None, false), Tap::Cancel, ());

  // No byte for some seconds is a network lost; a short pause is not.
  TEST(!IsSilent(0), ());
  TEST(!IsSilent(9.9), ());
  TEST(IsSilent(10), ());
  TEST(IsSilent(3600), ());
  // What it waits for by the setting of maps over mobile data.
  TEST_EQUAL(GetWaitingKey(true /* allowsMobileData */), "watch_download_waiting_network", ());
  TEST_EQUAL(GetWaitingKey(false), "watch_download_waiting_wifi", ());

  // A map of the catalog, or a download's own row.
  TEST_EQUAL(GetDownloadTap(kNone, Failure::None, false), Tap::Download, ());
  TEST_EQUAL(GetDownloadTap(kNone, Failure::None, true), Tap::None, ("Stored"));
  TEST_EQUAL(GetDownloadTap(DownloadState::Downloading, Failure::None, false), Tap::Cancel, ());
  TEST_EQUAL(GetDownloadTap(DownloadState::Checking, Failure::None, false), Tap::None, ());
  TEST_EQUAL(GetDownloadTap(DownloadState::Failed, Failure::NoSpace, false), Tap::Download, ());
  TEST_EQUAL(GetDownloadTap(DownloadState::Failed, Failure::Interrupted, false), Tap::Download, ());
  TEST_EQUAL(GetDownloadTap(DownloadState::Failed, Failure::NotOnServer, false), Tap::Dismiss, ());

  // "Update All" only with a country map; kept while its downloads go on.
  TEST(!OffersUpdateAll(false, true, false), ("The world maps alone are not offered"));
  TEST(!OffersUpdateAll(false, true, true), ());
  TEST(OffersUpdateAll(true, true, false), ());
  TEST(OffersUpdateAll(true, false, true), ());
  TEST(!OffersUpdateAll(true, false, false), ());

  // A partial file is kept to continue after a lost network or an interruption only.
  TEST(KeepsPartial(Failure::NoNetwork), ());
  TEST(KeepsPartial(Failure::Interrupted), ());
  TEST(!KeepsPartial(Failure::NoSpace), ());
  TEST(!KeepsPartial(Failure::NotOnServer), ());
  TEST(!KeepsPartial(Failure::None), ());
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

  // The 400 MB map broken at 90 % with 150 MB free: its retry needs its rest only and fits.
  TEST_EQUAL(GetMissingBytes(40 * kMB, 150 * kMB), 0, ());

  // Unknown free space (the platform could not read it): downloads go on.
  TEST_EQUAL(GetMissingBytes(400 * kMB, kUnknownFreeBytes), 0, ());
  TEST(StillFits(400 * kMB, kUnknownFreeBytes), ());

  // The space is checked once per percent of a download.
  TEST(IsNewPercent(0, 10, 1000), ());
  TEST(!IsNewPercent(10, 19, 1000), ());
  TEST(IsNewPercent(19, 20, 1000), ());
  TEST(IsNewPercent(990, 1000, 1000), ());
  TEST(!IsNewPercent(0, 10, 0), ("An unknown size"));

  // While a download runs, its rest must fit over half the reserve.
  TEST(StillFits(10 * kMB, 60 * kMB), ());
  TEST(!StillFits(10 * kMB, 60 * kMB - 1), ());
  TEST(!StillFits(0, 0), ("A disk filled by other apps ends the download"));
}

UNIT_TEST(MapDownload_Failures)
{
  using namespace map_download;
  // What the platform saw on one server.
  TEST_EQUAL(GetFailure(0, false, 1), Failure::NoSpace, ());
  TEST_EQUAL(GetFailure(200, true, 1), Failure::NoSpace, ("A full disk wins over the answer and the network"));
  // A write failed as on a full disk, but the disk has room: never "free up 0 bytes".
  TEST_EQUAL(GetFailure(0, false, 0), Failure::Interrupted, ());
  TEST_EQUAL(GetFailure(0, true, 0), Failure::NoNetwork, ());
  TEST_EQUAL(GetFailure(200, true, 0), Failure::NoNetwork, ("The connection broke off mid-file"));
  TEST_EQUAL(GetFailure(404, false, 0), Failure::NotOnServer, ());
  TEST_EQUAL(GetFailure(403, false, 0), Failure::NotOnServer, ());
  TEST_EQUAL(GetFailure(410, false, 0), Failure::NotOnServer, ());
  TEST_EQUAL(GetFailure(503, false, 0), Failure::Interrupted, ());
  TEST_EQUAL(GetFailure(200, false, 0), Failure::Interrupted, ("A whole answer that is not the catalog's file"));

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
