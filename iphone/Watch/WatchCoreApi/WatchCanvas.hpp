#pragma once

#include "cpu_render/display_list.hpp"
#include "cpu_render/overlay_placer.hpp"

#include "wearable/user_layer.hpp"

#include <CoreGraphics/CoreGraphics.h>

#include <map>
#include <string>
#include <tuple>
#include <utility>

// CoreGraphics + CoreText backend of cpu_render for watchOS. All drawing contexts here are flipped:
// origin top left, y down, as in cpu_render.
namespace watch
{
// Rasterizes the geometry of a tile into an opaque image of list.m_tileSizePx pixels.
CGImageRef CreateTileImage(cpu_render::DisplayList const & list) CF_RETURNS_RETAINED;

// Creates a bitmap context of the given size, flipped to cpu_render coordinates: opaque, or clear at first.
CGContextRef CreateFlippedContext(size_t widthPx, size_t heightPx, bool isOpaque = true) CF_RETURNS_RETAINED;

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

// The texts, the capsules and the user's marks, each drawn once upright into an image of its own: the labels of a frame
// are mostly those of the last one. Used from the render queue only.
class LabelImages
{
public:
  LabelImages() = default;
  ~LabelImages() { Clear(); }
  LabelImages(LabelImages const &) = delete;
  LabelImages & operator=(LabelImages const &) = delete;

  CGImageRef GetText(cpu_render::PlacedText const & text);
  CGImageRef GetCapsule(cpu_render::PlacedCapsule const & capsule);
  // Its center is the image's.
  CGImageRef GetMark(wearable::UserFrame::Mark const & mark);
  void Clear();

private:
  // The text, its size, color and halo; the fill and the edge of a capsule, 0 for a text alone. A mark's shape with its
  // letter, radius and colors. The shape of a name along a bend.
  using Key = std::tuple<std::string, float, cpu_render::ColorArgb, cpu_render::ColorArgb, cpu_render::ColorArgb,
                         cpu_render::ColorArgb, cpu_render::TextBend>;

  // Its middle is the name's center.
  static CGImageRef CreateBent(cpu_render::PlacedText const & text);
  CGImageRef Get(cpu_render::PlacedText const & text, m2::PointF const & capsuleSize, cpu_render::ColorArgb fill,
                 cpu_render::ColorArgb edge);

  std::map<Key, CGImageRef> m_images;
};

// Tracks and the route, which lie on the map; the marks and the labels stand over it.
void DrawUserFrame(CGContextRef context, wearable::UserFrame const & frame);
}  // namespace watch
