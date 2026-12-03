#pragma once

#include "cpu_render/canvas.hpp"
#include "cpu_render/display_list.hpp"

#include "indexer/map_style.hpp"

#include "geometry/latlon.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Application facade for watches: the API that watch bridges (ObjC++ on watchOS, JNI on Wear OS)
// call. Much lighter than map::Framework and has no drape dependency. See docs/WEARABLES.md.
namespace wearable
{
// Web-Mercator XYZ tile.
struct TileId
{
  int m_x = 0;
  int m_y = 0;
  uint8_t m_zoom = 0;

  friend bool operator==(TileId const &, TileId const &) = default;
};

struct Viewport
{
  ms::LatLon m_center;
  double m_zoom = 15.0;  // Fractional zoom; tiles are rendered at the integer part.
  uint32_t m_widthPx = 0;
  uint32_t m_heightPx = 0;
};

class WearableFramework
{
public:
  struct Params
  {
    std::string m_resourcesDir;  // Read-only: classificator, drules, symbols, fonts.
    std::string m_writableDir;   // .mwm files and caches.
    double m_visualScale = 2.0;
    uint32_t m_tileSizePx = 256;
    MapStyle m_style = MapStyleDefaultLight;
    size_t m_tileCacheBytes = 8 * 1024 * 1024;
  };

  explicit WearableFramework(Params const & params);
  ~WearableFramework();

  // Registers all .mwm files found in the writable directory.
  void RegisterLocalMaps();
  bool HasMapAt(ms::LatLon const & point) const;

  void SetStyle(MapStyle style);

  // Tiles covering the viewport, nearest to the center first.
  std::vector<TileId> GetVisibleTiles(Viewport const & viewport) const;

  // Thread-safe; call off the main thread. The measurer must outlive the call.
  cpu_render::DisplayList RenderTile(TileId const & tile, cpu_render::TextMeasurer const & measurer);

  // Position of a point on the screen, for my-position and route overlays drawn by the platform.
  m2::PointD ToScreen(Viewport const & viewport, ms::LatLon const & point) const;

private:
  class Impl;
  std::unique_ptr<Impl> m_impl;
};
}  // namespace wearable
