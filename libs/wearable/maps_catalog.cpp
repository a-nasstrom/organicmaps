#include "wearable/maps_catalog.hpp"

#include "storage/country_info_getter.hpp"
#include "storage/country_name_getter.hpp"
#include "storage/country_tree.hpp"

#include "platform/downloader_utils.hpp"
#include "platform/platform.hpp"
#include "platform/servers_list.hpp"

#include "coding/blake3.hpp"

#include "base/logging.hpp"
#include "base/string_utils.hpp"

#include "defines.hpp"

#include <algorithm>

namespace wearable
{
MapsCatalog::MapsCatalog(std::string const & locale)
  : m_tree(std::make_unique<storage::CountryTree>())
  , m_names(std::make_unique<storage::CountryNameGetter>())
{
  storage::CountriesInfo info;
  m_dataVersion = storage::LoadCountriesFromFile(COUNTRIES_FILE, *m_tree, info);
  m_names->SetLocale(locale);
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
  parent->ForEachChild([&](auto const & child) { children.push_back(MakeNode(child.Value().Name())); });
  std::sort(children.begin(), children.end(), [](Node const & l, Node const & r) { return l.m_name < r.m_name; });
  return children;
}

std::vector<MapsCatalog::Node> MapsCatalog::Search(std::string const & query, size_t maxCount) const
{
  std::vector<Node> found;
  auto const needle = strings::MakeLowerCase(query);
  if (needle.empty())
    return found;
  m_tree->GetRoot().ForEachDescendant([&](auto const & node)
  {
    if (!node.IsLeaf() || found.size() >= maxCount)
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

std::optional<MapsCatalog::Node> MapsCatalog::GetMapAt(m2::PointD const & point)
{
  if (!m_borders)
    m_borders = storage::CountryInfoReader::CreateCountryInfoGetter(GetPlatform());
  // The nearest region otherwise, also for a point at sea.
  auto const id = m_borders->GetRegionCountryId(point);
  if (id.empty() || !m_borders->BelongsToAnyRegion(point, {m_borders->GetRegionId(id)}))
    return std::nullopt;
  return GetMap(id);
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

bool MapsCatalog::CheckFile(std::string const & mapId, std::string const & path) const
{
  auto const * node = m_tree->FindFirstLeaf(mapId);
  if (!node)
    return false;
  auto const & file = node->Value().GetFile();
  uint64_t size = 0;
  if (!Platform::GetFileSizeByFullPath(path, size) || size != file.GetRemoteSize())
  {
    LOG(LWARNING, ("Wrong size of", mapId, size, "instead of", file.GetRemoteSize()));
    return false;
  }
  if (coding::Blake3::CalculateMwmBase64(path) != file.GetHash())
  {
    LOG(LWARNING, ("Wrong hash of", mapId));
    return false;
  }
  return true;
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
}  // namespace wearable
