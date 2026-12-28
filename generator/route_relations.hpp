#pragma once

#include "generator/collector_interface.hpp"
#include "generator/gen_mwm_info.hpp"

#include "indexer/route_relation.hpp"

#include "base/geo_object_id.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace generator
{
/// A route of OSM (hiking, cycling, public transport, ..) with OSM ids instead of the feature ones.
struct OsmRoute
{
  static std::optional<OsmRoute> Parse(OsmElement const & element);

  template <class Sink>
  void Write(Sink & sink) const
  {
    WriteVarUint(sink, m_id);
    m_base.Write(sink);
    WriteVarUint(sink, m_members.size());
    for (auto const & id : m_members)
      WriteToSink(sink, id.GetEncodedId());
    WriteVarUint(sink, m_relations.size());
    WriteVarUintArray(m_relations, sink);
  }

  template <class Source>
  void Read(Source & src)
  {
    m_id = ReadVarUint<uint64_t>(src);
    m_base.Read(src);
    m_members.resize(ReadVarUint<uint64_t>(src));
    for (auto & id : m_members)
      id = base::GeoObjectId(ReadPrimitiveFromSource<uint64_t>(src));
    m_relations.resize(ReadVarUint<uint64_t>(src));
    for (auto & id : m_relations)
      id = ReadVarUint<uint64_t>(src);
  }

  uint64_t m_id = 0;
  feature::RouteRelationBase m_base;
  std::vector<base::GeoObjectId> m_members;  // Ways and nodes, in the order of the route.
  std::vector<uint64_t> m_relations;
};

/// Saves routes of the whole planet file for RouteRelationsBuilder.
class RouteRelationsCollector : public CollectorInterface
{
public:
  explicit RouteRelationsCollector(std::string const & filename) : CollectorInterface(filename) {}

  /// @name CollectorInterface overrides:
  /// @{
  std::shared_ptr<CollectorInterface> Clone(IDRInterfacePtr const & = {}) const override;
  void CollectRawRelation(OsmElement const & element) override;
  /// @}

  IMPLEMENT_COLLECTOR_IFACE(RouteRelationsCollector);
  void MergeInto(RouteRelationsCollector & collector) const;

protected:
  void Save() override;

private:
  std::vector<OsmRoute> m_routes;
};

/// Makes the relations' sections of one mwm. Relations are ordered by their OSM ids there.
class RouteRelationsBuilder
{
public:
  /// @param[in] filename Output of RouteRelationsCollector, there are no relations if it is absent.
  explicit RouteRelationsBuilder(std::string const & filename);

  /// Should be called for all features of the mwm, and then Freeze().
  void AddFeature(feature::FeatureBuilder const & fb);
  void Freeze();

  /// @return Sorted indices of the feature's relations in the mwm.
  std::vector<uint32_t> GetRelations(feature::FeatureBuilder const & fb) const;

  void WriteSections(std::string const & mwmPath, OsmID2FeatureID const & osm2ft) const;

private:
  /// @return Index in m_routes.
  std::optional<size_t> FindUsed(uint64_t id) const;

  std::vector<OsmRoute> m_routes;                                         // Sorted by id.
  std::unordered_map<base::GeoObjectId, std::vector<uint32_t>> m_owners;  // Member -> indices in m_routes.
  std::vector<bool> m_used;
  std::vector<uint32_t> m_mwmIndex;  // Index in m_routes -> index in the mwm.
};
}  // namespace generator
