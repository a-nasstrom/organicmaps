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

// A notice told once over the map (the route of a recovered navigation could not be restored) stays this long.
double constexpr kOnceNoticeSeconds = 8;

// Within this of the next turn the voice and the taps tell it (our choice, some half a minute ahead): the dimmed
// screen is drawn anew each second from there on, farther now and then.
double constexpr kNearTurnMeters = 200;

bool IsTurnNear(double metersToTurn);

// A notice of passing may show instead of the next turn: the turn is far, or there is none (a negative distance).
bool MayNoticeOverTurn(double metersToTurn);

// What must stay seen when the map shows an area or a point for the user (the route's start and finish in its
// overview, a dropped pin, a selected place) keeps clear of the controls over the map (the menu, the compass, the zoom
// buttons, Go, the bottom bar, a card), with a margin that keeps the marks (a flag, a pin) whole. Frames are the
// platform's, in pixels with y down, as it lays them out; pxPerPoint is the screen's density (points on watchOS, dp on
// Wear OS). On a round screen only what is inside the square within its circle counts: a button on the rim cuts only
// its part inside it.
struct Screen
{
  m2::RectD m_rect;
  bool m_isRound = false;
  std::vector<m2::RectD> m_controls;
  double m_pxPerPoint = 1;
};

double constexpr kMarkMarginPoints = 14;
// An area shown whole comes at most this near: a short route is not shown house by house.
double constexpr kFitMaxZoom = 17;
// The search for a fit that keeps the marks clear: zoomed out by this much at a time.
double constexpr kFitZoomStep = 0.1;

// The controls laid out with a view the map was moved to for the user (a route's buttons with its overview, a place's
// card with its pin) come within this: until then a change of the controls fits the view again; later the map is
// never moved by them, nor once the user moved it.
double constexpr kControlsSettleSeconds = 1;
// Each fit again starts that second anew (a layout still going on), but never past this after the view was shown: the
// phone's turn sign changes its width with each distance and would keep it going for good (review 7).
double constexpr kControlsMaxSeconds = 3;

// A change of the controls this long after the last fit, and after the view was first shown, fits it again.
bool FollowsControls(double secondsSinceFit, double secondsSinceShown);

// The largest rectangle where a mark is seen whole and clear of every control. Its search tries every rectangle on the
// controls' edges: a platform finds it once the controls are laid out and keeps it until they change.
m2::RectD GetFreeArea(Screen const & screen);

// A mark at the point is seen whole and clear of every control.
bool IsClear(m2::PointD const & point, Screen const & screen);

struct Camera
{
  ms::LatLon m_center;
  double m_zoom = 0;
};

// The camera, north up, that shows the area between the corners whole, zoom as the watches' maps count it: pixels per
// mercator unit = tileSizePx * 2^zoom / 360, from minZoom to kFitMaxZoom (a point is shown at it). freeArea is
// GetFreeArea(screen).
// - With marks (a route's start and finish): as large as the screen allows, smaller only as far as the marks need to
//   stand clear of the controls, and never smaller than the area within the free area.
// - Without marks (bookmarks, a track, a trail): all of it within the free area, clear of the controls.
Camera FitOnScreen(ms::LatLon const & southWest, ms::LatLon const & northEast, std::vector<ms::LatLon> const & marks,
                   Screen const & screen, m2::RectD const & freeArea, double tileSizePx, double minZoom);

// How far to move the map, in pixels, so that the point on the screen comes clear of the controls: nothing while it
// is, else into the free area's middle.
m2::PointD GetMoveClear(m2::PointD const & point, Screen const & screen, m2::RectD const & freeArea);
}  // namespace wearable::screen
