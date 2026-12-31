#pragma once

#include "geometry/latlon.hpp"
#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace wearable::screen
{
// What the watch screens show over the map while following, and when: one rule for both watches, each screen only
// draws it (docs/WEARABLES_PLAN_C.md, task 3A).

// The next turn is emphasised in the side panel from this near on: some half a minute before it at the usual pace (our
// choice, as Wear OS had it); farther its sign and its distance are smaller there.
double constexpr kCloseTurnWalkMeters = 60;
double constexpr kCloseTurnBicycleMeters = 150;
// The voice told the turn ("in 250 m turn left", or the first instruction at the start): it stays emphasised this
// long however far the turn is, so that what was heard is seen.
double constexpr kTurnToldSeconds = 8;
// A notice of passing (a place ahead came near, the sunset) begins this much before the turn is emphasised, which takes
// its place: 6 s at a brisk pace, as long as the place's card stays (our choice).
double constexpr kPassingRoomWalkMeters = 15;
double constexpr kPassingRoomBicycleMeters = 30;

double GetCloseTurnMeters(bool isBicycle);

// The next turn is emphasised in the side panel. secondsSinceTold is the time since the voice told this turn,
// negative when it did not.
bool IsTurnPanelDue(double metersToTurn, bool isBicycle, double secondsSinceTold);

// A notice told once over the map (the route of a recovered navigation could not be restored) stays this long.
double constexpr kOnceNoticeSeconds = 8;

// Within this of the next turn the voice and the taps tell it (our choice, some half a minute ahead): the dimmed
// screen is drawn anew each second from there on, farther now and then.
double constexpr kNearTurnMeters = 200;

bool IsTurnNear(double metersToTurn);

// What goes on at a position as a notice of passing waits to be told.
struct PassingInput
{
  // Negative without a turn.
  double m_metersToTurn = -1;
  bool m_isBicycle = false;
  // The panel emphasises the turn (IsTurnPanelDue): nothing of passing is seen beside it.
  bool m_isTurnPanelDue = false;
  // The position had a tap of its own: a turn's, a stop's, the question about a stop passed by.
  bool m_isTapped = false;
  // Another notice stands.
  bool m_isNoticeShown = false;
  // Off the route, going the wrong way, or the route is being built.
  bool m_isRouteLost = false;
};

// It is told, by its tap and its card together, only when the card can be seen to its end and the tap cuts off no
// other. Until then it waits.
bool MayTellPassing(PassingInput const & input);

// The taps on the wrist by what they tell, the most important first.
enum class TapRank : uint8_t
{
  // The next turn: before it, its side at it, "turn around"; the start of an outing, right before the first of them.
  Turn,
  // Off the route, back on it, at its start, a stop, the arrival.
  Route,
  // A place ahead, the sunset, a lap, a mark, a pause.
  Other,
};

// The pause by which two taps one after the other are told apart (our choice).
double constexpr kTapGapSeconds = 0.3;

// Seconds a tap waits: it cuts off a less important one at once, and comes after one as important or more so. Nothing
// plays: no seconds left.
double GetTapDelay(TapRank asked, TapRank playing, double playingSecondsLeft);

// A tap or a long tap on the map may open a card: of a place, a trail, a point of the route. Not during an outing,
// followed or free: a touch by the way would cover the map. A point is chosen there from the menu only
// (MenuEntry::PickPoint). A route being planned is no outing yet, also while a recording goes on.
bool MayMapTapOpenCard(bool isOnOuting);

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
// So is a label of this rect.
bool IsClear(m2::RectD const & rect, Screen const & screen);

struct Camera
{
  ms::LatLon m_center;
  double m_zoom = 0;
};

// The camera, north up, that shows the area between the corners whole, zoom as the watches' maps count it: pixels per
// mercator unit = tileSizePx * 2^zoom / 360, from minZoom to kFitMaxZoom (a point is shown at it). freeArea is
// GetFreeArea(screen).
// - With marks (a route's start, stops and finish; one off the area widens it): as large as the screen allows, smaller
//   only as far as the marks need to stand clear of the controls, and never smaller than the area within the free area.
// - Without marks (bookmarks, a track, a trail): all of it within the free area, clear of the controls.
// - On an outing the map is leaned back around the screen's middle, `getTilt` tells its angle at a zoom
//   (GetTiltDegrees): what is near comes larger, so the area is as much smaller as it needs to stay whole.
Camera FitOnScreen(ms::LatLon const & southWest, ms::LatLon const & northEast, std::vector<ms::LatLon> const & marks,
                   Screen const & screen, m2::RectD const & freeArea, double tileSizePx, double minZoom,
                   std::function<double(double zoom)> const & getTilt = {});

// How far to move the map, in pixels, so that the point on the screen comes clear of the controls: nothing while it
// is, else into the free area's middle.
m2::PointD GetMoveClear(m2::PointD const & point, Screen const & screen, m2::RectD const & freeArea);
// No farther than it needs: while points are put one after another, the map stays where the user has it.
m2::PointD GetLeastMoveClear(m2::PointD const & point, Screen const & screen);

// A double tap on the map toggles between two zooms, both watches alike (the owner's choice, run fixes P1-6): a watch
// without a crown or a bezel zooms both ways by it. Close: the path with its bends and the contour lines around it, a
// town's streets with their names; at 46.6 degrees north some 315 m across the 192 dp Wear OS screen, 265 m across
// the 40 mm Apple Watch (the navigation's 17 shows half of it, houses rather than the way). Overview: 2.5 and 2.1 km
// across, half an hour's walk, the trails still drawn. Elsewhere the midpoint between them decides, so that a tap does
// the same at the same zoom: from the midpoint in, out to the overview; from farther out, in to the close zoom (at or
// past either zoom, the other one).
double constexpr kDoubleTapCloseZoom = 16;
double constexpr kDoubleTapOverviewZoom = 13;

// The zoom a double tap goes to from this one (where an animation goes, while one runs). A route shown whole is an
// overview at any zoom: the tap goes in from it, a level nearer at least (a short one is shown at the close zoom).
double GetDoubleTapZoom(double zoom, bool isRouteWhole);

// The shown zoom after the seconds, on its way to where the crown or the bezel asks: the rest falls as e^(-t/τ) with τ
// of 0.07 s (our choice), so that the steps of the crown are not seen and the map does not lag behind the finger.
double GlideZoom(double shown, double target, double seconds);

// The zoom the next frame is composed for, from the one shown now, the one it goes to and that of the last frame (none
// at first). Zooming out there is nothing around the last frame: the next one is ahead, a level at most, as from
// farther out the lines would first be shown many times wider; while the last one is still ahead it stays.
double GetFrameZoom(double shown, double target, std::optional<double> const & last);

// The auto zoom of the navigation waits this long after any zoom of the user's (the crown, a +/- button, a double tap),
// as the moved map comes back to the position: else the zoom asked for goes with the next position.
double constexpr kAutoZoomWaitSeconds = 10;

bool MayAutoZoom(double secondsSinceZoom);

// The followed way's name under the position, shares of the screen's height, the studied screen's: its text's size and
// its middle from the position's, past the arrow and a gap.
double constexpr kWayNameFont = 0.05;
double constexpr kWayNameOffset = 0.12;
// Of its text's size: the capsule's height and its gap from the screen's edge.
double constexpr kWayNameHeight = 1.5;
double constexpr kWayNameGap = 0.2;
// The capsule this wide always has room on a round screen, a name of about 18 letters.
double constexpr kWayNameRoom = 9.5;

// From left to right what the map shows whole between the two heights, pixels: beside a panel at the left edge, inside
// the rim of a round screen. Empty (x above y) when there is nothing.
m2::PointD GetFreeSpan(m2::PointD const & sizePx, bool isRound, double panelPx, double top, double bottom);

// Whether the name of a place is whole there, by the rule of the way's name: beside the panel, inside the rim, with its
// gap, and under the clock, which takes the top of the screen. It is hidden rather than cut.
bool IsNameWhole(m2::PointD const & sizePx, bool isRound, double panelPx, double clockPx, m2::RectD const & capsule);

// Whether the name of a place leaves the position's mark, a circle of radiusPx, alone: the white arrow is lost on a
// white capsule and cuts the name.
bool IsNameClearOf(m2::PointD const & position, double radiusPx, m2::RectD const & capsule);

// The position's mark with its room, a circle of this radius.
double constexpr kPositionReachPoints = 12;
// Both rules together, as the apps ask them of each name before they draw it: what the core places itself stands only
// where they hold. The clock is the control over the whole top; the position is on the screen, none while not known.
bool IsNameShown(m2::RectD const & capsule, Screen const & screen, double panelPx,
                 std::optional<m2::PointD> const & position);

// The followed position is low on the screen (GetFollowedAnchor) on an outing, a navigation or a recording alike, while
// the map is turned along the way (IsMapTurned): the arrow looks up and more of what is ahead is seen. North up the way
// may go anywhere: the position is in the middle, seen as far to every side (the owner's rule of 2026-12-24). The lean
// (GetTiltDegrees) is the same in both.
bool IsPositionLow(bool isOuting, bool isFollowing, bool isMapTurned);

// Where the position is while the map follows it, as fractions of the screen from its left top corner, one place for
// both watches. Across, the middle of the map that a panel at the left edge, panelWidth of the screen's width, leaves
// free. Down, the middle; low (IsPositionLow), kAheadHeight, but on a round screen no lower than leaves the way's name
// under it whole (kWayNameRoom) beside the panel.
double constexpr kAheadHeight = 0.75;
// Turned or north up, over a card that comes on the way: it asks whether to skip a stop passed by
// (MissedStop::IsAsked), or a way back is built. So high that what is behind is seen over the card, as far from the
// cross at the top as the largest round screen needs.
double constexpr kOverCardHeight = 0.36;

m2::PointD GetFollowedAnchor(m2::PointD const & sizePx, bool isRound, double panelWidth, bool isLow,
                             bool isOverCard = false);

// The zoom once that card comes, the map following the position: from the one shown out, at most so many levels, until
// the stop is seen over the card, this share farther too, as the user goes on; at the last level the least share will
// do. The one shown when that is not enough, or when the user zoomed lately (MayAutoZoom): the card tells the distance.
// The auto zoom waits while the card stands.
struct AskedView
{
  ms::LatLon m_position;
  ms::LatLon m_stop;
  // Of the map, degrees.
  double m_heading = 0;
  m2::PointD m_sizePx;
  bool m_isRound = false;
  double m_panelWidth = 0;
  // The card's upper edge.
  double m_cardTopPx = 0;
  double m_tileSizePx = 0;
};

double constexpr kAskedZoomLevels = 3;
double constexpr kAskedSpare = 0.3;
double constexpr kAskedLeastSpare = 0.1;

double GetAskedZoom(double zoom, AskedView const & view, double secondsSinceZoom,
                    std::function<double(double zoom)> const & getTilt = {});

// The zoom while an outing goes (a navigation or a recording): close on foot, a level farther by bicycle, up to
// kGuidedZoomBaseMps; faster, one level less for each doubling of the speed, never below kGuidedZoomMin. The speed is
// negative while it is not known.
double constexpr kGuidedZoomWalk = 18;
double constexpr kGuidedZoomBicycle = 17;
double constexpr kGuidedZoomMin = 14;
double constexpr kGuidedZoomBaseMps = 2.5;
// The auto zoom goes by such steps, not to draw the tiles anew at each change of the speed.
double constexpr kAutoZoomStep = 0.25;

double GetGuidedZoom(bool isBicycle, double speedMps);

// The zoom the auto zoom sets with a position, from the one shown: that one while the speed is not known, the user
// zoomed lately (MayAutoZoom) or it is within a step.
double GetAutoZoom(double zoom, bool isBicycle, double speedMps, double secondsSinceZoom);

// The zoom button and its + and - keep this far from the screen's edge and from every other control.
double constexpr kZoomButtonsGapPoints = 4;

// One of the round buttons over the map: a finger's target and what is drawn in it, nearer to the screen's edge.
struct RoundButton
{
  m2::PointD m_target;
  m2::PointD m_circle;
};

// The zoom button (a setting, off by default) and the + and the - it opens out of itself.
struct ZoomDial
{
  RoundButton m_main;
  RoundButton m_in;
  RoundButton m_out;
};

// The user's own mark, an arrow or a dot, is within this of the position.
double constexpr kOwnMarkPoints = 12;

// Where the zoom button and its + and - are, among the other controls (screen's); none while there is no room for all
// three: the button is not shown then, and folds if it is open (a card, an outing's notice). It is next to "my
// position", whose target's middle is `beside`: along the rim of a round screen, under it on another, each next target
// touching the one before. The - that does not fit there (a low screen, a button at the bottom, the own position) is
// beside the +, else beside the button. `position` is where the user's own mark stays while the map follows it, beside
// the side panel: what is drawn keeps off it.
std::optional<ZoomDial> GetZoomDial(Screen const & others, m2::PointD const & beside, double targetPx, double circlePx,
                                    std::optional<m2::PointD> const & position);
}  // namespace wearable::screen
