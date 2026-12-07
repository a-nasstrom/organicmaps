#pragma once

#include "cpu_render/display_list.hpp"

#include "drape_frontend/relations_draw_info.hpp"

#include "indexer/map_style.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <compare>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

class DataSource;

namespace terrain
{
struct TerrainData;
}  // namespace terrain

namespace cpu_render
{
// XYZ tile: x grows to the east, y grows to the south, zoom 0 is one tile for the whole world.
struct TileKey
{
  int m_x = 0;
  int m_y = 0;
  int m_zoom = 0;

  auto operator<=>(TileKey const &) const = default;
};

std::string DebugPrint(TileKey const & key);

// The polyline moved sideways by `offset` pixels (to the right of its direction for a positive one,
// screen y down), as MapLibre's line-offset: each point moves along the bisector of its segments'
// normals by the miter length, and a corner sharper than a miter of 2 is cut by two points instead
// of a long spike.
std::vector<m2::PointF> OffsetPolyline(std::vector<m2::PointF> const & points, float offset);

// Mercator rect of a tile.
m2::RectD GetTileRect(TileKey const & key);

// Turns the features of one tile into a DisplayList using the drules of the current style. Tile zoom is
// the style zoom, the same as drape uses for a 256 * visualScale pixel tile.
class TileRenderer
{
public:
  struct Params
  {
    double m_visualScale = 2.0;
    MapStyle m_style = MapStyleDefaultLight;
    int8_t m_lang = 0;  // StringUtf8Multilang index for captions
    // World coastlines of the countries this returns true for are skipped above the World zooms, as in
    // drape: the country map has its own, more detailed coastline.
    std::function<bool(std::string_view countryName)> m_isCountryLoaded;
    // Hiking and cycling routes drawn over their roads as in the main apps; public transport is not.
    df::RelationsDrawSettings m_relations;
    // Reads the terrain of a mercator rect for a zoom (terrain::TerrainProvider::ReadTerrain); contour
    // lines and hill shading are drawn from it as in the main apps. Empty when the layer is off.
    using ReadTerrainFn = std::function<void(m2::RectD const & rect, int zoom, terrain::TerrainData & data)>;
    ReadTerrainFn m_readTerrain;
    // Map labels larger, as the phone's large font setting.
    double m_fontScale = 1.0;
    // Buildings raised to their heights, as the phone's 3D buildings, seen from the south at an angle.
    bool m_buildings3d = false;
  };

  TileRenderer(DataSource const & dataSource, Params params);

  uint32_t GetTileSizePx() const;
  void SetRelations(df::RelationsDrawSettings const & relations) { m_params.m_relations = relations; }
  void SetStyle(MapStyle style) { m_params.m_style = style; }
  void SetTerrainReader(Params::ReadTerrainFn readTerrain) { m_params.m_readTerrain = std::move(readTerrain); }
  void SetFontScale(double fontScale) { m_params.m_fontScale = fontScale; }
  void Set3dBuildings(bool enabled) { m_params.m_buildings3d = enabled; }
  DisplayList Render(TileKey const & key) const;

private:
  DataSource const & m_dataSource;
  Params m_params;
};
}  // namespace cpu_render
