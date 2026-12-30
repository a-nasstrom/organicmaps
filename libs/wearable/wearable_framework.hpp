#pragma once

#include "cpu_render/display_list.hpp"
#include "cpu_render/overlay_placer.hpp"
#include "cpu_render/tile_renderer.hpp"

#include "wearable/map_labels.hpp"
#include "wearable/navigation_screen.hpp"
#include "wearable/pick_point.hpp"
#include "wearable/point_direction.hpp"
#include "wearable/tile_plan.hpp"
#include "wearable/tilt.hpp"
#include "wearable/user_layer.hpp"

#include "indexer/map_style.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <cstdint>
#include <functional>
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
  // Pixels right of and below the middle of the screen where the center is drawn: beside a panel, and low to show more
  // of the way ahead (wearable::screen::GetFollowedAnchor).
  m2::PointF m_centerOffsetPx{0, 0};
  // Around the center's place.
  Tilt m_tilt;
};

// What is composed for a screen: a flat picture of the ground, bigger than the screen, which the watches then move,
// turn and tilt to the camera at the screen's rate. Its labels are placed as the screen shows them, upright and clear
// of each other, and kept by their points on the ground: the same transform takes them to the screen.
struct Frame
{
  // Of the picture, never tilted; the center is not in its middle.
  Viewport m_ground;
  Tilt m_tilt;
  // The screen around the center's place, in the picture's pixels as tilted.
  m2::RectF m_screen;
  float m_marginPx = 0;
  // Tilted, the ground the screen sees with the margin, in the picture's pixels; it widens ahead. Empty when flat: the
  // whole picture is seen.
  std::vector<m2::PointF> m_seen;

  // The picture's pixels as tilted.
  Viewport GetTilted() const;
  // The same but for the center: what was placed for one is moved to the other.
  bool IsMoved(Frame const & other) const;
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

// Whether the map file's container is whole: its section table read whole, every section inside the file.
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
  // The atlas's picture, of the current style.
  std::string ReadSymbolsPng() const { return ReadSymbolsFile("png"); }
  // Icons in the atlas are drawn at this scale.
  float GetSymbolScale() const;

  static double ClampZoom(double zoom);
  // The frame for the screen, this much bigger on each side.
  static Frame GetFrame(Viewport const & screen, uint32_t marginPx);
  // Whether the points of the picture are where its tiles are, this far from their edge.
  static bool IsSeen(Frame const & frame, std::vector<m2::PointF> const & points, float sparePx);
  static TileSpace GetTileSpace(Viewport const & viewport);
  m2::PointF ToScreen(Viewport const & viewport, m2::PointD const & mercator) const;
  m2::PointD FromScreen(Viewport const & viewport, m2::PointF const & px) const;
  // The marks of the direction to a point on this map (wearable::GetDirectionMarks), the points in mercator; the
  // position none while not known. `wayName`: the capsule with the way's name as it is on the screen.
  DirectionMarks GetDirectionMarks(Viewport const & viewport, m2::PointD const & target,
                                   std::optional<m2::PointD> const & position, screen::Screen const & screen,
                                   double panelWidth, m2::PointD const & textSize,
                                   std::optional<m2::RectD> const & wayName = {}) const;
  // Tiles of the tile space of the frame's ground: all of it, at any heading; tilted, only what the screen sees at this
  // one, as the square for any would take twice as many.
  std::vector<VisibleTile> GetVisibleTiles(Frame const & frame) const;
  std::vector<VisibleTile> GetVisibleTiles(Viewport const & viewport) const
  {
    return GetVisibleTiles(GetFrame(viewport, 0));
  }
  // What to render for the screen the map goes to, drawn by frames with this margin (wearable::GetTilePlan).
  TilePlan GetTilePlan(Viewport const & target, uint32_t marginPx, TileStep step,
                       std::function<bool(cpu_render::TileKey const &)> const & isRendered) const;

  // Renders a tile and keeps its overlays for PlaceOverlays.
  cpu_render::DisplayList RenderTile(cpu_render::TileKey const & key);
  // Labels and icons of the visible tiles that were rendered, placed for this frame after `userLabels`
  // (its pixels). Visible tiles become the most recently used in the overlay cache.
  cpu_render::PlacedOverlays PlaceOverlays(Frame const & frame, std::vector<VisibleTile> const & tiles,
                                           cpu_render::TextMeasurer const & measurer,
                                           std::vector<cpu_render::Overlay> const & userLabels = {});
  cpu_render::PlacedOverlays PlaceOverlays(Viewport const & viewport, std::vector<VisibleTile> const & tiles,
                                           cpu_render::TextMeasurer const & measurer,
                                           std::vector<cpu_render::Overlay> const & userLabels = {})
  {
    return PlaceOverlays(GetFrame(viewport, 0), tiles, measurer, userLabels);
  }

