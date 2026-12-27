#pragma once

#include "wearable/navigation_screen.hpp"
#include "wearable/tilt.hpp"

#include "platform/measurement_utils.hpp"

#include "geometry/point2d.hpp"

#include <optional>
#include <string>
#include <vector>

namespace wearable
{
// The ring of scale around the position, or around the middle of the seen map once it is moved, while the user zooms
// (docs/WEARABLES_FEATURES.md, "Ring of scale"): it stays as large as it is, the distance to it, written on it,
// changes.

// Meters on the ground in a pixel of the flat map at the latitude; the poles' as at the map's edge.
double GetMetersPerPixel(double lat, double zoom, double tileSizePx);

struct ScaleRing
{
  // Of the flat map.
  double m_radiusPx = 0;
  // The distance to the ring by two digits, within 5 %: "85 m", "340 m", "1.2 km", "900 ft", "0.75 mi".
  std::string m_text;
};

// The ring in the room of this side around its center (GetScaleRingRoom): always the same share of it.
ScaleRing GetScaleRing(double metersPerPx, double sidePx, measurement_utils::Units units);

// The ring on the screen, pixels.
struct ScaleRingShape
{
  // Clockwise; open where the text interrupts it, else the last point is the first one.
  std::vector<m2::PointD> m_line;
  m2::PointD m_textCenter;
};

// The ring around the center lies on the map, leaned back with it around the anchor. The text, a box of this size, is
// on the line, or as far out of it as it needs to leave the position's mark alone: right of and below the center, or
// at the nearest point to it along the line where it is whole on the screen and clear of the controls.
ScaleRingShape GetScaleRingShape(m2::PointD const & center, double radiusPx, Tilt const & tilt,
                                 m2::PointD const & anchor, m2::PointD const & textSize, screen::Screen const & screen);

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
