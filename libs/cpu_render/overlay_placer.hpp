#pragma once

#include "cpu_render/bent_text.hpp"
#include "cpu_render/display_list.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace cpu_render
{
// Text sizes come from the platform that draws the text (CoreText, Android Paint).
class TextMeasurer
{
public:
  virtual ~TextMeasurer() = default;
  // Width and height of one line of text in pixels.
  virtual m2::PointF Measure(std::string const & text, float fontSize) const = 0;
};

// Icon rects in the symbols atlas (data/symbols_watch/<view>/symbols.xml and symbols.png).
class SymbolAtlas
{
public:
  // Parses symbols.xml. Returns false if no symbols were found.
  bool Load(std::string_view xml);

  m2::RectF const * Find(std::string const & name) const;
  size_t GetSymbolsCount() const { return m_symbols.size(); }

private:
  std::unordered_map<std::string, m2::RectF> m_symbols;
};

struct PlacedSymbol
{
  std::string m_name;
  m2::RectF m_rect;  // screen pixels
};

struct PlacedText
{
  std::string m_text;
  TextStyle m_style;
  m2::PointF m_center;  // screen pixels
  float m_angle = 0;    // radians, clockwise on screen
  // Of a name along a bend: its shape and its letters, which move and turn with it. None in a straight text.
  TextBend m_bend = {};
  std::vector<PlacedLetter> m_letters = {};
};

float constexpr kCapsuleEdgeShare = 1 / 14.0f;

struct PlacedCapsule
{
  PlacedText m_text;
  m2::RectF m_rect;  // screen pixels, its ends are half circles
  ColorArgb m_fillColor = 0;
  // Of a line inside its edge, kCapsuleEdgeShare of the text's size wide; 0 without one.
  ColorArgb m_edgeColor = 0;
};

struct PlacedBadge
{
  OverlayKind m_kind = OverlayKind::Other;
  m2::PointF m_center;  // screen pixels
  float m_radius = 0;
  float m_symbolSize = 0;  // pixels, of the symbol's square or across the dot's center
  ColorArgb m_fillColor = 0;
  ColorArgb m_symbolColor = 0;
  // A plain center in place of the symbol.
  bool m_isDot = false;
};

// A capsule of the text around the point.
PlacedCapsule MakeCapsule(TextMeasurer const & measurer, std::string const & text, TextStyle const & style,
                          ColorArgb fillColor, m2::PointF const & center);

// A placed icon or point label, as a tap may select it: what is drawn of it and its point.
struct PlacedTarget
{
  m2::RectF m_rect;     // screen pixels: the icon and the label that were placed
  m2::PointF m_anchor;  // screen pixels: the object's point
  std::string m_name;   // its label, may be empty
  FeatureID m_featureId;
};

struct PlacedOverlays
{
  std::vector<PlacedSymbol> m_symbols;
  std::vector<PlacedText> m_texts;
  std::vector<PlacedCapsule> m_capsules;
  std::vector<PlacedBadge> m_badges;
  // On an outing, the name of the way being followed; none when it has no name. Its place is from the user's position:
  // it is drawn with the position's mark, which moves between the frames.
  std::optional<PlacedCapsule> m_wayName;
  // Of point overlays only, not the labels along lines.
  std::vector<PlacedTarget> m_targets;

  // Moves all but the way's name with the map.
  void Shift(m2::PointF const & d);
  // Each of them but the way's name goes to its new place, upright and in its size.
  void Move(std::function<m2::PointF(m2::PointF const &)> const & toPlace);
};

// Overlays of one tile and the transform of its pixels to the screen: screen = tile * m_scale + m_offset.
struct OverlaySource
{
  std::vector<Overlay> const * m_overlays = nullptr;
  float m_scale = 1;
  m2::PointF m_offset;
};

// Places icons and labels of all visible tiles in screen space, most important first, dropping the ones
// that overlap already placed ones or a taken rect (but the route's points), and the badges nearer to each other than
// a badge's width. Names along bends come after all the others, which they never push out. Icons are drawn at
// m_symbolScale of their atlas size.
class OverlayPlacer
{
public:
  OverlayPlacer(TextMeasurer const & measurer, SymbolAtlas const & atlas, float symbolScale);

  PlacedOverlays Place(std::vector<OverlaySource> const & sources, m2::RectF const & screenRect,
                       std::vector<m2::RectF> const & taken = {}) const;

private:
  TextMeasurer const & m_measurer;
  SymbolAtlas const & m_atlas;
  float m_symbolScale;
};
}  // namespace cpu_render