  struct Tapped
  {
    cpu_render::PlacedTarget const * m_target = nullptr;
    float m_distancePx = 0;
  };
  // The placed label or icon under a point of the frame's picture, as the screen shows them: within the radius of what
  // is drawn, the nearest by its object's point, which an icon covers this far around.
  static Tapped GetTapped(Frame const & frame, cpu_render::PlacedOverlays const & placed, m2::PointF const & point,
                          float radiusPx, float iconRadiusPx);
  // What the mark over this point of the map, on a screen of this zoom, is drawn to (pick_point.hpp): the nearest of
  // the placed targets, as GetTapped finds them, and the junctions, else the point itself. `last` is what was told
  // last: once the mark is on its point it stays, though the zoom changed and its icon is hidden. Of `stops` (those
  // MayRemoveStop allows) one within the radius goes before the rest: its letter is drawn over them; so does the target
  // of the `direction` shown on the map, by its mark.
  PickedPoint Pick(Frame const & frame, cpu_render::PlacedOverlays const & placed, m2::PointD const & mark, double zoom,
                   PickedPoint const & last, std::vector<PickStop> const & stops = {},
                   std::optional<PointDirection::Target> const & direction = {}) const;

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
  bool IsTerrainVisible() const { return m_terrainVisible; }

  // As the phone's map settings. Tiles must be rendered again.
  // Map labels and bookmark names 1.6 times larger.
  void SetLargeFont(bool large);
  void Set3dBuildings(bool enabled);
  // Contour lines in feet and their heights; also what measurement_utils gives the app.
  static void SetImperialUnits(bool imperial);

  // The default or the outdoors style, light or dark, as the phone's map styles. Tiles must be rendered
  // again, and the symbols image taken again: each view has its own.
  void SetStyle(MapStyle style);
  MapStyle GetStyle() const { return m_params.m_style; }

  // Starts and ends the outing's look of the map (map_labels.hpp) and follows the user on it; the tiles stay. Returns
  // whether the labels must be placed again.
  bool SetOuting(Outing const & outing);

  // The labels of the other ways (UserLayer::SetOtherWays) keep clear of its controls, the clock among them: to be told
  // with the ways and each time the controls change, the labels are placed again after it. The panel and the position
  // they keep off are the outing's (SetOuting), told without one too.
  void SetOtherWaysScreen(screen::Screen screen) { m_otherWaysScreen = std::move(screen); }
  // The other way meant by a tap at this point of the screen: by its label as it was placed last, or by a part of its
  // own within the radius when the route is not as near.
  std::optional<size_t> GetOtherWayAt(Viewport const & viewport, m2::PointF const & point, float radiusPx) const;

  UserLayer & GetUserLayer() { return m_userLayer; }
  // In the pixels of the frame's picture; the marks and the labels stand upright over it.
  UserFrame GetUserFrame(Frame const & frame) const;
  UserFrame GetUserFrame(Viewport const & viewport) const { return GetUserFrame(GetFrame(viewport, 0)); }

private:
  std::vector<VisibleTile> GetVisibleTiles(Frame const & frame, int tileZoom) const;
  std::string ReadSymbolsFile(std::string const & extension) const;
  void LoadSymbols();
  void UpdateRelations();
  void CacheOverlays(cpu_render::TileKey const & key, std::vector<cpu_render::Overlay> && overlays);
  void ClearOverlays();
  OutingStyle GetOutingStyle() const;
  // Told under the position: the name of the way followed, or of the route where the way along it has none.
  std::string GetWayName() const;
  // On the screen of the frame; keeps where they are.
  std::vector<cpu_render::PlacedCapsule> PlaceOtherWayLabels(Frame const & frame,
                                                             cpu_render::TextMeasurer const & measurer);

  Params m_params;
  std::unique_ptr<FrozenDataSource> m_dataSource;
  std::unique_ptr<cpu_render::TileRenderer> m_renderer;
  // Registered country maps (World maps excluded) and their bounds.
  std::map<std::string, m2::RectD, std::less<>> m_countries;
  std::set<std::string> m_brokenMaps;
  m2::RectD m_countryBounds;
  UserLayer m_userLayer;
  screen::Screen m_otherWaysScreen;
  // Where the user was when their labels were placed.
  std::optional<m2::PointD> m_otherWaysPosition;
  struct PlacedOtherWayLabel
  {
    size_t m_way = 0;
    m2::PointD m_center;  // mercator
    m2::PointD m_sizePx;
  };
  std::vector<PlacedOtherWayLabel> m_otherWayLabels;
  Outing m_outing;
  FollowedWay m_followedWay;
  PlacesAhead m_placesAhead;
  double m_fontScale = 1;
  cpu_render::SymbolAtlas m_symbols;
  std::unique_ptr<terrain::TerrainProvider> m_terrain;
  bool m_terrainVisible = false;
  bool m_hikingTrails = false;
  bool m_cyclingTrails = false;

  // LRU: the most recently rendered tile goes to the front.
  std::list<cpu_render::TileKey> m_overlayOrder;
  std::map<cpu_render::TileKey, std::vector<cpu_render::Overlay>> m_overlays;
};
}  // namespace wearable
