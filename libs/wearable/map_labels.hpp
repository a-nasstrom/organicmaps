#pragma once

#include "wearable/look.hpp"
#include "wearable/route_ahead.hpp"

#include "cpu_render/overlay_placer.hpp"

#include "routing/base/followed_polyline.hpp"

#include "geometry/point2d.hpp"

#include <optional>
#include <string>
#include <vector>

class DataSource;

namespace wearable
{
// What the map tells on an outing, a navigation or a recording: only what a hiker reads, in capsules and badges, not
// as text straight on the map (docs/WEARABLES_PLAN_H.md).
struct Outing
{
  bool m_isActive = false;
  // The user, in mercator; none while not known.
  std::optional<m2::PointD> m_position;
  // The screen's width beside the panel, which the capsules keep to; 0 for any.
  float m_freeWidthPx = 0;
  bool m_isRoundScreen = false;
};

// How an overlay of this kind is drawn; nothing when it is hidden, and then a tap does not find it either.
std::optional<cpu_render::OverlayForm> GetLabelForm(cpu_render::OverlayKind kind, bool isOuting);

// A badge's symbol is that of the places ahead on a route.
AheadKind GetBadgeSymbol(cpu_render::OverlayKind kind);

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

// The name of the way being followed as a capsule.
cpu_render::PlacedCapsule MakeWayCapsule(std::string const & name, m2::PointF const & center, OutingStyle const & style,
                                         cpu_render::TextMeasurer const & measurer);

// Of the followed way's name: its middle below the position, negative above it, and the most width it may have.
struct WayNamePlace
{
  float m_offsetY = 0;
  float m_maxWidthPx = 0;
};

// Under the position, or over it when the edge of the screen, or the rim of a round one, leaves no room there; no wider
// than the rim lets at that height. None where neither has room, as for a position at the very edge.
std::optional<WayNamePlace> GetWayNamePlace(m2::PointF const & position, m2::PointF const & screenSize, bool isRound,
                                            float offset, OutingStyle const & style);

// The text cut to the width with an ellipsis.
std::string FitText(std::string const & text, float fontSize, float maxWidth,
                    cpu_render::TextMeasurer const & measurer);

// The places a hiker needs that a route's map tells: the next few along it, not each tap of a town.
class PlacesAhead
{
public:
  // How far along the route the user is; off it, it stays where it was.
  void Update(std::vector<m2::PointD> const & route, std::optional<m2::PointD> const & position);
  void Reset() { m_route = {}; }
  // For each place whether it is told: all without a route, then only their distance from each other thins them.
  std::vector<bool> Pick(std::vector<route_ahead::Place> const & places) const;

private:
  routing::FollowedPolyline m_route;
};

// Whether PlacesAhead chooses among these: the map's places, not the user's marks or the route's points.
bool IsPlaceBadge(cpu_render::OverlayKind kind);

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

  // Near the route its own way there is followed, not another one beside it. Returns whether the name changed.
  bool Update(DataSource & dataSource, m2::PointD const & position, std::vector<m2::PointD> const & route, int8_t lang);
  bool Reset();
  // Empty when the way has none or there is no way.
  std::string GetName() const { return m_name.value_or(std::string()); }

private:
  std::optional<std::string> m_name;
  std::optional<m2::PointD> m_position;
};
}  // namespace wearable
