#include "wearable/maps_catalog.hpp"

#include "storage/country_info_getter.hpp"
#include "storage/country_name_getter.hpp"
#include "storage/country_tree.hpp"
#include "storage/terrain_grid.hpp"

#include "platform/downloader_utils.hpp"
#include "platform/platform.hpp"
#include "platform/servers_list.hpp"

#include "coding/blake3.hpp"

#include "base/assert.hpp"
#include "base/file_name_utils.hpp"
#include "base/logging.hpp"
#include "base/string_utils.hpp"

#include "defines.hpp"

#include <algorithm>

namespace wearable
{
namespace
{
// They come with the first country map (GetDownloadSet): nothing to choose.
bool IsWorldMap(std::string const & id)
{
  return id == WORLD_FILE_NAME || id == WORLD_COASTS_FILE_NAME;
}
}  // namespace

MapsCatalog::MapsCatalog(std::string const & locale)
  : m_tree(std::make_unique<storage::CountryTree>())
  , m_names(std::make_unique<storage::CountryNameGetter>())
  , m_terrain(std::make_unique<storage::TerrainGrid>())
{
  storage::CountriesInfo info;
  m_dataVersion = storage::LoadCountriesFromFile(COUNTRIES_FILE, *m_tree, info);
  m_names->SetLocale(locale);

  // As Storage: the maps have no terrain without the grid.
  try
  {
    std::string content;
    GetPlatform().GetReader(TERRAIN_GRID_FILE)->ReadAsString(content);
    m_terrain->Parse(content);
  }
  catch (RootException const & e)
  {
    LOG(LWARNING, ("No terrain grid", e.Msg()));
  }
}

MapsCatalog::~MapsCatalog() = default;

MapsCatalog::Node MapsCatalog::MakeNode(std::string const & id) const
{
  Node node;
  node.m_id = id;
  node.m_name = m_names->Get(id);
  if (node.m_name.empty())
  {
    node.m_name = id;
    std::replace(node.m_name.begin(), node.m_name.end(), '_', ' ');
  }
  if (auto const * tree = m_tree->FindFirst(id))
  {
    auto const & country = tree->Value();
    node.m_isMap = tree->IsLeaf();
    node.m_sizeBytes = country.GetSubtreeMwmSizeBytes();
    node.m_mapsCount = country.GetSubtreeMwmCounter();
  }
  return node;
}

std::vector<MapsCatalog::Node> MapsCatalog::GetChildren(std::string const & parentId) const
{
  auto const * parent = parentId.empty() ? &m_tree->GetRoot() : m_tree->FindFirst(parentId);
  std::vector<Node> children;
  if (!parent)
    return children;
  parent->ForEachChild([&](auto const & child)
  {
    if (auto const & id = child.Value().Name(); !IsWorldMap(id))
      children.push_back(MakeNode(id));
  });
  std::sort(children.begin(), children.end(), [](Node const & l, Node const & r) { return l.m_name < r.m_name; });
  return children;
}

std::optional<MapsCatalog::Node> MapsCatalog::GetNode(std::string const & id) const
{
  if (!m_tree->FindFirst(id))
    return std::nullopt;
  return MakeNode(id);
}

std::optional<MapsCatalog::Node> MapsCatalog::GetCountry(std::string const & mapId) const
{
  auto const * node = m_tree->FindFirstLeaf(mapId);
  if (!node)
    return std::nullopt;
  while (node->HasParent() && !node->Parent().IsRoot())
    node = &node->Parent();
  return MakeNode(node->Value().Name());
}

std::vector<MapsCatalog::Node> MapsCatalog::GetMaps(std::string const & id) const
{
  std::vector<Node> maps;
  auto const * node = m_tree->FindFirst(id);
  if (!node)
    return maps;
  node->ForEachInSubtree([&](auto const & descendant)
  {
    if (!descendant.IsLeaf())
      return;
    auto const & mapId = descendant.Value().Name();
    if (std::none_of(maps.begin(), maps.end(), [&](Node const & n) { return n.m_id == mapId; }))
      maps.push_back(MakeNode(mapId));
  });
  return maps;
}

std::vector<MapsCatalog::Node> MapsCatalog::Search(std::string const & query, size_t maxCount) const
{
  std::vector<Node> found;
  auto const needle = strings::MakeLowerCase(query);
  if (needle.empty())
    return found;
  m_tree->GetRoot().ForEachDescendant([&](auto const & node)
  {
    if (!node.IsLeaf() || found.size() >= maxCount || IsWorldMap(node.Value().Name()))
      return;
    Node candidate = MakeNode(node.Value().Name());
    if (strings::MakeLowerCase(candidate.m_name).find(needle) != std::string::npos ||
        strings::MakeLowerCase(candidate.m_id).find(needle) != std::string::npos)
    {
      // Disputed territories are listed under several parents.
      if (std::none_of(found.begin(), found.end(), [&](Node const & n) { return n.m_id == candidate.m_id; }))
        found.push_back(std::move(candidate));
    }
  });
  return found;
}

storage::CountryInfoReader & MapsCatalog::GetBordersReader()
{
  if (!m_borders)
    m_borders = storage::CountryInfoReader::CreateCountryInfoReader(GetPlatform());
  return *m_borders;
}

std::optional<MapsCatalog::Node> MapsCatalog::GetMapAt(m2::PointD const & point)
{
  auto & borders = GetBordersReader();
  // The nearest region otherwise, also for a point at sea.
  auto const id = borders.GetRegionCountryId(point);
  if (id.empty() || !borders.BelongsToAnyRegion(point, {borders.GetRegionId(id)}))
    return std::nullopt;
  return GetMap(id);
}

std::vector<std::vector<m2::PointD>> MapsCatalog::GetBorders(std::string const & mapId)
{
  if (!GetMap(mapId))
    return {};
  auto & borders = GetBordersReader();
  std::vector<std::vector<m2::PointD>> rings;
  for (auto const & region : borders.LoadRegionsFromDisk(borders.GetRegionId(mapId)))
    rings.push_back(region.Data());
  return rings;
}

std::optional<MapsCatalog::Node> MapsCatalog::GetMap(std::string const & id) const
{
  auto const * node = m_tree->FindFirstLeaf(id);
  if (!node)
    return std::nullopt;
  return MakeNode(id);
}

std::string MapsCatalog::GetFileUrl(std::string const & mapId) const
{
  return downloader::GetFileDownloadUrl(mapId + DATA_FILE_EXTENSION, m_dataVersion);
}

namespace
{
// The size and the hash of the file, as Storage checks downloaded maps and terrain blocks.
bool CheckDownloadedFile(std::string const & id, std::string const & path, uint64_t expectedSize,
                         std::string const & expectedHash)
{
  uint64_t size = 0;
  if (!Platform::GetFileSizeByFullPath(path, size) || size != expectedSize)
  {
    LOG(LWARNING, ("Wrong size of", id, size, "instead of", expectedSize));
    return false;
  }
  if (coding::Blake3::CalculateMwmBase64(path) != expectedHash)
  {
    LOG(LWARNING, ("Wrong hash of", id));
    return false;
  }
  return true;
}
}  // namespace

bool MapsCatalog::CheckFile(std::string const & mapId, std::string const & path) const
{
  auto const * node = m_tree->FindFirstLeaf(mapId);
  if (!node)
    return false;
  auto const & file = node->Value().GetFile();
  return CheckDownloadedFile(mapId, path, file.GetRemoteSize(), file.GetHash());
}

namespace
{
MapsCatalog::TerrainBlock MakeTerrainBlock(storage::TerrainGrid::Block const & block)
{
  return {block.m_id, block.m_version, block.m_size, block.m_hash};
}
}  // namespace

std::vector<MapsCatalog::TerrainBlock> MapsCatalog::GetTerrainBlocks(std::string const & mapId) const
{
  std::vector<TerrainBlock> blocks;
  auto const * coverage = m_terrain->FindCoverage(mapId);
  if (!coverage)
    return blocks;
  blocks.reserve(coverage->size());
  for (uint32_t const index : *coverage)
    blocks.push_back(MakeTerrainBlock(m_terrain->GetBlock(index)));
  return blocks;
}

std::optional<MapsCatalog::TerrainBlock> MapsCatalog::GetTerrainBlock(std::string const & blockId) const
{
  auto const index = m_terrain->FindIndex(blockId);
  if (!index)
    return {};
  return MakeTerrainBlock(m_terrain->GetBlock(*index));
}

std::string MapsCatalog::GetTerrainFileUrl(TerrainBlock const & block)
{
  return downloader::GetTerrainDownloadUrl(block.m_version, block.m_id + TERRAIN_FILE_EXT);
}

std::string MapsCatalog::GetTerrainLocalPath(TerrainBlock const & block)
{
  return base::JoinPath(strings::to_string(block.m_version), block.m_id + TERRAIN_FILE_EXT);
}

bool MapsCatalog::CheckTerrainFile(TerrainBlock const & block, std::string const & path) const
{
  return CheckDownloadedFile(block.m_id, path, block.m_sizeBytes, block.m_hash);
}

std::optional<std::pair<int64_t, uint64_t>> MapsCatalog::GetFileVersion(std::string const & downloadId) const
{
  std::string_view const prefix = map_download::kTerrainPrefix;
  if (downloadId.starts_with(prefix))
  {
    auto const block = GetTerrainBlock(downloadId.substr(prefix.size()));
    if (!block)
      return {};
    return std::make_pair(block->m_version, block->m_sizeBytes);
  }
  auto const * node = m_tree->FindFirstLeaf(downloadId);
  if (!node)
    return {};
  return std::make_pair(m_dataVersion, node->Value().GetFile().GetRemoteSize());
}

MapsCatalog::DownloadSet MapsCatalog::GetDownloadSet(std::vector<std::string> const & downloadIds,
                                                     std::set<std::string> const & present,
                                                     std::map<std::string, uint64_t> const & kept,
                                                     std::string const & terrainDir) const
{
  std::string_view const prefix = map_download::kTerrainPrefix;
  DownloadSet set;
  std::set<std::string> added;
  auto const add = [&](std::string const & id)
  {
    auto const file = GetFileVersion(id);
    if (!file || !added.insert(id).second)
      return;
    auto const it = kept.find(id);
    uint64_t const keptBytes = it == kept.end() ? 0 : std::min(it->second, file->second);
    set.m_files.push_back({id, file->second, keptBytes});
    set.m_restBytes += file->second - keptBytes;
    set.m_sizeBytes += file->second;
  };

  bool withCountry = false;
  for (auto const & id : downloadIds)
  {
    add(id);
    withCountry = withCountry || (!id.starts_with(prefix) && !IsWorldMap(id));
  }
  if (withCountry)
    for (auto const * world : {WORLD_COASTS_FILE_NAME, WORLD_FILE_NAME})
      if (!present.contains(world))
        add(world);
  for (auto const & id : downloadIds)
  {
    if (id.starts_with(prefix))
      continue;
    for (auto const & block : GetTerrainBlocks(id))
    {
      auto const blockId = std::string(prefix) + block.m_id;
      if (!present.contains(blockId) &&
          !Platform::IsFileExistsByFullPath(base::JoinPath(terrainDir, GetTerrainLocalPath(block))))
        add(blockId);
    }
  }
  return set;
}

uint64_t MapsCatalog::GetShownSize(std::string const & nodeId, std::set<std::string> const & present,
                                   std::string const & terrainDir) const
{
  std::vector<std::string> missing;
  uint64_t stored = 0;
  for (auto const & map : GetMaps(nodeId))
    if (present.contains(map.m_id))
      stored += map.m_sizeBytes;
    else
      missing.push_back(map.m_id);
  if (missing.empty())
    return stored;
  return GetDownloadSet(missing, present, {}, terrainDir).m_sizeBytes;
}

namespace
{
// A file name cannot hold the slash of a terrain download id.
char constexpr kSlashInName = '~';
}  // namespace

std::string MapsCatalog::GetPartialName(std::string const & downloadId) const
{
  auto const file = GetFileVersion(downloadId);
  if (!file)
    return {};
  std::string name = downloadId;
  std::replace(name.begin(), name.end(), '/', kSlashInName);
  return name + '.' + strings::to_string(file->first) + '.' + strings::to_string(file->second);
}

std::optional<std::string> MapsCatalog::GetPartialDownloadId(std::string const & name) const
{
  // From the end: a map's id may hold dots.
  auto const sizeDot = name.rfind('.');
  if (sizeDot == std::string::npos || sizeDot == 0)
    return {};
  auto const versionDot = name.rfind('.', sizeDot - 1);
  if (versionDot == std::string::npos || versionDot == 0)
    return {};
  int64_t version = 0;
  uint64_t size = 0;
  if (!strings::to_int(name.substr(versionDot + 1, sizeDot - versionDot - 1), version) ||
      !strings::to_uint64(name.substr(sizeDot + 1), size))
    return {};
  std::string id = name.substr(0, versionDot);
  std::replace(id.begin(), id.end(), kSlashInName, '/');
  auto const file = GetFileVersion(id);
  if (!file || file->first != version || file->second != size)
    return {};
  return id;
}

std::vector<std::string> MapsCatalog::GetServers(std::string const & metaServerAnswer)
{
  auto config = downloader::ParseMetaConfig(metaServerAnswer);
  if (!config || config->servers.empty())
    config = downloader::ParseMetaConfig(GetPlatform().DefaultUrlsJSON());
  return config ? config->servers : std::vector<std::string>();
}

std::string MapsCatalog::GetMetaServerUrl()
{
  return GetPlatform().MetaServerUrl();
}

namespace map_download
{
namespace
{
char constexpr kFinishedExtension[] = ".done";
}  // namespace

std::string GetFinishedName(std::string const & downloadId)
{
  std::string name = downloadId;
  std::replace(name.begin(), name.end(), '/', kSlashInName);
  return name + kFinishedExtension;
}

std::optional<std::string> GetFinishedDownloadId(std::string const & name)
{
  std::string_view const extension = kFinishedExtension;
  if (name.size() <= extension.size() || !name.ends_with(extension))
    return {};
  std::string id = name.substr(0, name.size() - extension.size());
  std::replace(id.begin(), id.end(), kSlashInName, '/');
  return id;
}

LaunchFile GetLaunchFile(std::string const & name, std::set<std::string> const & taskIds,
                         std::set<std::string> const & takenIds)
{
  auto const id = GetFinishedDownloadId(name);
  if (!id)
    return LaunchFile::Delete;
  if (taskIds.contains(*id) || takenIds.contains(*id))
    return LaunchFile::Leave;
  return LaunchFile::Adopt;
}

uint64_t GetMissingBytes(uint64_t bytes, uint64_t freeBytes)
{
  uint64_t const needed = bytes + kReserveBytes;
  return needed > freeBytes ? needed - freeBytes : 0;
}

bool StillFits(uint64_t remainingBytes, uint64_t freeBytes)
{
  return remainingBytes + kReserveBytes / 2 <= freeBytes;
}

bool IsNewPercent(uint64_t writtenBefore, uint64_t written, uint64_t total)
{
  return total > 0 && writtenBefore * 100 / total != written * 100 / total;
}

Failure GetFailure(int httpStatus, bool isOffline, uint64_t missingBytes)
{
  if (missingBytes > 0)
    return Failure::NoSpace;
  if (isOffline)
    return Failure::NoNetwork;
  // The servers answer 403 for a file they do not have, as 404.
  if (httpStatus == 403 || httpStatus == 404 || httpStatus == 410)
    return Failure::NotOnServer;
  return Failure::Interrupted;
}

Answer GetAnswer(int httpStatus, bool isRange)
{
  switch (httpStatus)
  {
  case 200: return Answer::FromStart;
  case 206: return isRange ? Answer::Continues : Answer::Fails;
  // The partial file is as long as the server's file or longer.
  case 416: return isRange ? Answer::Restart : Answer::Fails;
  default: return Answer::Fails;
  }
}

bool TriesNextServer(Failure failure)
{
  return failure == Failure::NotOnServer || failure == Failure::Interrupted;
}

Failure Combine(Failure previous, Failure attempt)
{
  if (previous == Failure::None || previous == attempt)
    return attempt;
  if (attempt == Failure::None)
    return previous;
  if (previous == Failure::NoSpace || attempt == Failure::NoSpace)
    return Failure::NoSpace;
  return Failure::Interrupted;
}

bool CanRetry(Failure failure)
{
  return failure != Failure::NotOnServer && failure != Failure::None;
}

bool KeepsPartial(Failure failure)
{
  return failure == Failure::NoNetwork || failure == Failure::Interrupted;
}

DownloadState GetActiveState(bool isChecking, bool hasNetwork)
{
  if (isChecking)
    return DownloadState::Checking;
  return hasNetwork ? DownloadState::Downloading : DownloadState::Waiting;
}

bool IsSilent(double secondsWithoutBytes)
{
  // Longer than a server takes to answer over the phone's link, short enough to be told while the user looks.
  double constexpr kSilenceSeconds = 10;
  return secondsWithoutBytes >= kSilenceSeconds;
}

std::string GetWaitingKey(bool allowsMobileData)
{
  return allowsMobileData ? "watch_download_waiting_network" : "watch_download_waiting_wifi";
}

MapRow GetLocalMapRow(bool isDamaged, Known known, bool isOutdated, DownloadState download)
{
  switch (download)
  {
  case DownloadState::Downloading: return MapRow::Downloading;
  case DownloadState::Waiting: return MapRow::Waiting;
  case DownloadState::Checking: return MapRow::Checking;
  case DownloadState::Failed: return MapRow::Failed;
  case DownloadState::None: break;
  }
  if (isDamaged)
    return known == Known::No ? MapRow::DamagedUnknown : MapRow::Damaged;
  return isOutdated ? MapRow::Outdated : MapRow::Stored;
}

Tap GetLocalMapTap(bool isDamaged, Known known, bool isOutdated, DownloadState download, Failure failure)
{
  switch (GetLocalMapRow(isDamaged, known, isOutdated, download))
  {
  case MapRow::Stored: return Tap::AskDelete;
  case MapRow::Outdated: return Tap::Download;
  case MapRow::Damaged: return known == Known::Yes ? Tap::Download : Tap::None;
  case MapRow::DamagedUnknown: return Tap::AskDelete;
  case MapRow::Downloading:
  case MapRow::Waiting:
  case MapRow::Checking:
  case MapRow::Failed: return GetDownloadTap(download, failure, false);
  }
  UNREACHABLE();
}

Tap GetDownloadTap(DownloadState download, Failure failure, bool isStored)
{
  switch (download)
  {
  case DownloadState::None: return isStored ? Tap::None : Tap::Download;
  case DownloadState::Downloading:
  case DownloadState::Waiting: return Tap::Cancel;
  case DownloadState::Checking: return Tap::None;
  case DownloadState::Failed: return CanRetry(failure) ? Tap::Download : Tap::Dismiss;
  }
  UNREACHABLE();
}

bool OffersUpdateAll(bool hasCountryMaps, bool hasUpdates, bool isUpdating)
{
  return hasCountryMaps && (hasUpdates || isUpdating);
}

std::string GetFailureKey(Failure failure)
{
  switch (failure)
  {
  case Failure::None: return {};
  case Failure::NoSpace: return "watch_download_no_space";
  case Failure::NoNetwork: return "watch_download_no_network";
  case Failure::NotOnServer: return "watch_download_not_on_server";
  case Failure::Interrupted: return "watch_download_interrupted";
  }
  UNREACHABLE();
}

std::string DebugPrint(Failure failure)
{
  switch (failure)
  {
  case Failure::None: return "None";
  case Failure::NoSpace: return "NoSpace";
  case Failure::NoNetwork: return "NoNetwork";
  case Failure::NotOnServer: return "NotOnServer";
  case Failure::Interrupted: return "Interrupted";
  }
  UNREACHABLE();
}
std::string DebugPrint(Answer answer)
{
  switch (answer)
  {
  case Answer::Fails: return "Fails";
  case Answer::FromStart: return "FromStart";
  case Answer::Continues: return "Continues";
  case Answer::Restart: return "Restart";
  }
  UNREACHABLE();
}
std::string DebugPrint(DownloadState state)
{
  switch (state)
  {
  case DownloadState::None: return "None";
  case DownloadState::Downloading: return "Downloading";
  case DownloadState::Checking: return "Checking";
  case DownloadState::Failed: return "Failed";
  case DownloadState::Waiting: return "Waiting";
  }
  UNREACHABLE();
}

std::string DebugPrint(MapRow row)
{
  switch (row)
  {
  case MapRow::Stored: return "Stored";
  case MapRow::Outdated: return "Outdated";
  case MapRow::Damaged: return "Damaged";
  case MapRow::DamagedUnknown: return "DamagedUnknown";
  case MapRow::Downloading: return "Downloading";
  case MapRow::Checking: return "Checking";
  case MapRow::Failed: return "Failed";
  case MapRow::Waiting: return "Waiting";
  }
  UNREACHABLE();
}

std::string DebugPrint(Tap tap)
{
  switch (tap)
  {
  case Tap::None: return "None";
  case Tap::Download: return "Download";
  case Tap::Cancel: return "Cancel";
  case Tap::Dismiss: return "Dismiss";
  case Tap::AskDelete: return "AskDelete";
  }
  UNREACHABLE();
}

std::string DebugPrint(LaunchFile file)
{
  switch (file)
  {
  case LaunchFile::Adopt: return "Adopt";
  case LaunchFile::Leave: return "Leave";
  case LaunchFile::Delete: return "Delete";
  }
  UNREACHABLE();
}
}  // namespace map_download
}  // namespace wearable
