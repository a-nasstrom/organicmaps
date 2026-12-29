#pragma once

#include "wearable/look.hpp"
#include "wearable/route_ahead.hpp"

#include "cpu_render/display_list.hpp"

#include "geometry/rect2d.hpp"

#include <cstdint>
#include <optional>
#include <string>

// The map's icons in the lists and the notices: the same glyphs in circles of the same colors, drawn by the platforms
// in any size (data/styles/map_icons).
namespace wearable
{
// What a place is for: the color of its circle, "group" in icons.csv.
enum class IconGroup : uint8_t
{
  Water,
  Nature,
  Stay,
  Food,
  Move,
  Sight,
  Service,
  Medicine,
  Count
};

std::string DebugPrint(IconGroup group);

struct ListIcon
{
  // As in icons.csv.
  std::string m_name;
  IconGroup m_group = IconGroup::Count;
};

// None for the user's marks, the stops and the finish: they are no places of the map.
std::optional<ListIcon> GetListIcon(AheadKind kind);
// Of a category of the search (search::DisplayedCategories); none for one not known here.
std::optional<ListIcon> GetListIcon(std::string const & categoryKey);

struct IconColors
{
  using Color = cpu_render::ColorArgb;

  Color m_surface;
  Color m_rim;
  Color m_glyph;
  // Of the glyph and the rim alone on black: the dimmed screen lights few pixels.
  Color m_onBlack;
};

IconColors GetIconColors(View view, IconGroup group);

// Shares of the circle's size.
double constexpr kIconGlyphSize = 0.61;
double GetIconRimWidth(View view);

// The white glyphs of the lists in one picture.
std::string ReadListGlyphsPng();
// Where the icon's glyph is there, pixels.
m2::RectF GetListGlyphRect(ListIcon const & icon);
}  // namespace wearable
