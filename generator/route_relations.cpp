#include "generator/route_relations.hpp"

#include "generator/feature_builder.hpp"
#include "generator/osm2type.hpp"
#include "generator/osm_element.hpp"

#include "indexer/features_offsets_table.hpp"

#include "kml/color_parser.hpp"

#include "platform/platform.hpp"

#include "coding/file_reader.hpp"
#include "coding/file_writer.hpp"
#include "coding/files_container.hpp"

#include "base/assert.hpp"
#include "base/logging.hpp"
#include "base/scope_guard.hpp"
#include "base/stl_helpers.hpp"

#include "defines.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace feature
{
class RelationBuilder
{
public:
  using Type = RouteRelationBase::Type;

  static std::optional<Type> GetType(std::string_view route)
  {
    // The first type is the main one: "bicycle;hiking".
    route = route.substr(0, route.find(';'));
    static std::pair<std::string_view, Type> constexpr kTypes[] = {
        {"foot", Type::Foot},
        {"walking", Type::Foot},
        {"nordic_walking", Type::Foot},
        {"hiking", Type::Hiking},
        {"bicycle", Type::Bicycle},
        {"mtb", Type::MTB},
        {"bus", Type::Bus},
        {"train", Type::Train},
        {"shuttle_train", Type::Train},
        {"tram", Type::Tram},
        {"trolleybus", Type::Trolleybus},
        {"ferry", Type::Ferry},
        {"subway", Type::Subway},
        {"share_taxi", Type::ShareTaxi},
        {"light_rail", Type::LightRail},
        {"aerialway", Type::Aerialway},
        {"funicular", Type::Funicular},
        {"monorail", Type::Monorail},
    };
    for (auto const & [name, type] : kTypes)
      if (name == route)
        return type;
    return {};
  }

  static dp::Color GetColor(OsmElement const & element)
  {
    auto color = kml::ParseHexColor(element.GetTag("colour"));
    if (!color)
      color = kml::ParseOSMColor(element.GetTag("colour"));
    if (!color)
    {
      // waycolor:background:foreground.., https://wiki.openstreetmap.org/wiki/Key:osmc:symbol
      auto const symbol = element.GetTag("osmc:symbol");
      color = kml::ParseOSMColor(std::string_view(symbol).substr(0, symbol.find(':')));
    }
    return color ? dp::Color(*color) : RouteRelationBase::kEmptyColor;
  }

  static RouteRelationBase Build(OsmElement const & element, Type type)
  {
    RouteRelationBase rel;
    rel.m_type = type;
    rel.m_color = GetColor(element);
    rel.m_network = element.GetTag("network");
    rel.m_ref = element.GetTag("ref");

    FeatureBuilderParams params;
    ftype::GetNames(element, params);
    // Only the main name on all languages.
    params.name.ForEach([&rel](int8_t lang, std::string_view name)
    {
      if (lang != StringUtf8Multilang::kInternationalCode && !StringUtf8Multilang::IsAltOrOldName(lang))
        rel.m_name.AddString(lang, name);
    });

    static std::pair<char const *, RouteRelationBase::IdxAndFlags> constexpr kParams[] = {
        {"cycle_network", RouteRelationBase::CycleNetworkIdx},
        {"operator", RouteRelationBase::OperatorIdx},
        {"official_ref", RouteRelationBase::OfficialRefIdx},
        {"from", RouteRelationBase::FromIdx},
        {"to", RouteRelationBase::ToIdx},
        {"wikipedia", RouteRelationBase::WikipediaIdx},
    };
    for (auto const & [key, idx] : kParams)
      rel.SetParam(element.GetTag(key), idx);
    return rel;
  }

  static RouteRelation Build(RouteRelationBase const & base, std::vector<uint32_t> && members,
                             std::vector<uint32_t> const & relMembers, std::vector<uint32_t> const & relParents)
  {
    RouteRelation rel;
    static_cast<RouteRelationBase &>(rel) = base;
    rel.m_ftMembers = std::move(members);
    rel.m_relMembers.assign(relMembers.begin(), relMembers.end());
    rel.m_relParents.assign(relParents.begin(), relParents.end());
    return rel;
  }
};
}  // namespace feature

