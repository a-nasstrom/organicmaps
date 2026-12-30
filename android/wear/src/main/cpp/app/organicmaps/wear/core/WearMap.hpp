#pragma once

#include "wearable/guidance.hpp"
#include "wearable/look.hpp"
#include "wearable/place_search.hpp"
#include "wearable/wearable_framework.hpp"

#include "cpu_render/display_list.hpp"
#include "cpu_render/overlay_placer.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace wear
{
// What a frame shows: the screen in pixels, its center and zoom, the direction at its top.
struct View
{
  double m_lat = 0;
  double m_lon = 0;
  double m_zoom = 15;
  uint32_t m_widthPx = 0;
  uint32_t m_heightPx = 0;
  double m_headingDegrees = 0;
  // Pixels right of and below the middle of the screen where the center is drawn, as while navigating.
  m2::PointF m_centerOffsetPx{0, 0};
  // The map leaned back (wearable::Tilt).
  double m_tiltDegrees = 0;
  // The frame composed for the screen is this much bigger on each side.
  uint32_t m_marginPx = 0;
};

// The watch map of the Wear OS app over wearable::WearableFramework, as MWMWatchMap is on watchOS: the core
// gives tiles as display lists and places the labels of a frame; the app rasterizes them with Canvas. Data
// goes to Kotlin as little-endian byte buffers (see WearMapNative.kt). Not thread safe: one render thread.
class WearMap
{
public:
  explicit WearMap(float visualScale, std::string const & language);

  size_t RegisterMaps(std::string const & dir);
  // A map downloaded while the app runs, or one to delete; the regions follow.
  bool RegisterMap(std::string const & path);
  bool DeregisterMap(std::string const & path);
  // Bounds of the registered country maps as minLat, minLon, maxLat, maxLon; empty when there are none.
  std::vector<double> GetCountryMapsBounds() const;
  uint32_t GetTileSizePx() const { return m_framework.GetTileSizePx(); }
  std::string GetSymbolsPng() const;

  // The frame for the screen: its width, height and the offset of the center from its middle.
  static std::vector<float> GetFrame(View const & view);
  // Whether its points, two numbers each, are where its tiles are, this far from their edge.
  static bool IsSeen(View const & view, std::vector<float> const & px, float sparePx);
  // The tile space and the tiles of a frame: anchor x, y, heading in radians, square width, height, then
  // x, y, zoom, minX, minY, maxX, maxY of every tile.
  std::vector<float> GetVisibleTiles(View const & view) const;
  // What to render for the view the map goes to (wearable::GetTilePlan), `rendered` are x, y, zoom of every tile there
  // is: how many the screen waits for, how many to render, then x, y, zoom of these and of those to keep.
  std::vector<int32_t> GetTilePlan(View const & end, wearable::TileStep step,
                                   std::vector<int32_t> const & rendered) const;
  // A tile's geometry, see WriteDisplayList.
  std::vector<uint8_t> RenderTile(int x, int y, int zoom);
  // Icons and labels of the frame. While the map only moves, the last ones move with it for a short time
  // before they are placed again, as on watchOS. The first byte tells whether they were moved.
  std::vector<uint8_t> PlaceOverlays(View const & view, cpu_render::TextMeasurer const & measurer);

  // Text sizes measured by the app, kept between frames.
  std::map<std::pair<std::string, float>, m2::PointF> & GetTextSizes() { return m_textSizes; }

  // As MWMWatchMap's settings: each changes what tiles show, so the app renders its tiles again. Returns whether the
  // style changed: its symbols then differ too (the light and the dark ones).
  bool SetStyle(bool outdoors, wearable::View view);
  // The look of an outing and the user on it (wearable::Outing). Returns whether the labels must be placed again: the
  // tiles stay.
  bool SetOuting(wearable::Outing const & outing);
  void SetTrails(bool hiking, bool cycling);
  void SetTerrainVisible(bool visible);
  size_t RegisterTerrain(std::string const & dir);
  // Terrain blocks to delete, by id like "N45E012": forgotten first, so that their files can go.
  void DeregisterTerrain(std::vector<std::string> const & ids);
  // Data versions of the maps on the watch, the world maps included: per map its id and version.
  std::vector<uint8_t> GetMapVersions() const;
  // Maps whose files could not be read, by id: the list offers to download them again.
  std::vector<std::string> GetBrokenMaps() const { return m_framework.GetBrokenMaps(); }
  void SetLargeFont(bool large);
  // Tiles drawn again for a change outside the map, as other units of the contour lines.
  void InvalidateTiles();

  // The marks on the map: the places saved on the watch, the selection's halo (wearable::UserLayer).
  void SetMarks(std::vector<wearable::UserMark> && marks);
  // Lines over the map, as a trail selected on the phone.
  void SetHighlight(std::vector<std::vector<m2::PointD>> && lines, uint32_t argb);
  // The tracks of the lists shown, under the highlight.
  void SetTracks(std::vector<wearable::UserLine> && tracks);
  void SetNamePlacement(wearable::UserLayer::NamePlacement placement);
  // The marks, lines and areas of the frame, see WriteUserFrame; drawn under the labels.
  std::vector<uint8_t> GetUserFrame(View const & view) const;

  // The named icon or label of the last placed labels nearest to a point of their frame, within the radius, as
  // MWMWatchMap.placeAtPoint: found, name, latitude, longitude, distance in pixels, whether it is a map object.
  // The object is kept for GetPickedInfo.
  std::vector<uint8_t> PlaceAt(float x, float y, float radiusPx, float iconRadiusPx);
  // What the mark in the middle of the map is drawn to while a point is chosen (wearable::WearableFramework::Pick),
  // over this point of the map at this zoom: kind, name, latitude, longitude, the plate's second line, whether it is a
  // map object, kept for GetPickedInfo. Once the mark is on what was told last, that stays. `stops`: those of the
  // route that may be taken out.
  std::vector<uint8_t> Pick(double lat, double lon, double zoom, std::optional<ms::LatLon> const & position,
                            std::vector<wearable::PickStop> const & stops = {},
                            std::optional<wearable::PointDirection::Target> const & direction = {});
  // Another choice begins: what was told last is forgotten.
  void ResetPick() { m_pick = {}; }
  // The mark's parts, one over another (wearable::GetPickMark): their count, then of each the color, the width, the
  // points' count and the points.
  static std::vector<uint8_t> GetPickMark(wearable::View view, bool hasTarget);
  // The marks of the direction to a point on the map of this view (WearableFramework::GetDirectionMarks): whether it is
  // shown (1 or 0), x and y of the target's mark, of the edge's and of the distance, then the edge mark's angle. The
  // position is none while not known, and so is the frame of the way's name.
  std::vector<double> GetDirectionMarks(View const & view, ms::LatLon const & target,
                                        std::optional<ms::LatLon> const & position,
                                        wearable::screen::Screen const & screen, double panelWidth,
                                        m2::PointD const & textSize,
                                        std::optional<m2::RectD> const & wayName = {}) const;
  // The parts of the mark at the edge or on the target, as those of GetPickMark.
  static std::vector<uint8_t> GetDirectionMark(wearable::View view, bool isEdge);
  // What the phone's place page tells about the picked object, see WritePlaceInfo; empty when none.
  std::vector<uint8_t> GetPickedInfo(std::string const & language);
  // A found place's object, for GetPickedInfo.
  void SetPicked(FeatureID const & id) { m_picked = id; }

  // The phone's search over the maps on the watch (wearable::PlaceSearch), made on the first use and told when the
  // maps change.
  wearable::PlaceSearch & GetSearch();
  // For the router, which reads the maps on its own thread.
  DataSource & GetDataSource() { return m_framework.GetDataSource(); }

  // The planned route with its breaks (Guidance::GetBreaks), a trail's or a track's name and its segments over the
  // ground (wearable::GetGroundSegments); empty clears it.
  void SetRoute(std::vector<m2::PointD> && points, std::vector<wearable::RouteBreak> const & breaks = {},
                std::string const & name = {}, std::vector<uint32_t> const & ground = {});
  // The legs of a route by points (wearable::RouteDraft::GetLines); empty clears them.
  void SetDraft(std::vector<wearable::DraftLine> && lines)
  {
    m_framework.GetUserLayer().SetDraft(std::move(lines));
    m_needsPlacement = true;
  }
  // The approach to its start; empty clears it.
  void SetApproach(std::vector<m2::PointD> && points);
  // Under the route, each with its label: as WearRouter::GetOtherWays writes them; empty clears them.
  void SetOtherWays(std::vector<uint8_t> && ways, std::vector<std::string> && labels);
  // What their labels keep clear of; told each time it changes while there are other ways.
  void SetOtherWaysScreen(wearable::screen::Screen screen)
  {
    m_framework.SetOtherWaysScreen(std::move(screen));
    m_needsPlacement = true;
  }
  // The one a tap at a point of the last frame means, by its label or its line; -1 for none.
  int GetOtherWayAt(float x, float y, float radiusPx) const;
  // The marks dropped on the outing, in their order; empty clears them.
  void SetOutingMarks(std::vector<m2::PointD> && marks);
  // Meters above the sea from the terrain files, NaN where there are none.
  double GetElevation(double lat, double lon) const;

  // The downloadable map that covers the point when it is not on the watch, as the phone offers the country seen:
  // found, id, localized name, size in bytes.
  std::vector<uint8_t> GetMissingMapAt(double lat, double lon);

private:
  void UpdateUserLayer();
  static wearable::Viewport MakeViewport(View const & view);
  static wearable::Frame MakeFrame(View const & view);
  // The regions of the country maps on the watch, drawn zoomed out and outlined at every zoom (W1.5).
  void UpdateRegions();

  wearable::WearableFramework m_framework;
  std::map<std::pair<std::string, float>, m2::PointF> m_textSizes;

  cpu_render::PlacedOverlays m_placed;
  wearable::Frame m_placedFrame;
  double m_placedTime = 0;
  bool m_needsPlacement = true;
  std::vector<wearable::UserLine> m_highlight;
  std::vector<wearable::UserLine> m_tracks;
  std::vector<wearable::UserMark> m_marks;
  // The labels were moved with the map instead of placed for it: place them when it stops.
  bool m_hasMovedLabels = false;
  FeatureID m_picked;
  wearable::PickedPoint m_pick;
  std::unique_ptr<wearable::PlaceSearch> m_search;
};
}  // namespace wear
