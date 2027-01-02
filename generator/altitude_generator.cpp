#include "generator/altitude_generator.hpp"
#include "generator/srtm_parser.hpp"
#include "generator/tunnel_bridge_altitudes.hpp"

#include "routing/routing_helpers.hpp"

#include "indexer/classificator.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/feature_processor.hpp"
#include "indexer/ftypes_matcher.hpp"

#include "coding/elias_fano_select.hpp"
#include "coding/files_container.hpp"
#include "coding/succinct_mapper.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"
#include "base/checked_cast.hpp"
#include "base/logging.hpp"
#include "base/scope_guard.hpp"
#include "base/stl_helpers.hpp"

#include "defines.hpp"

#include <algorithm>
#include <vector>

#include "3party/succinct/rs_bit_vector.hpp"

using namespace feature;

namespace
{
using namespace routing;

class SrtmGetter : public AltitudeGetter
{
public:
  explicit SrtmGetter(std::string const & srtmDir) : m_srtmManager(srtmDir) {}

  // AltitudeGetter overrides:
  geometry::Altitude GetAltitude(m2::PointD const & p) override
  {
    return m_srtmManager.GetHeight(mercator::ToLatLon(p));
  }

private:
  generator::SrtmTileManager m_srtmManager;
};

class Processor
{
public:
  struct FeatureAltitude
  {
    FeatureAltitude() : m_featureId(0) {}
    FeatureAltitude(uint32_t featureId, Altitudes const & altitudes) : m_featureId(featureId), m_altitudes(altitudes) {}

    uint32_t m_featureId;
    Altitudes m_altitudes;
  };

  using TFeatureAltitudes = std::vector<FeatureAltitude>;

  explicit Processor(AltitudeGetter & altitudeGetter) : m_altitudeGetter(altitudeGetter) {}

  TFeatureAltitudes const & GetFeatureAltitudes() const { return m_featureAltitudes; }

  succinct::bit_vector_builder & GetAltitudeAvailabilityBuilder() { return m_altitudeAvailabilityBuilder; }

  geometry::Altitude GetMinAltitude() const
  {
    geometry::Altitude result = geometry::kInvalidAltitude;
    for (auto const & feature : m_featureAltitudes)
      for (auto const a : feature.m_altitudes.m_altitudes)
        result = (result == geometry::kInvalidAltitude) ? a : std::min(result, a);
    return result;
  }

  void operator()(FeatureType & f, uint32_t const & id)
  {
    if (id != m_altitudeAvailabilityBuilder.size())
    {
      LOG(LERROR, ("There's a gap in feature id order."));
      return;
    }

    bool hasAltitude = false;
    SCOPE_GUARD(altitudeAvailabilityBuilding, [&]() { m_altitudeAvailabilityBuilder.push_back(hasAltitude); });

    feature::TypesHolder const types(f);
    if (!routing::IsRoad(types))
      return;

    f.ParseGeometry(FeatureType::BEST_GEOMETRY);
    size_t const pointsCount = f.GetPointsCount();
    if (pointsCount == 0)
      return;

    geometry::Altitudes altitudes;
    std::vector<m2::PointD> points;
    for (size_t i = 0; i < pointsCount; ++i)
    {
      points.push_back(f.GetPoint(i));
      geometry::Altitude a = m_altitudeGetter.GetAltitude(points.back());
      // There may be no heights of the open sea.
      if (a == geometry::kInvalidAltitude && types.HasWithSubclass(m_ferryType))
        a = 0;
      if (a == geometry::kInvalidAltitude)
      {
        // One invalid point invalidates the whole feature.
        return;
      }

      altitudes.push_back(a);
    }

    hasAltitude = true;
    if (m_isBridgeOrTunnel(types))
    {
      m_tunnelsAndBridges.push_back({std::move(points), altitudes});
      m_tunnelOrBridgeIndices.push_back(m_featureAltitudes.size());
    }
    m_featureAltitudes.emplace_back(id, Altitudes(std::move(altitudes)));
  }

  void LevelTunnelsAndBridges(std::string const & mwmPath)
  {
    generator::GroundPoints tunnelAndBridgePoints;
    for (auto const & road : m_tunnelsAndBridges)
      tunnelAndBridgePoints.insert(road.m_points.begin(), road.m_points.end());

    generator::GroundPoints groundPoints;
    feature::ForEachFeature(mwmPath, [&](FeatureType & f, uint32_t)
    {
      feature::TypesHolder const types(f);
      if (!routing::IsRoad(types) || m_isBridgeOrTunnel(types))
        return;

      f.ParseGeometry(FeatureType::BEST_GEOMETRY);
      for (size_t i = 0; i < f.GetPointsCount(); ++i)
        if (auto const p = f.GetPoint(i); tunnelAndBridgePoints.contains(p))
          groundPoints.insert(p);
    });

    generator::LevelTunnelsAndBridges(m_tunnelsAndBridges, groundPoints);
    for (size_t i = 0; i < m_tunnelsAndBridges.size(); ++i)
    {
      m_featureAltitudes[m_tunnelOrBridgeIndices[i]].m_altitudes =
          Altitudes(std::move(m_tunnelsAndBridges[i].m_altitudes));
    }
  }

