#pragma once

#include "geometry/point2d.hpp"

#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace storage
{
class CountryInfoReader;
class CountryNameGetter;
class CountryTree;
class TerrainGrid;
}  // namespace storage

namespace wearable
{
// The maps the watch can download by itself: the countries tree of the app's data version
// (countries.json), with localized names, sizes and hashes, and where the files are on the servers.
class MapsCatalog
{
public:
  struct Node
  {
    std::string m_id;
    std::string m_name;        // localized
    bool m_isMap = false;      // a downloadable file, not a group
    uint64_t m_sizeBytes = 0;  // of the map, or of all maps of the group
    uint32_t m_mapsCount = 0;
  };

  // `locale` is like "ru" or "pt_BR", for the names.
  explicit MapsCatalog(std::string const & locale);
  ~MapsCatalog();

  int64_t GetDataVersion() const { return m_dataVersion; }

  // Children of a group; an empty id is the root. Without the maps of the world, as Search.
  std::vector<Node> GetChildren(std::string const & parentId) const;
  // Maps (not groups) whose localized name or id contains the query, case ignored.
  std::vector<Node> Search(std::string const & query, size_t maxCount) const;
  // The map that covers the point, if any. Loads the borders on the first call.
  std::optional<Node> GetMapAt(m2::PointD const & point);
  std::optional<Node> GetMap(std::string const & id) const;
  // A map or a group.
  std::optional<Node> GetNode(std::string const & id) const;
  // The localized name of a map or a group; for a file name the catalog does not know, its words.
  std::string GetName(std::string const & id) const { return MakeNode(id).m_name; }
  // The country of the map: its group under the root of the tree, or the map itself when it is a whole
  // country; nothing for an unknown map.
  std::optional<Node> GetCountry(std::string const & mapId) const;
  // The maps (not groups) of a group or the map itself, each once.
  std::vector<Node> GetMaps(std::string const & id) const;
  // The borders of the map's region, as closed rings in mercator; empty for an unknown map.
  std::vector<std::vector<m2::PointD>> GetBorders(std::string const & mapId);

  // The file of the map relative to a server, like "maps/261110/Austria_Carinthia.mwm".
  std::string GetFileUrl(std::string const & mapId) const;
  // Whether a downloaded file is the map of this data version: its size and BLAKE3 hash.
  bool CheckFile(std::string const & mapId, std::string const & path) const;

  // A terrain file (.twm) for contour lines and hill shading, versioned apart from the maps.
  struct TerrainBlock
  {
    std::string m_id;  // like "N45E012"
    int64_t m_version = 0;
    uint64_t m_sizeBytes = 0;
    std::string m_hash;
  };

  // The terrain blocks of a map, as the phone downloads them with it; empty for maps without terrain.
  std::vector<TerrainBlock> GetTerrainBlocks(std::string const & mapId) const;
  std::optional<TerrainBlock> GetTerrainBlock(std::string const & blockId) const;
  // The file of the block relative to a server, like "terrain/261104/N45E012.twm".
  static std::string GetTerrainFileUrl(TerrainBlock const & block);
  // Where the block is kept relative to the terrain directory, "<version>/<id>.twm", as on the phone.
  static std::string GetTerrainLocalPath(TerrainBlock const & block);
  bool CheckTerrainFile(TerrainBlock const & block, std::string const & path) const;

  // A file a download brings: its download id, its size, and how much of it a kept partial file already holds.
  struct DownloadFile
  {
    std::string m_downloadId;
    uint64_t m_sizeBytes = 0;
    uint64_t m_keptBytes = 0;
  };
  struct DownloadSet
  {
    std::vector<DownloadFile> m_files;
    // What is left to download of them: a kept partial file is counted once.
    uint64_t m_restBytes = 0;
    // What they take on the disk once downloaded.
    uint64_t m_sizeBytes = 0;
  };
  // What a download of `downloadIds` (maps or terrain blocks, none of them being downloaded) brings, as the phone
  // downloads a map: the files asked for, even those on the watch (an update, a damaged map); with a country map, the
  // world maps; the terrain blocks of the maps asked for whose files are not in `terrainDir`. `present` holds the
  // download ids that need nothing: usable on the watch, or being downloaded. `kept`: the bytes of kept partial files.
  DownloadSet GetDownloadSet(std::vector<std::string> const & downloadIds, std::set<std::string> const & present,
                             std::map<std::string, uint64_t> const & kept, std::string const & terrainDir) const;

