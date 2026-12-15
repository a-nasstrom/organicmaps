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

// An image over the whole tile, like the hill shading: premultiplied RGBA rows from the top, scaled to the
// tile size when drawn.
struct ShadePrimitive
{
  uint32_t m_width = 0;
  uint32_t m_height = 0;
  std::vector<uint8_t> m_rgba;
};

using GeometryPrimitive = std::variant<AreaPrimitive, LinePrimitive, ShadePrimitive>;

struct TextStyle
{
  float m_fontSize = 0;  // pixels
  ColorArgb m_color = 0;
  ColorArgb m_haloColor = 0;  // alpha 0 means no halo
};

// A label or icon candidate. Overlays are not drawn by tiles: they are placed per frame in screen space
// (see OverlayPlacer), so labels stay upright, are not cut at tile edges and do not overlap.
struct Overlay
{
  m2::PointF m_position;  // tile pixels
  std::string m_symbol;   // name in the symbols atlas, may be empty
  std::string m_text;
  std::string m_auxText;  // optional second line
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
  int32_t m_priority = 0;  // higher is placed first
  uint8_t m_rank = 0;
  // The feature of a point overlay, to tell about it on a tap; invalid for the user's marks.
  FeatureID m_featureId;
  // Found under a tap; not the letters of the route's points, which are no places.
  bool m_isTarget = true;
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
