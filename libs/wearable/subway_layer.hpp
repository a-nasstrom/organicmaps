#pragma once

#include "cpu_render/display_list.hpp"
#include "cpu_render/tile_renderer.hpp"

#include "indexer/feature_decl.hpp"
#include "indexer/mwm_set.hpp"

#include "geometry/point2d.hpp"

#include <map>
#include <memory>
#include <string>
#include <vector>

class DataSource;

namespace wearable
{
// The phone's "Subway" layer (drape's TransitSchemeBuilder): the lines of the rail transport of the maps'
// transit sections in their colors, their stations and the stations' names, drawn over the tiles.
class SubwayLayer
{
public:
  // From this zoom, as the phone's transit scheme.
  static int constexpr kMinZoom = 10;
  // Stations from this zoom, their names from the next.
  static int constexpr kStationsMinZoom = 12;

  struct Line
  {
    std::vector<m2::PointD> m_points;  // mercator
    cpu_render::ColorArgb m_color = 0;
  };

  struct Station
  {
    m2::PointD m_point;  // mercator
    std::string m_name;
    FeatureID m_featureId;
    // Of several lines: drawn larger, as the phone's transfers.
    bool m_isTransfer = false;
  };

  struct Scheme
  {
    std::vector<Line> m_lines;
    std::vector<Station> m_stations;
  };

  SubwayLayer(DataSource const & dataSource, std::string const & lang);

  // The lines and stations over the tile, appended to its display list: lines and stations to its geometry,
  // names to its overlays.
  void AddTo(cpu_render::TileKey const & key, float visualScale, bool isDark, cpu_render::DisplayList & list);
  // The maps changed: their schemes are read again.
  void Clear() { m_schemes.clear(); }

  // The scheme of a map, empty without a transit section or rail lines.
  Scheme const & GetScheme(MwmSet::MwmId const & id, bool isDark);

private:
  DataSource const & m_dataSource;
  int8_t m_lang;
  std::map<std::pair<MwmSet::MwmId, bool>, std::unique_ptr<Scheme>> m_schemes;
};
}  // namespace wearable
