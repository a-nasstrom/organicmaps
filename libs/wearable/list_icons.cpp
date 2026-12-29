#include "wearable/list_icons.hpp"

#include "cpu_render/overlay_placer.hpp"

#include "platform/platform.hpp"

#include "coding/reader.hpp"

#include "base/assert.hpp"

#include <unordered_map>

namespace wearable
{
namespace
{
// Of an icon in an atlas, transparent (skin_generator).
float constexpr kAtlasPaddingPx = 2;

// data/styles/map_icons/colors.csv.
struct GroupColors
{
  IconColors::Color m_circle;
  IconColors::Color m_neon;
  IconColors::Color m_roadster;
};

IconColors::Color constexpr kNeonSurface = 0xFF07132F;
IconColors::Color constexpr kRoadsterSurface = 0xFF210A07;

GroupColors GetGroupColors(IconGroup group)
{
  switch (group)
  {
  case IconGroup::Water: return {0xFF0B9CC0, 0xFF45D0F5, 0xFF62C6DE};
  case IconGroup::Nature: return {0xFF2F8F4E, 0xFF5BDB8C, 0xFF7CC98A};
  case IconGroup::Stay: return {0xFF7B52C7, 0xFFB99AFF, 0xFFC3A0EA};
  case IconGroup::Food: return {0xFFDB7C1F, 0xFFFFB454, 0xFFFFB454};
  case IconGroup::Move: return {0xFF2B6BD1, 0xFF7FB0FF, 0xFF8FB2F0};
  case IconGroup::Sight: return {0xFF9A6237, 0xFFE3B184, 0xFFE6B48C};
  case IconGroup::Service: return {0xFF5C6F86, 0xFFB4C6DE, 0xFFC9C2C0};
  case IconGroup::Medicine: return {0xFFD13A3A, 0xFFFF7A7A, 0xFFFF8078};
  case IconGroup::Count: break;
  }
  UNREACHABLE();
}

std::string ReadGlyphsFile(std::string const & name)
{
  std::string content;
  ReaderPtr<Reader>(GetPlatform().GetReader("symbols_watch/lists/" + name)).ReadAsString(content);
  return content;
}
}  // namespace

std::string DebugPrint(IconGroup group)
{
  switch (group)
  {
  case IconGroup::Water: return "Water";
  case IconGroup::Nature: return "Nature";
  case IconGroup::Stay: return "Stay";
  case IconGroup::Food: return "Food";
  case IconGroup::Move: return "Move";
  case IconGroup::Sight: return "Sight";
  case IconGroup::Service: return "Service";
  case IconGroup::Medicine: return "Medicine";
  case IconGroup::Count: return "Count";
  }
  return "Unknown";
}

std::optional<ListIcon> GetListIcon(AheadKind kind)
{
  switch (kind)
  {
  case AheadKind::Water: return ListIcon{"drinking-water", IconGroup::Water};
  case AheadKind::Toilets: return ListIcon{"toilets", IconGroup::Service};
  case AheadKind::Shelter: return ListIcon{"shelter", IconGroup::Stay};
  case AheadKind::Hut: return ListIcon{"alpine_hut", IconGroup::Stay};
  case AheadKind::Viewpoint: return ListIcon{"viewpoint", IconGroup::Nature};
  case AheadKind::Peak: return ListIcon{"peak", IconGroup::Nature};
  case AheadKind::Mark:
  case AheadKind::Stop:
  case AheadKind::Finish: return {};
  case AheadKind::Count: break;
  }
  UNREACHABLE();
}

std::optional<ListIcon> GetListIcon(std::string const & categoryKey)
{
  static std::unordered_map<std::string, ListIcon> const icons = {
      {"category_atm", {"atm", IconGroup::Service}},
      {"category_bank", {"bank", IconGroup::Service}},
      {"category_bicycle", {"shop-bicycle", IconGroup::Service}},
      {"category_children", {"playground", IconGroup::Nature}},
      {"category_eat", {"restaurant", IconGroup::Food}},
      {"category_entertainment", {"theatre", IconGroup::Sight}},
      {"category_food", {"supermarket", IconGroup::Food}},
      {"category_fuel", {"fuel", IconGroup::Move}},
      {"category_hospital", {"hospital", IconGroup::Medicine}},
      {"category_hotel", {"hotel", IconGroup::Stay}},
      {"category_nightlife", {"bar", IconGroup::Food}},
      {"category_parking", {"parking", IconGroup::Move}},
      {"category_pharmacy", {"pharmacy", IconGroup::Medicine}},
      {"category_police", {"police", IconGroup::Service}},
      {"category_post", {"postbox", IconGroup::Service}},
      {"category_recycling", {"recycling", IconGroup::Service}},
      {"category_rv", {"caravan_site", IconGroup::Stay}},
      {"category_secondhand", {"second_hand_shop", IconGroup::Service}},
      {"category_shelter", {"shelter", IconGroup::Stay}},
      {"category_shopping", {"shop", IconGroup::Service}},
      {"category_toilet", {"toilets", IconGroup::Service}},
      {"category_tourism", {"remains", IconGroup::Sight}},
      {"category_transport", {"bus", IconGroup::Move}},
      {"category_water", {"drinking-water", IconGroup::Water}},
      {"category_wifi", {"wifi", IconGroup::Service}},
  };
  auto const it = icons.find(categoryKey);
  return it == icons.end() ? std::nullopt : std::optional(it->second);
}

IconColors GetIconColors(View view, IconGroup group)
{
  auto const colors = GetGroupColors(group);
  switch (view)
  {
  case View::Light:
  case View::Dark: return {colors.m_circle, 0xD9FFFFFF, 0xFFFFFFFF, colors.m_roadster};
  case View::NeonBlue: return {kNeonSurface, colors.m_neon, colors.m_neon, colors.m_neon};
  case View::Roadster: return {kRoadsterSurface, colors.m_roadster, colors.m_roadster, colors.m_roadster};
  case View::Count: break;
  }
  UNREACHABLE();
}

double GetIconRimWidth(View view)
{
  return view == View::NeonBlue || view == View::Roadster ? 0.055 : 0.035;
}

std::string ReadListGlyphsPng()
{
  return ReadGlyphsFile("symbols.png");
}

m2::RectF GetListGlyphRect(ListIcon const & icon)
{
  static auto const atlas = []
  {
    cpu_render::SymbolAtlas glyphs;
    CHECK(glyphs.Load(ReadGlyphsFile("symbols.xml")), ());
    return glyphs;
  }();
  auto const * rect = atlas.Find(icon.m_name);
  CHECK(rect, ("No glyph of", icon.m_name));
  auto glyph = *rect;
  glyph.Inflate(-kAtlasPaddingPx, -kAtlasPaddingPx);
  return glyph;
}
}  // namespace wearable