  bool HasAltitudeInfo() const { return !m_featureAltitudes.empty(); }

  bool IsFeatureAltitudesSorted()
  {
    return std::is_sorted(m_featureAltitudes.begin(), m_featureAltitudes.end(),
                          base::LessBy(&Processor::FeatureAltitude::m_featureId));
  }

private:
  AltitudeGetter & m_altitudeGetter;
  TFeatureAltitudes m_featureAltitudes;
  succinct::bit_vector_builder m_altitudeAvailabilityBuilder;
  ftypes::IsBridgeOrTunnelChecker const m_isBridgeOrTunnel;
  uint32_t const m_ferryType = classif().GetTypeByPath({"route", "ferry"});
  std::vector<generator::TunnelOrBridge> m_tunnelsAndBridges;
  // Positions of |m_tunnelsAndBridges| in |m_featureAltitudes|.
  std::vector<size_t> m_tunnelOrBridgeIndices;
};
}  // namespace

namespace routing
{
void BuildRoadAltitudes(std::string const & mwmPath, AltitudeGetter & altitudeGetter)
{
  try
  {
    // Preparing altitude information.
    Processor processor(altitudeGetter);
    feature::ForEachFeature(mwmPath, processor);

    if (!processor.HasAltitudeInfo())
    {
      LOG(LWARNING, ("No altitude information for road features of mwm:", mwmPath));
      return;
    }

    CHECK(processor.IsFeatureAltitudesSorted(), ());
    processor.LevelTunnelsAndBridges(mwmPath);

    FilesContainerW cont(mwmPath, FileWriter::OP_WRITE_EXISTING);
    auto w = cont.GetWriter(ALTITUDES_FILE_TAG);

    AltitudeHeader header;
    header.m_minAltitude = processor.GetMinAltitude();

    auto const startOffset = w->Pos();
    header.Serialize(*w);
    {
      // Altitude availability serialization.
      coding::FreezeVisitor<Writer> visitor(*w);
      succinct::bit_vector_builder & builder = processor.GetAltitudeAvailabilityBuilder();
      succinct::rs_bit_vector(&builder).map(visitor);
    }
    header.m_featureTableOffset = base::checked_cast<uint32_t>(w->Pos() - startOffset);

    std::vector<uint32_t> offsets;
    std::vector<uint8_t> deltas;
    {
      // Altitude info serialization to memory.
      MemWriter<std::vector<uint8_t>> writer(deltas);
      Processor::TFeatureAltitudes const & featureAltitudes = processor.GetFeatureAltitudes();
      for (auto const & a : featureAltitudes)
      {
        offsets.push_back(base::checked_cast<uint32_t>(writer.Pos()));
        a.m_altitudes.Serialize(header.m_minAltitude, writer);
      }
    }
    {
      // Altitude offsets serialization.
      CHECK(base::IsSortedAndUnique(offsets), ());

      coding::EliasFanoSelect::Builder builder(offsets.back(), offsets.size());
      for (uint32_t offset : offsets)
        builder.push_back(offset);

      coding::FreezeVisitor<Writer> visitor(*w);
      coding::EliasFanoSelect(builder).map(visitor);
    }
    // Writing altitude info.
    header.m_altitudesOffset = base::checked_cast<uint32_t>(w->Pos() - startOffset);
    w->Write(deltas.data(), deltas.size());
    w->WritePaddingByEnd(8);
    header.m_endOffset = base::checked_cast<uint32_t>(w->Pos() - startOffset);

    // Rewriting header info.
    auto const endOffset = w->Pos();
    w->Seek(startOffset);
    header.Serialize(w);
    w->Seek(endOffset);
    LOG(LINFO, (ALTITUDES_FILE_TAG, "section is ready. The size is", header.m_endOffset));
    if (processor.HasAltitudeInfo())
      LOG(LINFO, ("Min altitude is", processor.GetMinAltitude()));
    else
      LOG(LINFO, ("Min altitude isn't defined."));
  }
  catch (RootException const & e)
  {
    LOG(LERROR, ("An exception happened while creating", ALTITUDES_FILE_TAG, "section:", e.what()));
  }
}

void BuildRoadAltitudes(std::string const & mwmPath, std::string const & srtmDir)
{
  LOG(LINFO, ("mwmPath =", mwmPath, "srtmDir =", srtmDir));
  SrtmGetter srtmGetter(srtmDir);
  BuildRoadAltitudes(mwmPath, srtmGetter);
}
}  // namespace routing
