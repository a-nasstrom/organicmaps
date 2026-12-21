#pragma once

#include "geometry/latlon.hpp"
#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <vector>

namespace wearable::screen
{
// What the watch screens show over the map while following, and when: one rule for both watches, each screen only
// draws it (docs/WEARABLES_PLAN_C.md, task 3A).

// The next turn is told in full, in the panel under the clock, from this near on: some half a minute before it at the
// usual pace (our choice, as Wear OS had it); farther its small sign with the distance, and the map stays seen.
double constexpr kCloseTurnWalkMeters = 60;
double constexpr kCloseTurnBicycleMeters = 150;
// The voice told the turn ("in 250 m turn left", or the first instruction at the start): the panel stays this long
// however far the turn is, so that what was heard is seen.
double constexpr kTurnToldSeconds = 8;
// A notice of passing (a place ahead came near, the sunset) never takes the panel's place over a turn this near.
double constexpr kNoticeTurnMeters = 150;

double GetCloseTurnMeters(bool isBicycle);

// The turn panel instead of the turn's small sign. secondsSinceTold is the time since the voice told this turn,
// negative when it did not.
bool IsTurnPanelDue(double metersToTurn, bool isBicycle, double secondsSinceTold);

// A notice of passing may show instead of the next turn: the turn is far, or there is none (a negative distance).
bool MayNoticeOverTurn(double metersToTurn);

// What must stay seen when the map shows an area or a point for the user (the route's start and finish in its
// overview, a dropped pin, a selected place) lies in the free area: the screen, or the square inside the circle of a
// round one, less the controls over the map (the menu, the compass, the zoom buttons, Go, the bottom bar, a card), each
// cut away from the side of the screen it lies on. Frames are the platform's, in pixels with y down, as it lays them
// out; pxPerPoint is the screen's density (points on watchOS, dp on Wear OS).
//
// The marks (a flag, a pin) stay whole: this far from the controls and the screen's edge.
double constexpr kMarkMarginPoints = 14;
// An area shown whole comes at most this near: a short route is not shown house by house.
double constexpr kFitMaxZoom = 17;

m2::RectD GetFreeArea(m2::RectD const & screen, bool isRound, std::vector<m2::RectD> const & controls,
                      double pxPerPoint);

struct Camera
{
  ms::LatLon m_center;
  double m_zoom = 0;
};

// The camera, north up, that shows the area between the corners whole inside the free area of the screen: the largest
// zoom up to kFitMaxZoom (a point is shown at it), the area's middle in the free area's middle. Zoom as the watches'
// maps count it: pixels per mercator unit = tileSizePx * 2^zoom / 360.
Camera FitIntoFreeArea(ms::LatLon const & southWest, ms::LatLon const & northEast, m2::RectD const & freeArea,
                       m2::RectD const & screen, double tileSizePx);

// How far to move the map, in pixels, so that the point on the screen comes into the free area: nothing while it is
// inside, else to the free area's middle.
m2::PointD GetMoveIntoFreeArea(m2::PointD const & point, m2::RectD const & freeArea);
}  // namespace wearable::screen
