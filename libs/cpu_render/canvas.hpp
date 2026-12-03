#pragma once

#include "cpu_render/display_list.hpp"

#include "geometry/point2d.hpp"

#include <string>

namespace cpu_render
{
// Text measurement is supplied by the platform, because shaping and fonts stay on the platform.
class TextMeasurer
{
public:
  virtual ~TextMeasurer() = default;

  // Size of the text box in tile pixels.
  virtual m2::PointF Measure(std::string const & utf8Text, float fontSize, bool isBold) const = 0;
};

// Backend implemented in C++ or ObjC++ (CoreGraphics on Apple, SVG writer for tests).
// JNI backends consume a flattened DisplayList instead.
class Canvas : public TextMeasurer
{
public:
  virtual void Begin(uint32_t tileSizePx, ColorArgb backgroundColor) = 0;
  virtual void DrawArea(AreaPrimitive const & area) = 0;
  virtual void DrawLine(LinePrimitive const & line) = 0;
  virtual void DrawSymbol(SymbolPrimitive const & symbol) = 0;
  virtual void DrawLabel(LabelPrimitive const & label) = 0;
  virtual void End() = 0;
};

// Draws a display list in its documented order.
inline void Replay(DisplayList const & list, Canvas & canvas)
{
  canvas.Begin(list.m_tileSizePx, list.m_backgroundColor);
  for (auto const & area : list.m_areas)
    canvas.DrawArea(area);
  for (auto const & line : list.m_lines)
    canvas.DrawLine(line);
  for (auto const & symbol : list.m_symbols)
    canvas.DrawSymbol(symbol);
  for (auto const & label : list.m_labels)
    canvas.DrawLabel(label);
  canvas.End();
}
}  // namespace cpu_render
