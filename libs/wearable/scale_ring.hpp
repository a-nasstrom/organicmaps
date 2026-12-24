#pragma once

#include "wearable/navigation_screen.hpp"

#include "platform/measurement_utils.hpp"

#include "geometry/latlon.hpp"
#include "geometry/point2d.hpp"

#include <optional>
#include <string>
#include <vector>

namespace wearable
{
// The ring of scale around the position, or around the middle of the seen map once it is moved, while the user zooms
// (docs/WEARABLES_FEATURES.md, "Ring of scale"): its radius is a round distance, written on it.

// Meters on the ground in a pixel of the flat map at the latitude; the poles' as at the map's edge.
double GetMetersPerPixel(double lat, double zoom, double tileSizePx);

struct ScaleRing
{
  // The radius on the ground.
  double m_meters = 0;
  // As written on the ring: "200 m", "1 km", "500 ft", "0.5 mi".
  std::string m_text;
};

// The ring for a screen of this smaller side, or for the room around its center (GetScaleRingRoom): the largest radius
// of 1, 2, 5, 10, 20, 50… whose ring is not wider than 80 % of it. `shownMeters` is the radius of the ring shown now, 0
// for none: it stays while it fits and is not too small, so that the ring does not flicker where two radii meet.
ScaleRing GetScaleRing(double metersPerPx, double smallerSidePx, measurement_utils::Units units,
                       double shownMeters = 0);

// The closed line of the ring on the ground, for the map's own projection: drawn so it is right in every direction, on
// the leaned map too. `mapHeading` is the direction at the top of the screen, degrees clockwise from the north. The
// first point is right of and below the center on the screen, the others follow clockwise. The longitudes go on past
// 180°.
std::vector<ms::LatLon> GetScaleRingLine(ms::LatLon const & center, double meters, double mapHeading);

// The middle of the ring's text, a box of this size in pixels, for the line and its center on the screen. It is on the
// line, or as far out of it as it needs to leave the position's mark alone: at the first point, or at the nearest one
// to it along the line where the text is whole on the screen and clear of the controls.
m2::PointD GetScaleRingTextPlace(std::vector<m2::PointD> const & line, m2::PointD const & center,
                                 m2::PointD const & textSize, screen::Screen const & screen);

// Where the ring is on the screen, pixels.
struct ScaleRingRoom
{
  m2::PointD m_center;
  // Of the square around the center, for GetScaleRing.
  double m_sidePx = 0;
};

// What is seen of the map is the screen, inside the rim of a round one, without a panel at its left edge, panelWidth of
// the screen's width. The ring is around the position the map follows, or around the middle of that part once the map
// is moved, and as large as leaves it whole there.
ScaleRingRoom GetScaleRingRoom(m2::PointD const & sizePx, bool isRound, double panelWidth,
                               std::optional<m2::PointD> const & followed);

// How much of the ring is seen: whole since the zoom is changed by hand and some time after the last change, then it
// fades.
class ScaleRingFader
{
public:
  // The zoom is changed by hand, now.
  void Aim();
  // The seconds since the last step or Aim; infinite: gone at once.
  void Step(double seconds);
  // The ring is gone: no more steps are needed.
  bool IsSettled() const { return m_leftSeconds == 0; }
  // From 0, no ring, to 1.
  double Get() const;

private:
  double m_leftSeconds = 0;
};
}  // namespace wearable
