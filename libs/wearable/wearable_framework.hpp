#pragma once

#include "cpu_render/display_list.hpp"
#include "cpu_render/overlay_placer.hpp"
#include "cpu_render/tile_renderer.hpp"

#include "wearable/subway_layer.hpp"
#include "wearable/user_layer.hpp"

#include "indexer/map_style.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

class DataSource;
class FrozenDataSource;

namespace terrain
{
class TerrainProvider;
}  // namespace terrain

namespace wearable
{
struct Viewport
{
  m2::PointD m_center;  // mercator
  // Fractional zoom: the size of one 256 * visualScale pixel tile at zoom z is the world size / 2^z.
  double m_zoom = 15;
  uint32_t m_widthPx = 0;
  uint32_t m_heightPx = 0;
  // The direction at the top of the screen, radians clockwise from the north: the map turns with the
  // user while navigating, as on the phone. Labels stay upright.
  double m_heading = 0;
  // Pixels below the middle of the screen where the center is drawn, to show more of the way ahead.
  float m_centerOffsetPx = 0;
};

// Where tiles are drawn: a north-up square around the center that covers the screen at any heading,
// turned by the heading around the center's point on the screen (see WearableFramework::GetTileSpace).
struct TileSpace
{
  Viewport m_viewport;   // north-up, the square
  m2::PointF m_anchor;   // where the square's center is on the screen
  double m_heading = 0;  // the square is turned by minus this angle
};

struct VisibleTile
{
  cpu_render::TileKey m_key;
  m2::RectF m_screenRect;  // pixels of the tile space; tiles of a fractional zoom are scaled
};

// Whether the map file's container is whole: its section table read to the end, every section inside the file.
// Checked before a map is opened, so that a file cut in its transfer is skipped in Debug builds as well.
bool IsMapFileComplete(std::string const & path);

// Watch-side facade over the core: local maps, viewport math, tiles and labels. Much lighter than
// map::Framework and with no GPU code. Not thread safe: call it from one thread (or serial queue).
class WearableFramework
{
public:
  static double constexpr kMinZoom = 2;
  static double constexpr kMaxZoom = 19;

  struct Params
  {
    double m_visualScale = 2.0;
    MapStyle m_style = MapStyleDefaultLight;
    std::string m_lang = "en";
    // Tiles whose labels are kept for placing them again when the viewport moves.
    size_t m_overlayCacheTiles = 48;
  };

  // Platform resource and writable dirs must be set before: classificator, drules and symbols are
  // loaded from resources.
  explicit WearableFramework(Params const & params);
  ~WearableFramework();

  // Registers every .mwm in the directory and returns how many were registered.
  size_t RegisterMaps(std::string const & dir);
  // False for a missing, broken or older file; a broken one is remembered in GetBrokenMaps.
  bool RegisterMap(std::string const & path);
  // Forgets the map of this file, broken or not, so that it can be deleted.
  bool DeregisterMap(std::string const & path);
  // Maps whose files could not be read, by file name without extension: the apps offer to download them again.
  std::vector<std::string> GetBrokenMaps() const;
  // Registered country maps (World maps excluded), by file name without extension.
  std::vector<std::string> GetCountries() const;
  // Data versions of all registered maps, World maps included, by file name without extension.
  std::map<std::string, int64_t> GetMapVersions() const;
  // For routing on another thread: the data source is safe to read concurrently.
  DataSource & GetDataSource();
  // Union of the registered country maps (World maps excluded); empty if there are none.
  m2::RectD GetCountryMapsBounds() const { return m_countryBounds; }

  uint32_t GetTileSizePx() const { return m_renderer->GetTileSizePx(); }
  cpu_render::SymbolAtlas const & GetSymbolAtlas() const { return m_symbols; }
  // Icons in the atlas are drawn at this scale.
  float GetSymbolScale() const;

