#pragma once

#include "cpu_render/display_list.hpp"

#include "indexer/map_style.hpp"

#include "geometry/latlon.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string>

namespace wearable
{
// How the watch apps look: the map's variant, the route, the position and the interface together.
enum class View : uint8_t
{
  Light,
  Dark,
  // Chosen by the user only: the sun chooses between the two above.
  NeonBlue,
  Roadster,
  Count
};

std::string DebugPrint(View view);

// The appearance setting.
enum class Appearance : uint8_t
{
  // Dark while the sun is down.
  Auto,
  Light,
  Dark,
  NeonBlue,
  Roadster,
};

struct CurrentView
{
  View m_view = View::Light;
  // When to ask again, also without a new position; none when nothing changes it by itself.
  std::optional<time_t> m_until;
};

// The view now. `place`: the user's last known position, else the saved middle of the map; without any the automatic
// one is light.
CurrentView GetCurrentView(Appearance appearance, std::optional<ms::LatLon> const & place, time_t now);

// The map's style of a view. The neon views have one map, of the outdoors family, with the outdoors layer or without.
MapStyle GetMapStyle(View view, bool outdoors);
// The view of a map drawn in this style.
View GetView(MapStyle style);
// Of data/symbols_watch, with the view's symbols of the map (data/styles/map_icons).
std::string GetSymbolsFolder(View view);

// The neon views carry almost nothing on the map: the route's points are small marks in its colors and not pictures.
bool HasPlainMarks(View view);
// Roadster's marks are dots with a pale center, without a symbol.
bool HasDotBadges(View view);

// The colors of a view by what they tell, not by the widget they are in: 0xAARRGGBB. A widget may lay a surface over
// the map with its own opacity. The bridges follow the fields by their order: add one there too.
struct Look
{
  using Color = cpu_render::ColorArgb;

  // Under everything told over the map: bars, cards, buttons.
  Color m_panel;
  // The line between the panel and the map.
  Color m_panelEdge;
  // Of a tile or a row on the panel.
  Color m_cardSurface;

  Color m_primaryText;
  Color m_secondaryText;
  // The one warm color that stands out: a number that matters, a wait, a warning in a text.
  Color m_accent;
  // What leads somewhere: To here, the chosen way of travel.
  Color m_action;
  // Done, open, on the watch, go on.
  Color m_good;
  // Stop, delete, closed, failed.
  Color m_danger;
  Color m_pause;
  Color m_heart;
  // A text on a button filled with good or pause.
  Color m_fillText;

  // The next turn's arrow, of the route's color as it leads along it, and what it stands on.
  Color m_turnArrow;
  Color m_turnSurface;
  // What is told for a few seconds or until it is settled; its surface by how grave it is.
  Color m_noticeText;
  Color m_noticeSurface;
  Color m_goodSurface;
  Color m_warningSurface;
  Color m_dangerSurface;
  // Of the notice of drinking water ahead: white is lost on the bright cyan of its symbol.
  Color m_waterSurface;

  // A name on the map while guided: the way's, a place's.
  Color m_capsule;
  Color m_capsuleText;
  // A mark of the outing, as a round symbol on the map.
  Color m_badge;
  Color m_badgeSymbol;

  Color m_route;
  Color m_routeOutline;
  // The way to the route's start.
  Color m_approach;
  // The arrows inside the route's line.
  Color m_chevron;
  // The mark of a stop, wherever it is shown beside its letter: the phone's, on a map with plain marks the route's.
  Color m_stop;
  // As m_stop, of the start put on the map, A.
  Color m_start;
  Color m_stopLetter;
  // The dot and the arrow of the position, and their edge.
  Color m_position;
  Color m_positionRim;
  // The way done along the route, over m_panelEdge: brighter, to be seen on a line this thin.
  Color m_progressDone;
  // Another way beside the route: of its hue, paler, under it.
  Color m_otherWay;
  Color m_otherWayOutline;
};

Look const & GetLook(View view);

size_t constexpr kLookColorsCount = sizeof(Look) / sizeof(Look::Color);
// The look's colors in the order of its fields, for the bridges.
std::array<Look::Color, kLookColorsCount> GetColors(Look const & look);
}  // namespace wearable
