#pragma once

#include "indexer/feature_decl.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace cpu_render
{
// 0xAARRGGBB, alpha 255 is opaque.
using ColorArgb = uint32_t;

enum class LineCap : uint8_t
{
  Butt,
  Round,
  Square,
};

enum class LineJoin : uint8_t
{
  Miter,
  Round,
  Bevel,
};

struct LineStyle
{
  ColorArgb m_color = 0;
  float m_width = 1;
  // On/off lengths in pixels, empty for a solid line.
  std::vector<float> m_dashes;
  // How far into the dashes the line starts.
  float m_dashPhase = 0;
  LineCap m_cap = LineCap::Round;
  LineJoin m_join = LineJoin::Round;
};

struct AreaPrimitive
{
  // Triangle list (size is a multiple of 3). All triangles of one area are filled as one nonzero-winding
  // path so that anti-aliasing shows no seams between them.
  std::vector<m2::PointF> m_triangles;
  ColorArgb m_fillColor = 0;
  // Outline as independent segments (pairs of points); empty when the area has no outline.
  std::vector<m2::PointF> m_outlineSegments;
  LineStyle m_outline;
};

struct LinePrimitive
{
  std::vector<m2::PointF> m_points;
  LineStyle m_style;
};

// Opaque lines drawn over each other by themselves, then all together over the map with one opacity: no darker spots
// where they meet.
struct LineLayerPrimitive
{
  float m_opacity = 1;
  // All that the lines cover of the tile.
  m2::RectF m_rect;
  std::vector<LinePrimitive> m_lines;
};

// An image over the whole tile, like the hill shading: premultiplied RGBA rows from the top, scaled to the
// tile size when drawn.
struct ShadePrimitive
{
  uint32_t m_width = 0;
  uint32_t m_height = 0;
  std::vector<uint8_t> m_rgba;
};

using GeometryPrimitive = std::variant<AreaPrimitive, LinePrimitive, LineLayerPrimitive, ShadePrimitive>;

struct TextStyle
{
  float m_fontSize = 0;  // pixels
  ColorArgb m_color = 0;
  ColorArgb m_haloColor = 0;  // alpha 0 means no halo
};

// What a label or an icon is of: by it an outing chooses what stays on the map and how it looks
// (wearable::GetLabelForm).
enum class OverlayKind : uint8_t
{
  Other,
  // The name along a road or a path.
  Way,
  ContourHeight,
  Place,
  Peak,
  // A mountain pass or a saddle.
  Pass,
  Water,
  Shelter,
  Toilets,
  HouseNumber,
  // Of the user, not of the map: a place kept, a mark dropped on the outing, a point of the route.
  SavedPlace,
  Mark,
  RoutePoint,
  Count
};

std::string DebugPrint(OverlayKind kind);

enum class OverlayForm : uint8_t
{
  // The icon, the text with its halo, or both.
  Plain,
  // The text alone in a rounded pill.
  Capsule,
  // The icon without its text, or a mark's circle, drawn by the platform.
  Badge,
};

std::string DebugPrint(OverlayForm form);

// A label or icon candidate. Overlays are not drawn by tiles: they are placed per frame in screen space
// (see OverlayPlacer), so labels stay upright, are not cut at tile edges and do not overlap.
struct Overlay
{
  OverlayKind m_kind = OverlayKind::Other;
  // A capsule or a badge is filled with m_fillColor; its text or symbol is of m_textStyle's color and size.
  OverlayForm m_form = OverlayForm::Plain;
  ColorArgb m_fillColor = 0;
  // Of a badge: a plain center in place of the symbol.
  bool m_isDot = false;
  m2::PointF m_position;  // tile pixels
  std::string m_symbol;   // name in the symbols atlas, may be empty
  std::string m_text;
  std::string m_auxText;  // optional second line
  // What a capsule tells: the text cut to fit, a peak's with its elevation. The text itself is told on a tap.
  std::string m_capsuleText;
  // Of a peak, in the units set, with the sign of a mountain; empty when not known.
  std::string m_elevation;
  TextStyle m_textStyle;
  TextStyle m_auxTextStyle;
  float m_textOffsetY = 0;  // pixels below the icon center when there is an icon
  // Pixels from the position to the start of the text to the right of it; 0 centers the text.
  float m_textOffsetX = 0;
  // Text along a line segment: m_position is the segment middle, m_angle is its direction in radians
  // (already turned to be readable) and m_pathLength limits the text width.
  bool m_isPathText = false;
  float m_angle = 0;
  float m_pathLength = 0;
  // Of a name along a bend instead, only where no straight one of the same text is near: the line it follows, tile
  // pixels, m_pathLength long; m_position is its middle and m_angle is not known yet.
  std::vector<m2::PointF> m_bend;
  int32_t m_priority = 0;  // higher is placed first
  uint8_t m_rank = 0;
  // The feature of a point overlay, to tell about it on a tap; invalid for the user's marks.
  FeatureID m_featureId;
  // Found under a tap; not the outing's marks, which are no places.
  bool m_isTarget = true;
  // Of a mark drawn apart: nothing is placed, but nothing else comes within this of the position either, in pixels.
  float m_takenRadius = 0;
};

// Everything one tile needs, in tile pixel coordinates (origin top left, y down).
struct DisplayList
{
  uint32_t m_tileSizePx = 0;
  ColorArgb m_backgroundColor = 0;
  // Already in draw order.
  std::vector<GeometryPrimitive> m_geometry;
  std::vector<Overlay> m_overlays;
};
}  // namespace cpu_render
