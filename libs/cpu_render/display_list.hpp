#pragma once

#include "geometry/point2d.hpp"

#include <cstdint>
#include <string>
#include <vector>

// Output of the CPU renderer and the contract with every platform backend (see docs/WEARABLES.md).
// Plain data only: no platform types, no virtual calls, so it can be replayed by a C++ Canvas or
// flattened into a buffer for JNI.
namespace cpu_render
{
// 0xAARRGGBB, already resolved from the drules palette for the active style variant.
using ColorArgb = uint32_t;

enum class LineCap : uint8_t
{
  Butt,
  Round,
  Square
};

enum class LineJoin : uint8_t
{
  Miter,
  Round,
  Bevel
};

struct LineStyle
{
  ColorArgb m_color = 0;
  float m_width = 1.0f;  // In tile pixels, visual scale applied.
  std::vector<float> m_dashes;
  LineCap m_cap = LineCap::Butt;
  LineJoin m_join = LineJoin::Round;
};

// Coordinates of all primitives are in tile pixels, origin at the top-left corner of the tile.
// Primitives may extend outside the tile; the backend clips.

// Areas are stored in .mwm as triangles. The backend fills all triangles of one area as a single
// path with nonzero winding, so anti-aliasing does not show seams between triangles.
struct AreaPrimitive
{
  std::vector<m2::PointF> m_triangles;  // Size is a multiple of 3.
  ColorArgb m_fillColor = 0;
  std::string m_pattern;  // Empty for solid fill, otherwise a pattern name from drules.
  bool m_hasOutline = false;
  LineStyle m_outline;
};

struct LinePrimitive
{
  std::vector<m2::PointF> m_points;
  LineStyle m_style;
};

// Icons are referenced by name from data/symbols; the platform loads its own copy of the bitmaps.
struct SymbolPrimitive
{
  m2::PointF m_position;
  std::string m_name;
};

// Labels arrive already placed: collisions are resolved in C++ with sizes from a TextMeasurer.
struct LabelPrimitive
{
  m2::PointF m_position;  // Center of the text box.
  std::string m_text;     // UTF-8.
  float m_fontSize = 12.0f;
  bool m_isBold = false;
  ColorArgb m_color = 0;
  ColorArgb m_haloColor = 0;  // Transparent means no halo.
};

// Draw order: all areas, then lines, then symbols, then labels. Within each vector the order is the
// drules depth order, so a backend just iterates.
struct DisplayList
{
  uint32_t m_tileSizePx = 0;
  ColorArgb m_backgroundColor = 0;
  std::vector<AreaPrimitive> m_areas;
  std::vector<LinePrimitive> m_lines;
  std::vector<SymbolPrimitive> m_symbols;
  std::vector<LabelPrimitive> m_labels;
};
}  // namespace cpu_render
