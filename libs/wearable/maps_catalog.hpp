#pragma once

#include "geometry/point2d.hpp"

#include <cstdint>
#include <memory>
#include <optional>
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

  // Children of a group; an empty id is the root.
  std::vector<Node> GetChildren(std::string const & parentId) const;
  // Maps (not groups) whose localized name or id contains the query, case ignored.
  std::vector<Node> Search(std::string const & query, size_t maxCount) const;
  // The map that covers the point, if any. Loads the borders on the first call.
  std::optional<Node> GetMapAt(m2::PointD const & point);
  std::optional<Node> GetMap(std::string const & id) const;
  // A map or a group.
  std::optional<Node> GetNode(std::string const & id) const;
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

  // Download servers from the meta server's answer, or the built-in ones when it cannot be parsed.
  static std::vector<std::string> GetServers(std::string const & metaServerAnswer);
  static std::string GetMetaServerUrl();

private:
  Node MakeNode(std::string const & id) const;

  std::unique_ptr<storage::CountryTree> m_tree;
  std::unique_ptr<storage::CountryNameGetter> m_names;
  storage::CountryInfoReader & GetBordersReader();

  std::unique_ptr<storage::CountryInfoReader> m_borders;
  std::unique_ptr<storage::TerrainGrid> m_terrain;
  int64_t m_dataVersion = 0;
};
}  // namespace wearable
