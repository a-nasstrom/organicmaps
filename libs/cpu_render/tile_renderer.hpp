#pragma once

#include "cpu_render/display_list.hpp"

#include "drape_frontend/relations_draw_info.hpp"

#include "drape/color.hpp"

#include "indexer/map_style.hpp"
#include "indexer/route_relation.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <compare>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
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

// Mercator rect of a tile.
m2::RectD GetTileRect(TileKey const & key);

// A part of a line in tile pixels, and the pixels from the start of the whole line to it.
struct LinePart
{
  std::vector<m2::PointF> m_points;
  double m_start = 0;
};

// Cuts a line, its mercator points added one by one, into the parts inside the clip rect. Points too close to the last
// kept one are dropped along the whole line, not per part: neighbour tiles then keep the same points, and the dashes
// counted along them go on across the border.
class LineCutter
{
public:
  LineCutter(m2::RectD const & tileRect, m2::RectD const & clipRect, double pxPerUnit, float minStepPx);

  void Add(m2::PointD const & point);
  std::vector<LinePart> Finish();

private:
  void AddSegment(m2::PointD const & to);
  void Flush();
  m2::PointF ToPx(m2::PointD const & p) const;

  m2::RectD const m_tileRect;
  m2::RectD const m_clipRect;
  double const m_pxPerUnit;
  float const m_minStepPx;
  std::optional<m2::PointD> m_prev;
  // Too close to the previous one: kept only if it is the last of the line.
  std::optional<m2::PointD> m_pending;
  double m_length = 0;
  LinePart m_part;
  std::vector<LinePart> m_parts;
};

// Joins lines of one color and width that meet at their ends: a map's roads are mostly of two or three points, and a
// wide line costs the most by its ends.
class LineChains
{
public:
  // Without dashes: a line may be turned.
  void Add(LinePrimitive && line);
  std::vector<LinePrimitive> Finish() { return std::move(m_lines); }

private:
  using End = std::tuple<float, float, ColorArgb, float>;

  std::vector<LinePrimitive> m_lines;
  // The line that ends there.
  std::map<End, size_t> m_ends;
};

// One band of a road's routes: the first color all along and the others in dashes over it, so that they take turns. The
// dashes are counted from the start of the road, so every tile continues those of its neighbour.
std::vector<LinePrimitive> MakeTrailBand(LinePart const & part, std::vector<ColorArgb> const & colors, float width,
                                         float dash);

// The color a hiking or a cycling route is marked with, else one of its kind.
dp::Color GetTrailColor(feature::RouteRelationBase::Type type, dp::Color marked);

// The marks' colors are pure and shout on a map: less saturated and of one lightness here; the blues, the yellows and
// the greens each go to the one hue best seen on it (our choice, by eye).
dp::Color SoftenTrailColor(dp::Color color, MapStyle style);

// The band of the hiking and cycling routes along a road or a path, in points: wider than the road, which is drawn over
// it with its own dashes. Thinner from afar: the loops of a serpentine do not run together there.
struct TrailSize
{
  double m_width;
  double m_overRoad;
  // One color's turn.
  double m_dash;
};
TrailSize GetTrailSize(int zoom);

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
    // Hiking and cycling routes drawn as wide pale bands under their roads; public transport is not.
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