  static double ClampZoom(double zoom);
  static TileSpace GetTileSpace(Viewport const & viewport);
  m2::PointF ToScreen(Viewport const & viewport, m2::PointD const & mercator) const;
  m2::PointD FromScreen(Viewport const & viewport, m2::PointF const & px) const;
  // Tiles of the tile space of the viewport.
  std::vector<VisibleTile> GetVisibleTiles(Viewport const & viewport) const;
  // The largest zoom at which the rect fits into the screen with a margin; for an empty rect the zoom
  // of a street.
  double GetZoomToFit(m2::RectD const & rect, uint32_t widthPx, uint32_t heightPx) const;

  // Renders a tile and keeps its overlays for PlaceOverlays.
  cpu_render::DisplayList RenderTile(cpu_render::TileKey const & key);
  // Labels and icons of the visible tiles that were rendered, placed for this frame after `userLabels`
  // (screen pixels). Visible tiles become the most recently used in the overlay cache.
  cpu_render::PlacedOverlays PlaceOverlays(Viewport const & viewport, std::vector<VisibleTile> const & tiles,
                                           cpu_render::TextMeasurer const & measurer,
                                           std::vector<cpu_render::Overlay> const & userLabels = {});

  // Hiking and cycling routes of the map data drawn over their roads. Tiles must be rendered again.
  void SetTrailsVisible(bool hiking, bool cycling);

  // Terrain files (.twm) kept as on the phone, in "<terrainDir>/<version>/<id>.twm": registers the newest
  // version of every block and returns how many blocks are registered.
  size_t RegisterTerrain(std::string const & terrainDir);
  // Forgets the blocks so that their files can be deleted.
  void DeregisterTerrain(std::vector<std::string> const & ids);
  bool HasTerrain(m2::RectD const & rect) const;
  // Meters above the sea from the registered terrain, as the phone's place page shows for any point.
  std::optional<double> GetElevation(m2::PointD const & point) const;
  // Contour lines and hill shading from the registered terrain, as the phone's terrain layer. Tiles must
  // be rendered again.
  void SetTerrainVisible(bool visible);
  // The phone's subway layer: the rail lines of the maps' transit data over the map. Tiles must be rendered
  // again.
  void SetSubwayVisible(bool visible);
  bool IsSubwayVisible() const { return m_subwayVisible; }
  bool IsTerrainVisible() const { return m_terrainVisible; }

  // As the phone's map settings. Tiles must be rendered again.
  // Map labels and bookmark names 1.6 times larger.
  void SetLargeFont(bool large);
  void Set3dBuildings(bool enabled);
  // Names in other scripts in Latin letters.
  static void SetTransliteration(bool enabled);
  // Contour lines in feet and their heights; also what measurement_utils gives the app.
  static void SetImperialUnits(bool imperial);

  // The default or the outdoors style, light or dark, as the phone's map styles. Tiles must be rendered
  // again, and the symbols image taken again for the light or dark symbols.
  void SetStyle(MapStyle style);
  MapStyle GetStyle() const { return m_params.m_style; }

  UserLayer & GetUserLayer() { return m_userLayer; }
  UserFrame GetUserFrame(Viewport const & viewport) const;

private:
  void LoadSymbols();
  void UpdateRelations();
  void CacheOverlays(cpu_render::TileKey const & key, std::vector<cpu_render::Overlay> && overlays);
  void ClearOverlays();

  Params m_params;
  std::unique_ptr<FrozenDataSource> m_dataSource;
  std::unique_ptr<cpu_render::TileRenderer> m_renderer;
  // Registered country maps (World maps excluded) and their bounds.
  std::map<std::string, m2::RectD, std::less<>> m_countries;
  std::set<std::string> m_brokenMaps;
  m2::RectD m_countryBounds;
  UserLayer m_userLayer;
  cpu_render::SymbolAtlas m_symbols;
  std::unique_ptr<terrain::TerrainProvider> m_terrain;
  bool m_terrainVisible = false;
  bool m_hikingTrails = false;
  bool m_cyclingTrails = false;
  std::unique_ptr<SubwayLayer> m_subway;
  bool m_subwayVisible = false;

  // LRU: the most recently rendered tile goes to the front.
  std::list<cpu_render::TileKey> m_overlayOrder;
  std::map<cpu_render::TileKey, std::vector<cpu_render::Overlay>> m_overlays;
};
}  // namespace wearable
