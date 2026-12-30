#include "wearable/look.hpp"

#include "wearable/daylight.hpp"

#include "base/assert.hpp"

#include <bit>

namespace wearable
{
namespace
{
// The interface is dark over the light map too: Dark has the same colors but the position's and another way's.
Look constexpr kLight = {
    .m_panel = 0xFF000000,
    .m_panelEdge = 0x66FFFFFF,
    .m_cardSurface = 0x1FFFFFFF,
    .m_primaryText = 0xFFFFFFFF,
    .m_secondaryText = 0xB3FFFFFF,
    .m_accent = 0xFFFF9F0A,
    .m_action = 0xFF0A84FF,
    .m_good = 0xFF30D158,
    .m_danger = 0xFFFF453A,
    .m_pause = 0xFFFFD60A,
    .m_heart = 0xFFFF453A,
    .m_fillText = 0xFF000000,
    .m_turnArrow = 0xFF2F7CF6,
    .m_turnSurface = 0xFF1F733D,
    .m_noticeText = 0xFFFFFFFF,
    .m_noticeSurface = 0xFF202124,
    .m_goodSurface = 0xFF248A3D,
    .m_warningSurface = 0xFFD97800,
    .m_dangerSurface = 0xFFD6332B,
    .m_waterSurface = 0xFF0B9CC0,
    .m_capsule = 0xFFFFFFFF,
    .m_capsuleText = 0xFF202020,
    .m_badge = 0xFFFF9F0A,
    .m_badgeSymbol = 0xFF000000,
    .m_route = 0xFF2F7CF6,
    .m_routeOutline = 0xFFFFFFFF,
    .m_approach = 0xFF34C759,
    .m_chevron = 0xE6FFFFFF,
    .m_stop = 0xFFFF9800,
    .m_start = 0xFF1E96F0,
    .m_stopLetter = 0xFFFFFFFF,
    .m_position = 0xFF2F7CF6,
    .m_positionRim = 0xFFFFFFFF,
    .m_progressDone = 0xFF6FA8FF,
    .m_otherWay = 0xFF9CC3FF,
    .m_otherWayOutline = 0xFFFFFFFF,
};

Look constexpr kDark = []
{
  auto look = kLight;
  look.m_position = 0xFFFFFFFF;
  look.m_positionRim = 0xFF000000;
  // Calmer than the route on a dark map.
  look.m_otherWay = 0xFF8FA6C8;
  look.m_otherWayOutline = 0xFF0E1420;
  return look;
}();

// PopkaStudio's Neon Blue (docs/wearables_research/neon_side.md): the panel, the texts, the route with its glow and
// the warm accent are its own; the rest is ours, of its roads' and buildings' blues.
Look constexpr kNeonBlue = {
    .m_panel = 0xFF010611,
    .m_panelEdge = 0xFF62C2FF,
    .m_cardSurface = 0xFF0F2249,
    .m_primaryText = 0xFFEAF6FF,
    .m_secondaryText = 0xFF7FA6D6,
    .m_accent = 0xFFFFB020,
    .m_action = 0xFF4CB0FF,
    .m_good = 0xFFA6FF3D,
    .m_danger = 0xFFFF6B5E,
    .m_pause = 0xFFFFE14D,
    .m_heart = 0xFFFF6B7A,
    .m_fillText = 0xFF010611,
    .m_turnArrow = 0xFFA6FF3D,
    .m_turnSurface = 0xFF0F2249,
    .m_noticeText = 0xFFEAF6FF,
    .m_noticeSurface = 0xFF0A1838,
    .m_goodSurface = 0xFF1B6B2E,
    .m_warningSurface = 0xFF8A5200,
    .m_dangerSurface = 0xFFB3261E,
    .m_waterSurface = 0xFF0894B6,
    .m_capsule = 0xFF62C2FF,
    .m_capsuleText = 0xFF01040C,
    .m_badge = 0xFF62C2FF,
    .m_badgeSymbol = 0xFF01040C,
    .m_route = 0xFFA6FF3D,
    .m_routeOutline = 0x6696FF3C,
    .m_approach = 0xFFFFB020,
    .m_chevron = 0xE6010611,
    .m_stop = 0xFFA6FF3D,
    .m_start = 0xFFA6FF3D,
    .m_stopLetter = 0xE6010611,
    .m_position = 0xFFFFFFFF,
    .m_positionRim = 0xFF010611,
    .m_progressDone = 0xFFA6FF3D,
    .m_otherWay = 0xFF7E9C6A,
    .m_otherWayOutline = 0xFF010611,
};

// PopkaStudio's Roadster: the route with its red outline, the black and the reds are its own. The study has no panel
// for it, so the texts and the notices are ours, of the same reds and the pale of the route.
Look constexpr kRoadster = {
    .m_panel = 0xFF040000,
    .m_panelEdge = 0xFFD62A20,
    .m_cardSurface = 0xFF340807,
    .m_primaryText = 0xFFFFE2DA,
    .m_secondaryText = 0xFFE0907F,
    .m_accent = 0xFFFFB020,
    .m_action = 0xFFFF8A73,
    .m_good = 0xFFFFD0A6,
    .m_danger = 0xFFFF5A48,
    .m_pause = 0xFFFFD060,
    .m_heart = 0xFFFF6B5A,
    .m_fillText = 0xFF160303,
    .m_turnArrow = 0xFFFFE2DA,
    .m_turnSurface = 0xFF5A0F0B,
    .m_noticeText = 0xFFFFE2DA,
    .m_noticeSurface = 0xFF340807,
    .m_goodSurface = 0xFF4A2A12,
    .m_warningSurface = 0xFF7A4300,
    .m_dangerSurface = 0xFFA01C15,
    .m_waterSurface = 0xFF038CAC,
    .m_capsule = 0xFFFFE2DA,
    .m_capsuleText = 0xFF160303,
    .m_badge = 0xFFFF3A28,
    .m_badgeSymbol = 0xFFFFE2DA,
    .m_route = 0xFFFFE2DA,
    .m_routeOutline = 0xFFFF3A28,
    .m_approach = 0xFFFFB020,
    .m_chevron = 0xE67C1510,
    .m_stop = 0xFFFFE2DA,
    .m_start = 0xFFFFE2DA,
    .m_stopLetter = 0xE67C1510,
    .m_position = 0xFFFFFFFF,
    .m_positionRim = 0xFF160303,
    .m_progressDone = 0xFFFFE2DA,
    .m_otherWay = 0xFFB08A84,
    .m_otherWayOutline = 0xFF160303,
};
}  // namespace

std::string DebugPrint(View view)
{
  switch (view)
  {
  case View::Light: return "Light";
  case View::Dark: return "Dark";
  case View::NeonBlue: return "NeonBlue";
  case View::Roadster: return "Roadster";
  case View::Count: return "Count";
  }
  return "Unknown";
}

CurrentView GetCurrentView(Appearance appearance, std::optional<ms::LatLon> const & place, time_t now)
{
  switch (appearance)
  {
  case Appearance::Auto: break;
  case Appearance::Light: return {View::Light, {}};
  case Appearance::Dark: return {View::Dark, {}};
  case Appearance::NeonBlue: return {View::NeonBlue, {}};
  case Appearance::Roadster: return {View::Roadster, {}};
  }
  if (!place)
    return {};
  return {daylight::IsNight(now, place->m_lat, place->m_lon) ? View::Dark : View::Light,
          daylight::GetNextNightCheck(now, place->m_lat, place->m_lon)};
}

MapStyle GetMapStyle(View view, bool outdoors)
{
  switch (view)
  {
  case View::Light: return outdoors ? MapStyleOutdoorsWatchLight : MapStyleDefaultLight;
  case View::Dark: return outdoors ? MapStyleOutdoorsWatchDark : MapStyleDefaultDark;
  case View::NeonBlue: return MapStyleOutdoorsNeonBlue;
  case View::Roadster: return MapStyleOutdoorsRoadster;
  case View::Count: break;
  }
  UNREACHABLE();
}

bool HasPlainMarks(View view)
{
  return view == View::NeonBlue || view == View::Roadster;
}

bool HasDotBadges(View view)
{
  return view == View::Roadster;
}

View GetView(MapStyle style)
{
  switch (style)
  {
  case MapStyleOutdoorsNeonBlue: return View::NeonBlue;
  case MapStyleOutdoorsRoadster: return View::Roadster;
  default: return MapStyleIsDark(style) ? View::Dark : View::Light;
  }
}

std::string GetSymbolsFolder(View view)
{
  switch (view)
  {
  case View::Light: return "light";
  case View::Dark: return "dark";
  case View::NeonBlue: return "neon";
  case View::Roadster: return "roadster";
  case View::Count: break;
  }
  UNREACHABLE();
}

Look const & GetLook(View view)
{
  switch (view)
  {
  case View::Light: return kLight;
  case View::Dark: return kDark;
  case View::NeonBlue: return kNeonBlue;
  case View::Roadster: return kRoadster;
  case View::Count: break;
  }
  UNREACHABLE();
}

std::array<Look::Color, kLookColorsCount> GetColors(Look const & look)
{
  return std::bit_cast<std::array<Look::Color, kLookColorsCount>>(look);
}
}  // namespace wearable