  // The size a row of the catalog shows, a map or a group of maps (on a map's card too): what a download of its maps
  // not on the watch fetches and stores with what comes with them, the world maps with a first country map and the
  // terrain blocks not on the disk (the full run's M3); with all its maps on the watch, what they take. `present` and
  // `terrainDir` as for GetDownloadSet: a refusal for the free space counts the same set.
  uint64_t GetShownSize(std::string const & nodeId, std::set<std::string> const & present,
                        std::string const & terrainDir) const;

  // The name of a download's partial file, kept between attempts and launches to continue it: the download id (see
  // map_download::kTerrainPrefix) with the version and the size of the file it is a part of, so that a part of
  // another catalog's file is never continued. Empty for an unknown id.
  std::string GetPartialName(std::string const & downloadId) const;
  // The download id of a partial file of this catalog's files; nothing for another name, or for a part of another
  // version or size: such a file is deleted.
  std::optional<std::string> GetPartialDownloadId(std::string const & name) const;

  // Download servers from the meta server's answer, or the built-in ones when it cannot be parsed.
  static std::vector<std::string> GetServers(std::string const & metaServerAnswer);
  static std::string GetMetaServerUrl();

private:
  Node MakeNode(std::string const & id) const;
  // The version and the size of a map's or a terrain block's file, by download id.
  std::optional<std::pair<int64_t, uint64_t>> GetFileVersion(std::string const & downloadId) const;

  std::unique_ptr<storage::CountryTree> m_tree;
  std::unique_ptr<storage::CountryNameGetter> m_names;
  storage::CountryInfoReader & GetBordersReader();

