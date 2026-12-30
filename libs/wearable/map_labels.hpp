#pragma once

#include "wearable/look.hpp"
#include "wearable/navigation_screen.hpp"
#include "wearable/route_ahead.hpp"

#include "cpu_render/overlay_placer.hpp"

#include "routing/base/followed_polyline.hpp"

#include "geometry/point2d.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class DataSource;
class FeatureType;

namespace feature
{
class TypesHolder;
}  // namespace feature

namespace wearable
{
// What the map tells on an outing, a navigation or a recording: only what a hiker reads, in capsules and badges, not
// as text straight on the map (docs/WEARABLES_PLAN_H.md). The position and the screen are told without an outing too.
struct Outing
{
  bool m_isActive = false;
  // The user, in mercator; none while not known.
  std::optional<m2::PointD> m_position;
  // The screen's width beside the panel, which the capsules keep to; 0 for any.
  float m_freeWidthPx = 0;
  bool m_isRoundScreen = false;
  // The screen's size: the frame around it is bigger.
  m2::PointF m_screenPx{0, 0};
};

// How an overlay of this kind is drawn; nothing when it is hidden, and then a tap does not find it either.
std::optional<cpu_render::OverlayForm> GetLabelForm(cpu_render::OverlayKind kind, bool isOuting);

// What a badge's place is among those ahead on a route.
AheadKind GetPlaceKind(cpu_render::OverlayKind kind);

// The map's icon in its circle for a place's badge, by the one the map has for it at this zoom, if any.
std::string GetPlaceIcon(cpu_render::OverlayKind kind, std::string const & symbol);

struct OutingStyle
{
  View m_view = View::Light;
  // Of the capsules' text, pixels.
  float m_fontSize = 0;
  float m_maxCapsuleWidthPx = 0;
};

// The overlays as an outing shows them: the hidden ones dropped, the rest in their forms.
void DressForOuting(std::vector<cpu_render::Overlay> & overlays, OutingStyle const & style,
                    cpu_render::TextMeasurer const & measurer);

// The name of the followed way as a capsule, its center from the position: under it, or over it when the edge of the
// screen or the rim of a round one leaves no room there. Moved aside to be whole beside the panel and inside the rim,
// cut only when it is wider than the map there. None where neither side has room, as for a position off the map.
std::optional<cpu_render::PlacedCapsule> PlaceWayName(std::string const & name, m2::PointF const & position,
                                                      Outing const & outing, View view, double fontScale,
                                                      cpu_render::TextMeasurer const & measurer);

// The label of another way than the route, all in pixels of the screen.
struct OtherWayLabel
{
  // The parts of the way that are its own.
  std::vector<std::vector<m2::PointD>> m_ownParts;
  m2::PointD m_size;
  // The lines of the other ways and of the route.
  std::vector<std::vector<m2::PointD>> m_lines;
};
// Where the centers of these labels, two at most, stand: each on a part of its own, as near as the other one lets it to
// the middle of the longest stretch where it is shown (screen::IsNameShown), clear of the controls and of what is
// taken, and off the lines where it can be. Between the two is a gap where there is room for it. None for one without
// room.
std::vector<std::optional<m2::PointD>> PlaceOtherWayLabels(std::vector<OtherWayLabel> const & labels,
                                                           screen::Screen const & screen, double panelPx,
                                                           std::optional<m2::PointD> const & position,
                                                           std::vector<m2::RectD> const & taken);

// The text cut to the width with an ellipsis.
std::string FitText(std::string const & text, float fontSize, float maxWidth,
                    cpu_render::TextMeasurer const & measurer);

// The places a hiker needs that a route's map tells: the next few along it, not each tap of a town.
class PlacesAhead
{
public:
  // How far along the route the user is and whether on it; the number is another one for another route. Returns whether
  // others of the places picked last are told now. Cheap to call at each frame: a step is looked at once.
  bool Update(std::vector<m2::PointD> const & route, uint64_t routeNumber, std::optional<m2::PointD> const & position);
  void Reset();
  // For each place whether it is told: all without a route and off it, where any of them may be needed; then only their
  // distance from each other thins them.
  std::vector<bool> const & Pick(std::vector<route_ahead::Place> && places);
  // How many times the user was looked for on the route.
  size_t GetSearchesCount() const { return m_searches; }

private:
  std::vector<bool> Choose() const;

  routing::FollowedPolyline m_route;
  uint64_t m_routeNumber = 0;
  // The last one looked for on the route.
  std::optional<m2::PointD> m_position;
  bool m_isOnRoute = true;
  size_t m_searches = 0;
  std::vector<route_ahead::Place> m_places;
  std::vector<bool> m_picked;
};

// Whether PlacesAhead chooses among these: the map's places, not the user's marks or the route's points.
bool IsPlaceBadge(cpu_render::OverlayKind kind);

// A road or a path of its own, not a sidewalk or a crossing: those are of their street.
bool IsNamedWay(feature::TypesHolder const & types);
// Or its number; empty when it has none.
std::string GetWayName(FeatureType & way, int8_t lang);

// The name of the way the user goes along.
class FollowedWay
{
public:
  struct Way
  {
    std::string m_name;   // or its number; empty when it has none
    double m_meters = 0;  // from the user
  };

  // The nearest way's name, but the last one while its way is still about as near: at a crossing the other street is
  // as near for a moment. None when no way is near.
  static std::optional<std::string> Choose(std::vector<Way> const & ways, std::optional<std::string> const & last);

  // Near the route its own way there is followed, not another one beside it; the number is another one for another
  // route. Cheap to call at each frame: a step is looked at once.
  void Update(DataSource & dataSource, m2::PointD const & position, std::vector<m2::PointD> const & route,
              uint64_t routeNumber, int8_t lang);
  void Reset();
  // Empty when the way has none or there is no way.
  std::string GetName() const { return m_name.value_or(std::string()); }
  // The user goes along the route.
  bool IsOnRoute() const { return m_isOnRoute; }

private:
  std::optional<std::string> m_name;
  std::optional<m2::PointD> m_position;
  uint64_t m_routeNumber = 0;
  bool m_isOnRoute = false;
};
}  // namespace wearable
