#pragma once

#include "cpu_render/display_list.hpp"
#include "cpu_render/overlay_placer.hpp"

#include "wearable/user_layer.hpp"

#include <CoreGraphics/CoreGraphics.h>

#include <map>
#include <string>
#include <utility>

// CoreGraphics + CoreText backend of cpu_render for watchOS. All drawing contexts here are flipped:
// origin top left, y down, as in cpu_render.
namespace watch
{
// Rasterizes the geometry of a tile into an opaque image of list.m_tileSizePx pixels.
CGImageRef CreateTileImage(cpu_render::DisplayList const & list) CF_RETURNS_RETAINED;

// Creates an opaque bitmap context of the given size, flipped to cpu_render coordinates.
CGContextRef CreateFlippedContext(size_t widthPx, size_t heightPx) CF_RETURNS_RETAINED;

void SetFillColor(CGContextRef context, cpu_render::ColorArgb color);

class CoreTextMeasurer : public cpu_render::TextMeasurer
{
public:
  m2::PointF Measure(std::string const & text, float fontSize) const override;

private:
  mutable std::map<std::pair<std::string, float>, m2::PointF> m_cache;
};

// Icons cut out of the symbols atlas image.
class SymbolImages
{
public:
  SymbolImages(CGImageRef atlas, cpu_render::SymbolAtlas const & rects);
  ~SymbolImages();
  SymbolImages(SymbolImages const &) = delete;
  SymbolImages & operator=(SymbolImages const &) = delete;

  CGImageRef Get(std::string const & name);

private:
  CGImageRef m_atlas;
  cpu_render::SymbolAtlas const & m_rects;
  std::map<std::string, CGImageRef> m_images;
};

void DrawOverlays(CGContextRef context, cpu_render::PlacedOverlays const & overlays, SymbolImages & symbols);

// Tracks, the route and the marks; their labels are drawn with the overlays.
void DrawUserFrame(CGContextRef context, wearable::UserFrame const & frame);
}  // namespace watch