  std::unique_ptr<storage::CountryInfoReader> m_borders;
  std::unique_ptr<storage::TerrainGrid> m_terrain;
  int64_t m_dataVersion = 0;
};

// The rules of the watch's own downloads (maps, the world maps, terrain), the same on both watches.
namespace map_download
{
// The download id of a terrain block is this and the block's id, like "terrain/N45E012"; a map's is its file name.
char constexpr kTerrainPrefix[] = "terrain/";
// The free space downloads leave: for the outing recorded after them (its journal and track take a few MB a day),
// the app's lists and settings, and the system, which fails to write and slows down on a nearly full disk. A file is
// downloaded once and moved within the disk, so it needs no room twice.
uint64_t constexpr kReserveBytes = 100 * 1024 * 1024;
// Free bytes the platform could not read: the downloads go on, guarded by their check once per percent.
uint64_t constexpr kUnknownFreeBytes = std::numeric_limits<uint64_t>::max();

// When downloads are asked for: the bytes to free so that `bytes` fit with the reserve; 0 when they fit. `bytes` are
// the rest of the files asked for (MapsCatalog::DownloadSet) and the rest of the downloads going on.
uint64_t GetMissingBytes(uint64_t bytes, uint64_t freeBytes);
// At the start of each attempt and once per percent (IsNewPercent) of a download: whether its own rest still fits over
// half the reserve. Other apps can fill the disk meanwhile; the download then ends before the disk is full. The other
// downloads check their own rest; that they fit together was checked when they were asked for.
bool StillFits(uint64_t remainingBytes, uint64_t freeBytes);
// Whether `written` crossed a percent of `total` since `writtenBefore`.
bool IsNewPercent(uint64_t writtenBefore, uint64_t written, uint64_t total);

// Why a download failed, as both watches tell it. The values are those of the bridges' enums.
enum class Failure : uint8_t
{
  None = 0,
  NoSpace = 1,
  NoNetwork = 2,
  NotOnServer = 3,
  Interrupted = 4,
};

// One attempt on one server, from what the platform saw: the HTTP status of the answer (0 without one), a network
// that could not be reached or that broke off (the partial file is kept to continue), and for a write that failed as
// on a full disk the bytes to free (GetMissingBytes of the rest). A full disk is told only with bytes to free: with
// room after all, it is an interruption. A whole answer whose file is not the catalog's is an interruption too.
Failure GetFailure(int httpStatus, bool isOffline, uint64_t missingBytes);
// What the answer to a download request brings: the file from its start, the rest of a partial file (when a range was
// asked for), a partial file that is not a part of the server's file (it is dropped, and the file asked for again from
// its start), or a failure (GetFailure tells which).
enum class Answer : uint8_t
{
  Fails = 0,
  FromStart = 1,
  Continues = 2,
  Restart = 3,
};
Answer GetAnswer(int httpStatus, bool isRange);
// The next server can help when this one has no such file or broke off; not on a full disk or without a network.
bool TriesNextServer(Failure failure);
// The failure of a download from those of its attempts: what they agree on, a full disk, or an interruption.
Failure Combine(Failure previous, Failure attempt);
// Retry is offered unless the servers have no such file.
bool CanRetry(Failure failure);
// Whether a failed download keeps its partial file to be continued: after a lost network or an interruption; not after
// a full disk (the file is removed to give the space back) or a file the servers do not have.
bool KeepsPartial(Failure failure);

// A file the system finished while the app may be gone (watchOS's background session) waits under this name, made of
// its download id, until it is checked and installed; at a launch such files are adopted: checked against the
// catalog's hash and installed, as Wear OS continues its partial files (wearos A5).
std::string GetFinishedName(std::string const & downloadId);
// The download id of a finished file's name; nothing for another file.
std::optional<std::string> GetFinishedDownloadId(std::string const & name);

// What a launch does with a file in the downloads folder (not resume data), once the session has reported its tasks.
enum class LaunchFile : uint8_t
{
  // A finished file without a task: checked and installed.
  Adopt,
  // One whose download the session still knows, running or just completed, or one this run took already: the
  // session's own event or that check delivers it. Deleting it would fetch the file again (review 9 P1-8).
  Leave,
  // Not a finished file: of an older scheme.
  Delete,
};
LaunchFile GetLaunchFile(std::string const & name, std::set<std::string> const & taskIds,
                         std::set<std::string> const & takenIds);

// The state of a download, as the bridges keep it.
enum class DownloadState : uint8_t
{
  None = 0,
  Downloading = 1,
  Checking = 2,
  Failed = 3,
  // Going on, but with no network it may use: it continues by itself when there is one again (the full run's A3).
  Waiting = 4,
};
// A download going on: being checked, waiting for a network it may use (one at all, or one without mobile data when
// that is off), or downloading.
DownloadState GetActiveState(bool isChecking, bool hasNetwork);
// Whether a download without a byte for so long waits for its network: watchOS tells an app nothing else of it on a
// real watch (Apple's TN3135: outside audio streaming and calls a path monitor finds no path there).
bool IsSilent(double secondsWithoutBytes);
// The string key of what a waiting download waits for: any network, or Wi-Fi when maps may not come over mobile data.
std::string GetWaitingKey(bool allowsMobileData);
// Whether the catalog has a map: not known until the catalog has been read.
enum class Known : uint8_t
{
  NotYet = 0,
  Yes = 1,
  No = 2,
};
// What the row of a map on the watch shows.
enum class MapRow : uint8_t
{
  Stored = 0,
  Outdated = 1,
  Damaged = 2,
  DamagedUnknown = 3,
  Downloading = 4,
  Checking = 5,
  Failed = 6,
  Waiting = 7,
};
// What a tap on a row does. Download also retries; AskDelete asks before the file goes.
enum class Tap : uint8_t
{
  None = 0,
  Download = 1,
  Cancel = 2,
  Dismiss = 3,
  AskDelete = 4,
};
// The row of a map on the watch: its download first (waiting for its network, cancelled as one going on); a damaged map
// before an outdated one, downloaded again when the catalog has it (its file stays until the new one replaces it), only
// deleted when the catalog does not, and nothing until that is known; an outdated one updated; a stored one offered to
// delete. A file being checked is not cancelled: it is moments from being installed.
MapRow GetLocalMapRow(bool isDamaged, Known known, bool isOutdated, DownloadState download);
Tap GetLocalMapTap(bool isDamaged, Known known, bool isOutdated, DownloadState download, Failure failure);
// A tap on a map of the catalog, or on a download's own row: download, cancel, retry or drop; nothing on a stored map.
Tap GetDownloadTap(DownloadState download, Failure failure, bool isStored);
// "Update All" is offered with a country map on the watch, while there is something to update or its downloads go on
// (its row stays, so that the rows under the finger do not move). Without a country map, not even the world maps:
// they come with the first map.
bool OffersUpdateAll(bool hasCountryMaps, bool hasUpdates, bool isUpdating);
// The string key of the failure's text; NoSpace's takes the bytes to free as its argument.
std::string GetFailureKey(Failure failure);
std::string DebugPrint(Failure failure);
std::string DebugPrint(Answer answer);
std::string DebugPrint(MapRow row);
std::string DebugPrint(DownloadState state);
std::string DebugPrint(Tap tap);
std::string DebugPrint(LaunchFile file);
}  // namespace map_download
}  // namespace wearable