namespace generator
{
std::optional<OsmRoute> OsmRoute::Parse(OsmElement const & element)
{
  if (!element.IsRelation())
    return {};

  auto const relationType = element.GetTag("type");
  if (relationType != "route" && relationType != "route_master")
    return {};

  auto const type =
      feature::RelationBuilder::GetType(element.GetTag(relationType == "route_master" ? "route_master" : "route"));
  if (!type)
    return {};

  OsmRoute route;
  route.m_id = element.m_id;
  route.m_base = feature::RelationBuilder::Build(element, *type);
  for (auto const & member : element.m_members)
  {
    switch (member.m_type)
    {
    case OsmElement::EntityType::Node: route.m_members.push_back(base::MakeOsmNode(member.m_ref)); break;
    case OsmElement::EntityType::Way: route.m_members.push_back(base::MakeOsmWay(member.m_ref)); break;
    case OsmElement::EntityType::Relation: route.m_relations.push_back(member.m_ref); break;
    default: break;
    }
  }
  return route;
}

// RouteRelationsCollector -------------------------------------------------------------------------

std::shared_ptr<CollectorInterface> RouteRelationsCollector::Clone(IDRInterfacePtr const &) const
{
  return std::make_shared<RouteRelationsCollector>(GetFilename());
}

void RouteRelationsCollector::CollectRawRelation(OsmElement const & element)
{
  if (auto route = OsmRoute::Parse(element))
    m_routes.push_back(std::move(*route));
}

void RouteRelationsCollector::MergeInto(RouteRelationsCollector & collector) const
{
  collector.m_routes.insert(collector.m_routes.end(), m_routes.begin(), m_routes.end());
}

void RouteRelationsCollector::Save()
{
  std::sort(m_routes.begin(), m_routes.end(), base::LessBy(&OsmRoute::m_id));

  FileWriter writer(GetFilename());
  WriteVarUint(writer, m_routes.size());
  for (auto const & route : m_routes)
    route.Write(writer);
}

// RouteRelationsBuilder ---------------------------------------------------------------------------

RouteRelationsBuilder::RouteRelationsBuilder(std::string const & filename)
{
  if (!Platform::IsFileExistsByFullPath(filename))
    return;

  FileReader reader(filename);
  ReaderSource src(reader);
  m_routes.resize(ReadVarUint<uint64_t>(src));
  for (uint32_t i = 0; i < m_routes.size(); ++i)
  {
    m_routes[i].Read(src);
    for (auto const & id : m_routes[i].m_members)
    {
      // A route may pass the same way several times.
      auto & owners = m_owners[id];
      if (owners.empty() || owners.back() != i)
        owners.push_back(i);
    }
  }
  m_used.resize(m_routes.size());
}

void RouteRelationsBuilder::AddFeature(feature::FeatureBuilder const & fb)
{
  if (!fb.HasOsmIds())
    return;
  if (auto const it = m_owners.find(MakeCompositeId(fb).m_mainId); it != m_owners.end())
    for (uint32_t const i : it->second)
      m_used[i] = true;
}

void RouteRelationsBuilder::Freeze()
{
  // Parents of the used routes, on all levels.
  for (bool changed = true; changed;)
  {
    changed = false;
    for (size_t i = 0; i < m_routes.size(); ++i)
    {
      if (m_used[i])
        continue;
      if (base::AnyOf(m_routes[i].m_relations, [this](uint64_t id) { return FindUsed(id).has_value(); }))
        m_used[i] = changed = true;
    }
  }

  m_mwmIndex.resize(m_routes.size());
  uint32_t count = 0;
  for (size_t i = 0; i < m_routes.size(); ++i)
    if (m_used[i])
      m_mwmIndex[i] = count++;
}

std::optional<size_t> RouteRelationsBuilder::FindUsed(uint64_t id) const
{
  auto const it = std::lower_bound(m_routes.begin(), m_routes.end(), id,
                                   [](OsmRoute const & route, uint64_t id) { return route.m_id < id; });
  if (it == m_routes.end() || it->m_id != id)
    return {};
  size_t const i = std::distance(m_routes.begin(), it);
  return m_used[i] ? std::optional(i) : std::nullopt;
}

std::vector<uint32_t> RouteRelationsBuilder::GetRelations(feature::FeatureBuilder const & fb) const
{
  std::vector<uint32_t> res;
  if (!fb.HasOsmIds())
    return res;
  if (auto const it = m_owners.find(MakeCompositeId(fb).m_mainId); it != m_owners.end())
  {
    for (uint32_t const i : it->second)
    {
      CHECK(m_used[i], (fb));
      res.push_back(m_mwmIndex[i]);
    }
  }
  return res;
}

void RouteRelationsBuilder::WriteSections(std::string const & mwmPath, OsmID2FeatureID const & osm2ft) const
{
  if (std::find(m_used.begin(), m_used.end(), true) == m_used.end())
    return;

  std::vector<std::vector<uint32_t>> children(m_routes.size()), parents(m_routes.size());
  for (size_t i = 0; i < m_routes.size(); ++i)
  {
    if (!m_used[i])
      continue;
    for (uint64_t const id : m_routes[i].m_relations)
      if (auto const child = FindUsed(id))
      {
        children[i].push_back(m_mwmIndex[*child]);
        parents[*child].push_back(m_mwmIndex[i]);
      }
  }

  feature::FeaturesOffsetsTable::Builder offsets, osmIds;
  {
    FilesContainerW container(mwmPath, FileWriter::OP_WRITE_EXISTING);
    auto writer = container.GetWriter(RELATIONS_FILE_TAG);
    auto const start = writer->Pos();
    for (size_t i = 0; i < m_routes.size(); ++i)
    {
      if (!m_used[i])
        continue;

      auto const & route = m_routes[i];
      std::vector<uint32_t> members;
      for (auto const & id : route.m_members)
      {
        auto const ids = osm2ft.GetFeatureIds(id);
        members.insert(members.end(), ids.begin(), ids.end());
      }
      base::SortUnique(children[i]);
      base::SortUnique(parents[i]);

      offsets.PushOffset(base::asserted_cast<uint32_t>(writer->Pos() - start));
      osmIds.PushOffset(base::asserted_cast<uint32_t>(route.m_id));
      feature::RelationBuilder::Build(route.m_base, std::move(members), children[i], parents[i]).Write(*writer);
    }
  }

  auto const writeTable = [&mwmPath](feature::FeaturesOffsetsTable::Builder & builder, std::string const & tag)
  {
    std::string const tmp = mwmPath + "." + tag;
    SCOPE_GUARD(_, [&tmp] { Platform::RemoveFileIfExists(tmp); });
    feature::FeaturesOffsetsTable::Build(builder)->Save(tmp);
    FilesContainerW(mwmPath, FileWriter::OP_WRITE_EXISTING).Write(tmp, tag);
  };
  writeTable(offsets, RELATION_OFFSETS_FILE_TAG);
  writeTable(osmIds, RELATION_OSMIDS_FILE_TAG);

  LOG(LINFO, ("Written route relations:", offsets.size()));
}
}  // namespace generator
