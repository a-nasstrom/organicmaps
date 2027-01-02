#pragma once

#include "generator/collector_interface.hpp"

#include "geometry/point2d.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace generator
{
/// A bus, tram or trolleybus route of OSM.
struct TransitRoute
{
  enum class StopType : uint8_t
  {
    Platform,
    OnRoad,
    Unknown,  // The member has no role, tags of the node tell.
  };

  struct Stop
  {
    uint64_t m_id;  // Node
    StopType m_type;
    m2::PointD m_point;
  };

  uint64_t m_id = 0;
  std::string m_type;
  std::string m_number;
  std::string m_title;
  std::string m_color;
  std::string m_network;
  uint32_t m_intervalSec = 0;
  double m_lengthM = 0;
  std::vector<Stop> m_stops;
};

/// Makes the transit graph of OSM routes, in the format that routing::transit::BuildTransit() reads.
class TransitRoutesCollector : public CollectorInterface
{
public:
  TransitRoutesCollector(std::string const & filename, IDRInterfacePtr const & cache)
    : CollectorInterface(filename)
    , m_cache(cache)
  {}

  /// @name CollectorInterface overrides:
  /// @{
  std::shared_ptr<CollectorInterface> Clone(IDRInterfacePtr const & cache = {}) const override;
  void Collect(OsmElement const & element) override;
  void CollectRawRelation(OsmElement const & element) override;
  /// @}

  IMPLEMENT_COLLECTOR_IFACE(TransitRoutesCollector);
  void MergeInto(TransitRoutesCollector & collector) const;

protected:
  void Save() override;

private:
  double GetLengthM(uint64_t way) const;
  void FillStops(TransitRoute & route) const;

  IDRInterfacePtr m_cache;
  std::vector<TransitRoute> m_routes;
  std::unordered_map<uint64_t, TransitRoute::Stop> m_stops;  // All stops, by node
};

/// @param[in] interval Value of the OSM tag: minutes, hh:mm or hh:mm:ss.
std::optional<uint32_t> ParseTransitInterval(std::string_view interval);
}  // namespace generator
