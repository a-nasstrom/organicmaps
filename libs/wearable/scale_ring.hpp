#pragma once

#include "platform/measurement_utils.hpp"

#include <string>

namespace wearable
{
// The ring of scale around the position, or around the screen's middle once the map is moved, while the user zooms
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

// The ring for a screen of this smaller side: the largest radius of 1, 2, 5, 10, 20, 50… whose ring is not wider than
// 80 % of it. `shownMeters` is the radius of the ring shown now, 0 for none: it stays while it fits and is not too
// small, so that the ring does not flicker where two radii meet.
ScaleRing GetScaleRing(double metersPerPx, double smallerSidePx, measurement_utils::Units units,
                       double shownMeters = 0);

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
