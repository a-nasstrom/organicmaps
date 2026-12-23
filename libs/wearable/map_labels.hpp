#pragma once

#include "wearable/look.hpp"
#include "wearable/route_ahead.hpp"

#include "cpu_render/overlay_placer.hpp"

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
};

// How an overlay of this kind is drawn; nothing when it is hidden, and then a tap does not find it either.
std::optional<cpu_render::OverlayForm> GetLabelForm(cpu_render::OverlayKind kind, bool isOuting);

// A badge's symbol is that of the places ahead on a route.
AheadKind GetBadgeSymbol(cpu_render::OverlayKind kind);

struct OutingStyle
{
  Look m_look;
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

// The text cut to the width with an ellipsis.
std::string FitText(std::string const & text, float fontSize, float maxWidth,
                    cpu_render::TextMeasurer const & measurer);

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
