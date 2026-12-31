#include "testing/testing.hpp"

#include "wearable/navigation_screen.hpp"
#include "wearable/position_heading.hpp"
#include "wearable/scale_ring.hpp"
#include "wearable/tilt.hpp"
#include "wearable/wearable_framework.hpp"

#include "geometry/mercator.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

namespace navigation_screen_tests
{
using namespace wearable::screen;
using wearable::GetMapTurn, wearable::IsMapTurned;
using wearable::GetTiltDegrees, wearable::kTiltFlatZoom, wearable::MakeTilt, wearable::Tilt;
using wearable::Viewport;
using wearable::WearableFramework;

UNIT_TEST(NavigationScreen_TurnPanel)
{
  // Far from the turn only its sign: the 220 m of watchos F12 on foot, also by bicycle.
  TEST(!IsTurnPanelDue(220, false /* isBicycle */, -1), ());
  TEST(!IsTurnPanelDue(220, true /* isBicycle */, -1), ());
  // Shortly before it the panel, sooner by bicycle.
  TEST(IsTurnPanelDue(60, false, -1), ());
  TEST(!IsTurnPanelDue(61, false, -1), ());
  TEST(IsTurnPanelDue(150, true, -1), ());
  TEST(!IsTurnPanelDue(151, true, -1), ());
  TEST(IsTurnPanelDue(0, false, -1), ());

  // The voice told it far away: the panel for a few seconds, then the sign again.
  TEST(IsTurnPanelDue(300, false, 0), ());
  TEST(IsTurnPanelDue(300, false, kTurnToldSeconds - 0.1), ());
  TEST(!IsTurnPanelDue(300, false, kTurnToldSeconds), ());
  // Told long ago and close now: the panel by the distance.
  TEST(IsTurnPanelDue(40, false, 100), ());

  TEST_EQUAL(GetCloseTurnMeters(false), kCloseTurnWalkMeters, ());
  TEST_EQUAL(GetCloseTurnMeters(true), kCloseTurnBicycleMeters, ());
}

UNIT_TEST(NavigationScreen_TurnNear)
{
  TEST(IsTurnNear(0), ());
  TEST(IsTurnNear(kNearTurnMeters - 1), ());
  TEST(!IsTurnNear(kNearTurnMeters), ());
  // No turn known.
  TEST(!IsTurnNear(-1), ());
}

UNIT_TEST(NavigationScreen_PassingIsToldWhenItIsSeen)
{
  // Far from the next turn, or without one.
  TEST(MayTellPassing({}), ());
  TEST(MayTellPassing({.m_isBicycle = true}), ());
  TEST(MayTellPassing({.m_metersToTurn = 76}), ());
  TEST(!MayTellPassing({.m_metersToTurn = 75}), ());
  TEST(MayTellPassing({.m_metersToTurn = 181, .m_isBicycle = true}), ());
  TEST(!MayTellPassing({.m_metersToTurn = 180, .m_isBicycle = true}), ());
  // "In 300 m turn right" was just told: the panel shows the turn for some seconds more.
  TEST(!MayTellPassing({.m_metersToTurn = 300, .m_isTurnPanelDue = true}), ());
  TEST(!MayTellPassing({.m_metersToTurn = 300, .m_isTapped = true}), ());
  TEST(!MayTellPassing({.m_isNoticeShown = true}), ());
  TEST(!MayTellPassing({.m_isRouteLost = true}), ());
}

UNIT_TEST(NavigationScreen_ThePlacesCardIsNotCutByTheTurn)
{
  // As long as the card stays, at an usual pace of a walk and of a ride.
  double constexpr kCardSeconds = 6;
  for (auto const [isBicycle, metersPerSecond] : {std::pair{false, 1.4}, {false, 2.5}, {true, 5.0}})
  {
    double meters = 0;
    while (!MayTellPassing({.m_metersToTurn = meters, .m_isBicycle = isBicycle}))
      ++meters;
    TEST(!IsTurnPanelDue(meters - kCardSeconds * metersPerSecond, isBicycle, -1), (isBicycle, metersPerSecond));
  }
}

UNIT_TEST(NavigationScreen_ATapNeverCutsOffAMoreImportantOne)
{
  // Nothing plays.
  TEST_EQUAL(GetTapDelay(TapRank::Other, TapRank::Turn, 0), 0, ());
  TEST_EQUAL(GetTapDelay(TapRank::Other, TapRank::Turn, -5), 0, ());
  // The turn's at once.
  TEST_EQUAL(GetTapDelay(TapRank::Turn, TapRank::Route, 0.5), 0, ());
  TEST_EQUAL(GetTapDelay(TapRank::Turn, TapRank::Other, 0.5), 0, ());
  TEST_EQUAL(GetTapDelay(TapRank::Route, TapRank::Other, 0.5), 0, ());
  // The others after it, told apart.
  for (auto const asked : {TapRank::Turn, TapRank::Route, TapRank::Other})
    TEST_ALMOST_EQUAL_ABS(GetTapDelay(asked, TapRank::Turn, 0.5), 0.5 + kTapGapSeconds, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetTapDelay(TapRank::Other, TapRank::Other, 0.5), 0.5 + kTapGapSeconds, 1e-9, ());
}

UNIT_TEST(NavigationScreen_MapTapOpensNoCardOnOuting)
{
  TEST(MayMapTapOpenCard(false /* isOnOuting */), ());
  TEST(!MayMapTapOpenCard(true /* isOnOuting */), ());
}

// Where the point is on the screen with the camera, as the watches draw it (north up).
m2::PointD OnScreen(ms::LatLon const & point, Camera const & camera, m2::RectD const & screen, double tileSizePx)
{
  double const pxPerUnit = tileSizePx * std::exp2(camera.m_zoom) / mercator::Bounds::kRangeX;
  m2::PointD const p = mercator::FromLatLon(point);
  m2::PointD const c = mercator::FromLatLon(camera.m_center);
  return {screen.Center().x + (p.x - c.x) * pxPerUnit, screen.Center().y - (p.y - c.y) * pxPerUnit};
}

double constexpr kTile = 256;

// As the watches fit: the free area found once for the controls.
Camera Fit(ms::LatLon const & sw, ms::LatLon const & ne, std::vector<ms::LatLon> const & marks, Screen const & screen,
           double tileSizePx, double minZoom, std::function<double(double)> const & getTilt = {})
{
  return FitOnScreen(sw, ne, marks, screen, GetFreeArea(screen), tileSizePx, minZoom, getTilt);
}
double constexpr kMinZoom = 2;

// The zoom the watches fitted before the controls were counted: Wear OS a square of half the round screen, watchOS 70 %
// of each side (WearableFramework::GetZoomToFit).
double OldZoom(ms::LatLon const & sw, ms::LatLon const & ne, double width, double height, double share)
{
  m2::RectD const r(mercator::FromLatLon(sw), mercator::FromLatLon(ne));
  return std::min(std::log2(share * width * mercator::Bounds::kRangeX / (kTile * r.SizeX())),
                  std::log2(share * height * mercator::Bounds::kRangeX / (kTile * r.SizeY())));
}

// The route preview on the smallest round Wear OS watch, 192 dp, at 1 px a dp, as Compose lays it out: the menu and the
// position at 45 degrees, the bottom lens, the cross and Go on the rim beside it.
Screen WearPreview()
{
  return {m2::RectD(0, 0, 192, 192),
          true /* isRound */,
          {m2::RectD(26.26, 26.26, 58.26, 58.26), m2::RectD(133.74, 26.26, 165.74, 58.26),
           m2::RectD(0, 151.68, 192, 192), m2::RectD(14.8, 112.6, 56.8, 154.6), m2::RectD(135.2, 112.6, 177.2, 154.6)},
          1};
}

// The route preview on the 40 mm Apple Watch, 162 x 197 points: the bar of the menu and the clock, the bottom bar.
Screen WatchPreview()
{
  return {m2::RectD(0, 0, 162, 197), false, {m2::RectD(0, 0, 162, 34), m2::RectD(0, 150, 162, 197)}, 1};
}

ms::LatLon Middle(ms::LatLon const & a, ms::LatLon const & b)
{
  return {(a.m_lat + b.m_lat) / 2, (a.m_lon + b.m_lon) / 2};
}

void TestMarksClear(Screen const & screen, ms::LatLon const & sw, ms::LatLon const & ne,
                    std::vector<ms::LatLon> const & marks, Camera const & camera)
{
  for (auto const & mark : marks)
  {
    auto const p = OnScreen(mark, camera, screen.m_rect, kTile);
    TEST(IsClear(p, screen), (mark, p));
  }
  // The whole area on the screen.
  for (auto const & corner : {sw, ne})
    TEST(screen.m_rect.IsPointInside(OnScreen(corner, camera, screen.m_rect, kTile)), (corner));
}

UNIT_TEST(NavigationScreen_FreeArea)
{
  // A density that makes the margin 10 px.
  double constexpr kTenPx = 10.0 / kMarkMarginPoints;
  m2::RectD const rect(0, 0, 200, 240);
  TEST_EQUAL(GetFreeArea({rect, false, {}, 2}), m2::RectD(28, 28, 172, 212), ());

  // The largest empty rectangle between the bottom bar, the menu at the top left and the zoom buttons on the right.
  m2::RectD const bar(0, 200, 200, 240);
  m2::RectD const menu(0, 0, 40, 40);
  m2::RectD const zoom(170, 90, 200, 150);
  Screen const screen{rect, false, {zoom, menu, bar}, kTenPx};
  auto const free = GetFreeArea(screen);
  TEST_EQUAL(free, m2::RectD(10, 50, 160, 190), ());
  for (auto const & control : {bar, menu, zoom})
    TEST(!free.IsIntersect(m2::Inflate(control, 9.0, 9.0)), (control, free));

  // A control off the screen, or of no size, cuts nothing.
  TEST_EQUAL(GetFreeArea({rect, false, {m2::RectD(-50, -50, -10, -10), m2::RectD(100, 100, 100, 100)}, kTenPx}),
             m2::RectD(10, 10, 190, 230), ());
}

UNIT_TEST(NavigationScreen_RectIsClear)
{
  Screen screen{m2::RectD(0, 0, 200, 200), false, {m2::RectD(0, 150, 200, 200)}, 1};
  TEST(IsClear(m2::RectD(0, 0, 60, 20), screen), ());
  TEST(IsClear(m2::RectD(0, 130, 60, 150), screen), ());
  TEST(!IsClear(m2::RectD(0, 135, 60, 155), screen), ());
  TEST(!IsClear(m2::RectD(-1, 0, 59, 20), screen), ());
  screen.m_isRound = true;
  TEST(!IsClear(m2::RectD(0, 0, 60, 20), screen), ());
  TEST(IsClear(m2::RectD(70, 10, 130, 30), screen), ());
}

UNIT_TEST(NavigationScreen_FreeAreaRound)
{
  // The square inside the circle; a button on the rim cuts only its part inside it.
  Screen const screen = WearPreview();
  auto const free = GetFreeArea(screen);
  double const half = (96 - kMarkMarginPoints) / std::sqrt(2.0);
  TEST(m2::RectD(96 - half, 96 - half, 96 + half, 96 + half).IsRectInside(free), (free));
  // Larger than a greedy cut's 47 x 61 dp (review 6 P1-8).
  TEST_GREATER(free.SizeX() * free.SizeY(), 47 * 61, (free));
  for (auto const & control : screen.m_controls)
    TEST(!free.IsIntersect(m2::Inflate(control, kMarkMarginPoints - 0.1, kMarkMarginPoints - 0.1)), (control, free));
}

UNIT_TEST(NavigationScreen_FitOnScreen)
{
  m2::RectD const screen(0, 0, 200, 240);
  Screen const plain{screen, false, {}, 1};
  ms::LatLon const southWest(46.60, 14.28), northEast(46.64, 14.33);
  auto const camera = Fit(southWest, northEast, {}, plain, kTile, kMinZoom);
  // The area as large as the screen less the margin: one side spans it.
  auto const sw = OnScreen(southWest, camera, screen, kTile);
  auto const ne = OnScreen(northEast, camera, screen, kTile);
  bool const spansX = std::abs(ne.x - sw.x - (200 - 2 * kMarkMarginPoints)) < 1e-6;
  bool const spansY = std::abs(sw.y - ne.y - (240 - 2 * kMarkMarginPoints)) < 1e-6;
  TEST(spansX || spansY, (sw, ne));

  // A point at the largest zoom, in the middle.
  auto const point = Fit(southWest, southWest, {southWest}, plain, kTile, kMinZoom);
  TEST_EQUAL(point.m_zoom, kFitMaxZoom, ());
  auto const shown = OnScreen(southWest, point, screen, kTile);
  TEST_ALMOST_EQUAL_ABS(shown.x, 100.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(shown.y, 120.0, 1e-6, ());

  // The whole world no farther than the framework's least zoom.
  TEST_EQUAL(Fit({-80, -179}, {80, 179}, {}, plain, kTile, kMinZoom).m_zoom, kMinZoom, ());
}

UNIT_TEST(NavigationScreen_FitMatchesFramework)
{
  // The fit's zoom and center are the framework's: the area's corners are where it draws them, inside the screen.
  WearableFramework framework({});
  m2::RectD const screen(0, 0, 400, 480);
  ms::LatLon const sw(53.89, 27.55), ne(53.91, 27.57);
  auto const camera =
      Fit(sw, ne, {}, Screen{screen, false, {}, 1}, framework.GetTileSizePx(), WearableFramework::kMinZoom);
  Viewport const viewport{mercator::FromLatLon(camera.m_center), camera.m_zoom, 400, 480};
  for (auto const & corner : {sw, ne})
  {
    auto const drawn = framework.ToScreen(viewport, mercator::FromLatLon(corner));
    auto const computed = OnScreen(corner, camera, screen, framework.GetTileSizePx());
    TEST_ALMOST_EQUAL_ABS(drawn.x, static_cast<float>(computed.x), 1e-2f, (corner));
    TEST_ALMOST_EQUAL_ABS(drawn.y, static_cast<float>(computed.y), 1e-2f, (corner));
  }
}

UNIT_TEST(NavigationScreen_FitWithControls)
{
  // From west to east, the start and the finish at the sides: clear of the controls, and no smaller than before they
  // were counted, on both watches.
  ms::LatLon const west(46.6205, 14.28), east(46.6205, 14.32);
  ms::LatLon const sw(46.62, 14.28), ne(46.621, 14.32);
  for (auto const & [screen, oldZoom] : {std::pair{WearPreview(), OldZoom(sw, ne, 192, 192, 0.5)},
                                         std::pair{WatchPreview(), OldZoom(sw, ne, 162, 197, 0.7)}})
  {
    auto const camera = Fit(sw, ne, {west, east}, screen, kTile, kMinZoom);
    TestMarksClear(screen, sw, ne, {west, east}, camera);
    TEST_GREATER_OR_EQUAL(camera.m_zoom, oldZoom, (screen.m_rect));
  }

  // From south to north: the ends would be under the bars at the old zoom; now clear, the area larger than within the
  // free rectangle alone.
  ms::LatLon const south(46.60, 14.3005), north(46.64, 14.3005);
  ms::LatLon const sw2(46.60, 14.30), ne2(46.64, 14.301);
  for (auto const & screen : {WearPreview(), WatchPreview()})
  {
    auto const camera = Fit(sw2, ne2, {south, north}, screen, kTile, kMinZoom);
    TestMarksClear(screen, sw2, ne2, {south, north}, camera);
    auto const inFree = Fit(sw2, ne2, {}, screen, kTile, kMinZoom);
    TEST_GREATER_OR_EQUAL(camera.m_zoom, inFree.m_zoom - 1e-9, (screen.m_rect));
  }

  // A diagonal route, its ends at the corners of its area.
  ms::LatLon const start(46.60, 14.28), finish(46.64, 14.33);
  for (auto const & screen : {WearPreview(), WatchPreview()})
    TestMarksClear(screen, start, finish, {start, finish},
                   Fit(start, finish, {start, finish}, screen, kTile, kMinZoom));
}

// A route through stops: they are clear of the controls as its ends are, on both watches.
UNIT_TEST(NavigationScreen_FitWithStops)
{
  ms::LatLon const start(46.62, 14.30);
  // The line goes nearer to the edges than the ends do: a stop low in the middle, under the bars at the ends' fit.
  ms::LatLon const low(46.60, 14.301), left(46.615, 14.28), top(46.64, 14.299);
  ms::LatLon const sw(46.60, 14.28), ne(46.64, 14.31);
  std::vector<ms::LatLon> const ends = {start, {46.621, 14.31}};
  for (auto const & screen : {WearPreview(), WatchPreview()})
  {
    auto const byEnds = Fit(sw, ne, ends, screen, kTile, kMinZoom);
    TEST(!IsClear(OnScreen(low, byEnds, screen.m_rect, kTile), screen), ("The ends alone let it under the bar"));
    auto marks = ends;
    for (auto const & stop : {low, left, top})
    {
      marks.push_back(stop);
      TestMarksClear(screen, sw, ne, marks, Fit(sw, ne, marks, screen, kTile, kMinZoom));
    }

    // Too many to find room for around the controls: all of them within the free area.
    for (int i = 0; i <= 10; ++i)
      for (double const lat : {46.60, 46.62, 46.64})
        marks.emplace_back(lat, 14.28 + 0.003 * i);
    auto const many = Fit(sw, ne, marks, screen, kTile, kMinZoom);
    TestMarksClear(screen, sw, ne, marks, many);
    TEST_GREATER_OR_EQUAL(many.m_zoom, Fit(sw, ne, {}, screen, kTile, kMinZoom).m_zoom - 1e-9, ());

    // A stop off the road, out of the line's area.
    ms::LatLon const off(46.65, 14.33);
    TestMarksClear(screen, sw, off, {start, off}, Fit(sw, ne, {start, off}, screen, kTile, kMinZoom));
  }
}

UNIT_TEST(NavigationScreen_FitAreaClear)
{
  // Bookmarks, a track, a trail: no marks, the whole area clear of the controls, on both watches; its middle points
  // too, which a route's ends alone would not keep clear (review 6 follow-up).
  ms::LatLon const sw(46.60, 14.28), ne(46.64, 14.33);
  for (auto const & screen : {WearPreview(), WatchPreview()})
  {
    auto const camera = Fit(sw, ne, {}, screen, kTile, kMinZoom);
    m2::RectD const shown(OnScreen(sw, camera, screen.m_rect, kTile), OnScreen(ne, camera, screen.m_rect, kTile));
    TEST(m2::Inflate(GetFreeArea(screen), 1e-6, 1e-6).IsRectInside(shown), (shown));
    for (double i = 0; i <= 1; i += 0.25)
    {
      for (double j = 0; j <= 1; j += 0.25)
      {
        m2::PointD const p(shown.minX() + shown.SizeX() * i, shown.minY() + shown.SizeY() * j);
        TEST(IsClear(p, screen), (p));
      }
    }
  }
}

// On an outing the map is leaned back: an area shown is whole and clear of the controls there too.
UNIT_TEST(NavigationScreen_FitLeaned)
{
  auto const getTilt = [](double zoom) { return GetTiltDegrees(true /* isOuting */, true /* isBicycle */, zoom); };
  ms::LatLon const sw(46.620, 14.290);
  // From a street's length, all of the tilt, to a map from above.
  for (double const size : {0.001, 0.004, 0.02, 0.3})
  {
    ms::LatLon const ne(sw.m_lat + size, sw.m_lon + size);
    ms::LatLon const nw(ne.m_lat, sw.m_lon), se(sw.m_lat, ne.m_lon);
    for (auto const & screen : {WearPreview(), WatchPreview()})
    {
      for (auto const & marks : {std::vector<ms::LatLon>{}, {sw, ne}, {nw, se}})
      {
        auto const flat = Fit(sw, ne, marks, screen, kTile, kMinZoom);
        auto const camera = Fit(sw, ne, marks, screen, kTile, kMinZoom, getTilt);
        Tilt const tilt = MakeTilt(getTilt(camera.m_zoom), screen.m_rect.SizeY());
        m2::PointD const middle = screen.m_rect.Center();
        for (auto const & point : {sw, ne, nw, se})
        {
          auto const p = middle + tilt.Project(OnScreen(point, camera, screen.m_rect, kTile) - middle);
          TEST(screen.m_rect.IsPointInside(p), (size, marks.size(), point, p));
          if (marks.empty() || std::ranges::find(marks, point) != marks.end())
            TEST(IsClear(p, screen), (size, marks.size(), point, p));
        }
        // Not much smaller for it, and as it was where the map is flat.
        TEST(camera.m_zoom <= flat.m_zoom && camera.m_zoom > flat.m_zoom - 0.8,
             (size, marks.size(), camera.m_zoom, flat.m_zoom));
        if (flat.m_zoom <= kTiltFlatZoom)
          TEST_EQUAL(camera.m_zoom, flat.m_zoom, ());
      }
    }
  }
}

UNIT_TEST(NavigationScreen_MoveClear)
{
  Screen const screen = WatchPreview();
  // A pin already clear of the controls stays where it was dropped.
  TEST_EQUAL(GetMoveClear({81, 100}, screen, GetFreeArea(screen)), m2::PointD::Zero(), ());
  // Under the bottom bar: into the free area's middle.
  m2::PointD const under(81, 170);
  auto const moved = under + GetMoveClear(under, screen, GetFreeArea(screen));
  TEST(IsClear(moved, screen), (moved));
  TEST_EQUAL(moved, GetFreeArea(screen).Center(), ());
}

UNIT_TEST(NavigationScreen_LeastMoveClear)
{
  Screen const screen = WatchPreview();
  TEST_EQUAL(GetLeastMoveClear({81, 100}, screen), m2::PointD::Zero(), ());
  // Everywhere clear after it, and no point nearer is.
  for (double x = 0; x <= 162; x += 9)
  {
    for (double y = 0; y <= 197; y += 9)
    {
      m2::PointD const point(x, y);
      auto const move = GetLeastMoveClear(point, screen);
      TEST(IsClear(point + move, screen), (point, move));
      TEST_EQUAL(move == m2::PointD::Zero(), IsClear(point, screen), (point));
      for (int angle = 0; angle < 360; angle += 10)
      {
        m2::PointD const nearer = m2::Rotate(m2::PointD(move.Length() * 0.95, 0), math::DegToRad(double(angle)));
        TEST(move == m2::PointD::Zero() || !IsClear(point + nearer, screen), (point, move, nearer));
      }
    }
  }
}

UNIT_TEST(NavigationScreen_FollowsControls)
{
  // The route's buttons coming with its overview fit it again; the turn sign's width changing later never moves it.
  TEST(FollowsControls(0, 0), ());
  TEST(FollowsControls(kControlsSettleSeconds - 0.01, kControlsSettleSeconds - 0.01), ());
  TEST(!FollowsControls(kControlsSettleSeconds, kControlsSettleSeconds), ());
  TEST(!FollowsControls(60, 60), ());
  TEST(!FollowsControls(-1, -1), ());

  // Each fit again starts the second anew while a layout goes on, but the updates of the phone's turn sign, its width
  // changing each second, stop moving the map 3 s after it was shown (review 7).
  double shownAt = 0;
  double fitAt = shownAt;
  int fits = 0;
  for (double t = 0.5; t < 60; t += 0.5)
  {
    if (FollowsControls(t - fitAt, t - shownAt))
    {
      fitAt = t;
      ++fits;
    }
  }
  TEST_EQUAL(fits, 5, ());
  TEST_LESS(fitAt, kControlsMaxSeconds, ());
}

UNIT_TEST(NavigationScreen_DoubleTapZoom)
{
  auto const next = [](double zoom) { return GetDoubleTapZoom(zoom, false /* isRouteWhole */); };
  // Two zooms only: each tap goes to the other one.
  TEST_EQUAL(next(kDoubleTapCloseZoom), kDoubleTapOverviewZoom, ());
  TEST_EQUAL(next(kDoubleTapOverviewZoom), kDoubleTapCloseZoom, ());
  // The crown left it elsewhere: the midpoint decides, the same way each time.
  TEST_EQUAL(next(14.5), kDoubleTapOverviewZoom, ());
  TEST_EQUAL(next(17), kDoubleTapOverviewZoom, ("The navigation's zoom"));
  TEST_EQUAL(next(14.4), kDoubleTapCloseZoom, ());
  TEST_EQUAL(next(19), kDoubleTapOverviewZoom, ());
  TEST_EQUAL(next(8), kDoubleTapCloseZoom, ());
  // A route shown whole, a short one near and a long one far: in from both, seen to come nearer.
  TEST_EQUAL(GetDoubleTapZoom(kFitMaxZoom, true /* isRouteWhole */), kFitMaxZoom + 1, ());
  TEST_EQUAL(GetDoubleTapZoom(11, true /* isRouteWhole */), kDoubleTapCloseZoom, ());
}

// Whatever the user zoomed by, in or out, on the go: the zoom stays with each position until the wait is over.
UNIT_TEST(NavigationScreen_UserZoomStays)
{
  for (bool const isBicycle : {false, true})
  {
    double const speed = isBicycle ? 5 : 1.4;
    for (double const asked : {4.4, 13.0, 17.2, 19.0})
    {
      double zoom = asked;
      for (double seconds = 0.6; seconds < kAutoZoomWaitSeconds; seconds += 1)
      {
        zoom = GetAutoZoom(zoom, isBicycle, speed, seconds);
        TEST_EQUAL(zoom, asked, (isBicycle, seconds));
      }
      TEST_EQUAL(GetAutoZoom(zoom, isBicycle, speed, kAutoZoomWaitSeconds), GetGuidedZoom(isBicycle, speed), ());
    }
  }
}

UNIT_TEST(NavigationScreen_AutoZoomWaits)
{
  TEST(!MayAutoZoom(0), ());
  TEST(!MayAutoZoom(kAutoZoomWaitSeconds - 0.1), ());
  TEST(MayAutoZoom(kAutoZoomWaitSeconds), ());
}

UNIT_TEST(NavigationScreen_PositionLow)
{
  TEST(IsPositionLow(true /* isOuting */, true /* isFollowing */, true /* isMapTurned */), ());
  TEST(!IsPositionLow(true, true, false), ("north up"));
  TEST(!IsPositionLow(true, false, true), ("moved away"));
  TEST(!IsPositionLow(false, true, true), ("along the compass without an outing"));
}

// The map's turn on an outing, a navigation or a recording, tells the position's place: along the way low, north up in
// the middle of what the panel leaves.
UNIT_TEST(NavigationScreen_AnchorByOrientation)
{
  double constexpr kCourse = 170;
  double constexpr kPanel = 0.32;
  for (auto const & [size, isRound] : {std::pair{m2::PointD(384, 384), true}, {m2::PointD(422, 514), false}})
  {
    auto const anchor = [&](bool isHeadingUp, double course)
    {
      auto const turn = GetMapTurn(true /* isOuting */, isHeadingUp);
      bool const isTurned = IsMapTurned(turn, false /* wasTurned */, course, -1 /* look */);
      return GetFollowedAnchor(size, isRound, kPanel, IsPositionLow(true, true, isTurned));
    };
    auto const middle = GetFollowedAnchor(size, isRound, kPanel, false /* isLow */);
    TEST_ALMOST_EQUAL_ABS(middle.y, 0.5, 1 / size.y, (size));
    TEST_GREATER(anchor(true, kCourse).y, 0.65, (size));
    TEST_ALMOST_EQUAL_ABS(anchor(true, kCourse).x, middle.x, 1e-9, (size));
    // No direction known yet: the map is still north up.
    TEST_EQUAL(anchor(true, -1), middle, (size));
    TEST_EQUAL(anchor(false, kCourse), middle, (size));
  }
}

UNIT_TEST(NavigationScreen_FollowedAnchor)
{
  double constexpr kEps = 1e-9;
  // Within a pixel, and on a whole one from the middle.
  auto const testPx = [](m2::PointD const & size, m2::PointD const & anchor, double x, double y)
  {
    m2::PointD const px((anchor.x - 0.5) * size.x, (anchor.y - 0.5) * size.y);
    TEST_LESS(std::abs(px.x - (x - 0.5) * size.x), 1, (size, anchor));
    TEST_LESS(std::abs(px.y - (y - 0.5) * size.y), 1, (size, anchor));
    TEST(px.EqualDxDy({std::round(px.x), std::round(px.y)}, 1e-6), (size, px));
  };
  // The smallest and the largest Wear OS screens and Apple Watches, and the studied round one.
  m2::PointD const round[] = {{384, 384}, {480, 480}, {466, 466}};
  m2::PointD const rectangular[] = {{324, 394}, {410, 502}};
  for (auto const & size : round)
  {
    for (double const panel : {0.0, 0.32})
    {
      testPx(size, GetFollowedAnchor(size, true, panel, false), 0.5 + panel / 2, 0.5);
      // Under the position the way's name of kWayNameRoom is whole beside the panel and inside the rim.
      auto const anchor = GetFollowedAnchor(size, true, panel, true);
      TEST_ALMOST_EQUAL_ABS(anchor.x, 0.5 + panel / 2, 0.5 / size.x + kEps, ());
      double const font = kWayNameFont * size.y;
      double const y = (anchor.y + kWayNameOffset) * size.y;
      double const half = (kWayNameHeight / 2 + kWayNameGap) * font;
      auto const span = GetFreeSpan(size, true, panel * size.x, y - half, y + half);
      double const spare = span.y - span.x - (kWayNameRoom + 2 * kWayNameGap) * font;
      TEST_GREATER(spare, -kEps, (size, panel));
      // And as low as that allows.
      TEST(kAheadHeight - anchor.y < 1 / size.y || spare < 4, (size, panel, anchor, spare));
    }
    testPx(size, GetFollowedAnchor(size, true, 0, true), 0.5, kAheadHeight);
    TEST_ALMOST_EQUAL_ABS(GetFollowedAnchor(size, true, 0.32, true).y, 0.721, 1 / size.y + 1e-3, ());
  }
  for (auto const & size : rectangular)
  {
    testPx(size, GetFollowedAnchor(size, false, 0, true), 0.5, 0.75);
    testPx(size, GetFollowedAnchor(size, false, 0, false), 0.5, 0.5);
    testPx(size, GetFollowedAnchor(size, false, 0.38, true), 0.69, 0.75);
    testPx(size, GetFollowedAnchor(size, false, 0.38, false), 0.69, 0.5);
  }
  // A panel so wide that no height is left on the circle: the middle, not a broken number.
  testPx({384, 384}, GetFollowedAnchor({384, 384}, true, 0.6, true), 0.8, 0.5);
}

// While the card asks about a stop: up to where the cross and the card leave the map free, turned or not.
UNIT_TEST(NavigationScreen_StopAskedAnchor)
{
  for (auto const & [size, isRound] : {std::pair{m2::PointD(384, 384), true}, {m2::PointD(324, 394), false}})
  {
    for (double const panel : {0.0, 0.32})
    {
      auto const anchor = GetFollowedAnchor(size, isRound, panel, true /* isLow */, true /* isStopAsked */);
      TEST_EQUAL(anchor, GetFollowedAnchor(size, isRound, panel, false, true), (size));
      TEST_ALMOST_EQUAL_ABS(anchor.y, kOverCardHeight, 1 / size.y, (size));
      TEST_EQUAL(anchor.x, GetFollowedAnchor(size, isRound, panel, true).x, (size));
    }
  }
}

UNIT_TEST(NavigationScreen_AskedZoom)
{
  double constexpr kTile = 384, kLongAgo = 1e9;
  m2::PointD const size(324, 394);
  double const cardTop = 286;
  ms::LatLon const position(46.62, 14.30);
  auto const at = [&](double north, double east)
  { return mercator::ToLatLon(mercator::GetSmPoint(mercator::FromLatLon(position), east, north)); };
  auto const flat = [](double) { return 0.0; };
  auto const walk = [](double zoom) { return wearable::GetTiltDegrees(true, false /* isBicycle */, zoom); };
  auto const zoomTo = [&](ms::LatLon const & stop, double heading, auto const & tilt)
  {
    return GetAskedZoom(18,
                        {.m_position = position,
                         .m_stop = stop,
                         .m_heading = heading,
                         .m_sizePx = size,
                         .m_cardTopPx = cardTop,
                         .m_tileSizePx = kTile},
                        kLongAgo, tilt);
  };
  double const pxPerMeter = 1 / wearable::GetMetersPerPixel(position.m_lat, 18, kTile);
  double const below = cardTop - kOverCardHeight * size.y;
  // Behind the user, whichever way they go: so far as fits with the spare, the zoom stays; twice as far, a level out.
  double const fits = below / (1 + kAskedSpare) / pxPerMeter - 1;
  for (auto const & [stop, heading] : {std::pair{at(-fits, 0), 0.0}, {at(0, -fits), 90.0}, {at(fits, 0), 180.0}})
    TEST_EQUAL(zoomTo(stop, heading, flat), 18, (heading));
  TEST_EQUAL(zoomTo(at(0, -2 * fits), 90, flat), 17, ());
  TEST_EQUAL(zoomTo(at(-7.9 * fits, 0), 0, flat), 15, ());
  // At the last level with less to spare; when that is not enough, untouched.
  double const least = (1 + kAskedSpare) / (1 + kAskedLeastSpare);
  TEST_EQUAL(zoomTo(at(-7.9 * least * fits, 0), 0, flat), 15, ());
  TEST_EQUAL(zoomTo(at(-8.5 * least * fits, 0), 0, flat), 18, ());
  // Leaned back, more is seen ahead.
  TEST_LESS(zoomTo(at(1.2 * fits, 0), 0, flat), 18, ());
  TEST_EQUAL(zoomTo(at(1.2 * fits, 0), 0, walk), 18, ());
  // Aside there is more room.
  double const aside = size.x / 2 / (1 + kAskedSpare) / pxPerMeter - 1;
  TEST_EQUAL(zoomTo(at(0, aside), 0, flat), 18, ());
  // Out of the rim of a round screen, though not of its square.
  for (bool const isRound : {false, true})
  {
    auto const px = [&](double pixels) { return pixels / (1 + kAskedSpare) / pxPerMeter; };
    double const zoom = GetAskedZoom(18,
                                     {.m_position = position,
                                      .m_stop = at(-px(140), px(180)),
                                      .m_sizePx = {384, 384},
                                      .m_isRound = isRound,
                                      .m_cardTopPx = 286,
                                      .m_tileSizePx = kTile},
                                     kLongAgo, flat);
    TEST_EQUAL(zoom < 18, isRound, (zoom));
  }
  // Beside a panel not under it.
  TEST_LESS(GetAskedZoom(18,
                         {.m_position = position,
                          .m_stop = at(0, -aside),
                          .m_sizePx = size,
                          .m_panelWidth = 0.38,
                          .m_cardTopPx = cardTop,
                          .m_tileSizePx = kTile},
                         kLongAgo, flat),
            18, ());
  // The zoom of the user's own is left.
  TEST_EQUAL(GetAskedZoom(18,
                          {.m_position = position,
                           .m_stop = at(-2 * fits, 0),
                           .m_sizePx = size,
                           .m_cardTopPx = cardTop,
                           .m_tileSizePx = kTile},
                          kAutoZoomWaitSeconds - 1, flat),
             18, ());
}

// The smallest and the largest watches with the cards as high as they are there, beside the panel and with its mark: a
// stop straight behind is seen where most of the questions come, 130 m past it on foot and 160 m by bicycle.
UNIT_TEST(NavigationScreen_AskedStopIsSeen)
{
  struct Screen
  {
    m2::PointD m_size;
    bool m_isRound;
    double m_panel;
    double m_cardTop;
  };
  ms::LatLon const position(46.62, 14.30);
  auto const behind = [&](double meters)
  { return mercator::ToLatLon(mercator::GetSmPoint(mercator::FromLatLon(position), 0, -meters)); };
  for (auto const & screen : {Screen{{324, 394}, false, 0.38, 240},
                              {{324, 394}, false, 0, 288},
                              {{422, 514}, false, 0.38, 342},
                              {{422, 514}, false, 0, 390},
                              {{384, 384}, true, 0.32, 234},
                              {{384, 384}, true, 0, 241},
                              {{480, 480}, true, 0.32, 320},
                              {{480, 480}, true, 0, 318}})
  {
    for (bool const isBicycle : {false, true})
    {
      double const zoom = GetGuidedZoom(isBicycle, isBicycle ? 4.5 : 1.3);
      double const asked = GetAskedZoom(zoom,
                                        {.m_position = position,
                                         .m_stop = behind(isBicycle ? 160 : 130),
                                         .m_sizePx = screen.m_size,
                                         .m_isRound = screen.m_isRound,
                                         .m_panelWidth = screen.m_panel,
                                         .m_cardTopPx = screen.m_cardTop,
                                         .m_tileSizePx = 512},
                                        1e9, [&](double z) { return wearable::GetTiltDegrees(true, isBicycle, z); });
      TEST_LESS(asked, zoom, (screen.m_size, screen.m_panel, isBicycle));
      if (isBicycle)
        TEST_GREATER_OR_EQUAL(asked, zoom - 2, (screen.m_size, screen.m_panel));
    }
  }
}

UNIT_TEST(NavigationScreen_NameIsWholeOrHidden)
{
  // An Apple Watch SE beside its panel, the clock over the top; a small round watch.
  auto const onSe = [](double left, double top)
  { return IsNameWhole({324, 394}, false, 123, 60, {left, top, left + 100, top + 30}); };
  TEST(onSe(160, 200), ());
  TEST(!onSe(160, 30), ("Under the clock"));
  TEST(!onSe(160, 62), ("Its gap from the clock"));
  TEST(!onSe(100, 200), ("Cut by the panel"));
  TEST(!onSe(222, 200), ("Its gap from the edge"));
  TEST(!onSe(260, 200) && !onSe(160, 380), ("Cut by the edges"));
  auto const onRound = [](double left, double top)
  { return IsNameWhole({384, 384}, true, 0, 36, {left, top, left + 100, top + 30}); };
  TEST(onRound(140, 60) && onRound(270, 180), ());
  TEST(!onRound(270, 60) && !onRound(20, 330), ("Cut by the rim"));
}

UNIT_TEST(NavigationScreen_NameClearOfPosition)
{
  m2::RectD const capsule(150, 280, 300, 316);
  TEST(!IsNameClearOf({224, 295}, 24, capsule), ("The arrow on the name"));
  TEST(!IsNameClearOf({224, 330}, 24, capsule) && !IsNameClearOf({310, 300}, 24, capsule), ("Over its edge"));
  TEST(IsNameClearOf({224, 340}, 24, capsule) && IsNameClearOf({126, 300}, 24, capsule), ("Beside it"));
  TEST(IsNameClearOf({318, 334}, 24, capsule), ("Off its corner"));
}

UNIT_TEST(NavigationScreen_GuidedZoom)
{
  // Standing, walking, and the speed not known yet.
  for (double const speed : {-1.0, 0.0, 1.4, 2.5})
  {
    TEST_EQUAL(GetGuidedZoom(false /* isBicycle */, speed), 18, (speed));
    TEST_EQUAL(GetGuidedZoom(true, speed), 17, (speed));
  }
  // A level less for each doubling, to 14.
  TEST_ALMOST_EQUAL_ABS(GetGuidedZoom(false, 5), 17.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetGuidedZoom(true, 5), 16.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetGuidedZoom(true, 10), 15.0, 1e-9, ());
  TEST_EQUAL(GetGuidedZoom(true, 40), 14, ());

  double constexpr kLongAgo = 3600;
  TEST_EQUAL(GetAutoZoom(16, false, 1.4, kLongAgo), 18, ());
  TEST_EQUAL(GetAutoZoom(16, false, -1, kLongAgo), 16, ("the speed not known"));
  TEST_EQUAL(GetAutoZoom(13, false, 1.4, kAutoZoomWaitSeconds - 1), 13, ("zoomed by the user"));
  // Within a step nothing is drawn anew; past it, to a whole step.
  TEST_EQUAL(GetAutoZoom(17, true, 2.9, kLongAgo), 17, ());
  TEST_EQUAL(GetAutoZoom(17, true, 4, kLongAgo), 16.25, ());
}

namespace
{
// "My position" on a round watch of so many dp, as Wear OS lays it on the rim.
m2::PointD BesideOnRim(double size, double target)
{
  double const reach = (size - target) / 2;
  double const step = 2 * std::asin(target / 2 / reach);
  double const angle = std::min(math::pi4, math::pi2 - 1.5 * step);
  return {size / 2 + reach * std::sin(angle), size / 2 - reach * std::cos(angle)};
}

// The targets are whole on the screen and share nothing with each other nor with "my position".
void TestTargets(Screen const & screen, m2::PointD const & beside, ZoomDial const & dial, double target)
{
  m2::PointD const all[] = {beside, dial.m_main.m_target, dial.m_in.m_target, dial.m_out.m_target};
  double const radius = screen.m_rect.SizeX() / 2;
  for (size_t i = 0; i < std::size(all); ++i)
  {
    if (screen.m_isRound)
      TEST_LESS_OR_EQUAL(all[i].Length(screen.m_rect.Center()) + target / 2, radius + 0.01, (i));
    else
      TEST(m2::Inflate(screen.m_rect, 1.0, 1.0)
               .IsRectInside(m2::Inflate(m2::RectD(all[i], all[i]), target / 2, target / 2)),
           (i));
    for (size_t j = i + 1; j < std::size(all); ++j)
      TEST_GREATER_OR_EQUAL(all[i].Length(all[j]), target - 0.01, (i, j));
  }
}
}  // namespace

UNIT_TEST(NavigationScreen_ZoomDialOnRim)
{
  double constexpr kTarget = 48;
  for (double const size : {192.0, 204.0, 213.0, 225.0, 240.0})
  {
    // What is drawn is smaller on a small watch.
    double const scale = std::min(1.0, size / 227);
    Screen screen{m2::RectD(0, 0, size, size), true /* isRound */, {}, scale};
    auto const beside = BesideOnRim(size, kTarget);
    auto const find = [&](std::optional<m2::PointD> const & position)
    { return GetZoomDial(screen, beside, kTarget, 32 * scale, position); };
    auto const dial = find({});
    TEST(dial, (size));
    TestTargets(screen, beside, *dial, kTarget);
    // Down the right rim, one after another.
    TEST_LESS(beside.y, dial->m_main.m_target.y, (size));
    TEST_LESS(dial->m_main.m_target.y, dial->m_in.m_target.y, (size));
    TEST_LESS(dial->m_in.m_target.y, dial->m_out.m_target.y, (size));

    // An outing's arrow beside the panel, low or not, is not covered: the same places.
    for (bool const isLow : {false, true})
    {
      auto const anchor = GetFollowedAnchor({size, size}, true, 0.32, isLow);
      m2::PointD const position(anchor.x * size, anchor.y * size);
      auto const beneath = find(position);
      TEST(beneath, (size, isLow));
      TEST_ALMOST_EQUAL_ABS(beneath->m_out.m_target, dial->m_out.m_target, 0.01, (size, isLow));
      for (auto const * b : {&beneath->m_main, &beneath->m_in, &beneath->m_out})
        TEST_GREATER(b->m_circle.Length(position), (16 + kOwnMarkPoints) * scale, (size, isLow));
    }

    // A notice under the clock takes the button's place, a card that of the +.
    screen.m_controls = {m2::RectD(0.36 * size, 0.28 * size, 0.93 * size, 0.45 * size)};
    TEST(!find({}), (size));
    screen.m_controls = {m2::RectD(0.15 * size, 0.55 * size, 0.85 * size, 0.75 * size)};
    TEST(!find({}), (size));
    // A button at the bottom right, that of the - only: it goes beside.
    screen.m_controls = {m2::Inflate(m2::RectD(dial->m_out.m_circle, dial->m_out.m_circle), 10.0, 10.0)};
    auto const aside = find({});
    TEST(aside, (size));
    TestTargets(screen, beside, *aside, kTarget);
  }
}

UNIT_TEST(NavigationScreen_ZoomDialUnderPosition)
{
  // The Apple Watches from 40 to 49 mm, "my position" in the bar at the top; a square Wear OS one, too low for four.
  struct Watch
  {
    double m_width, m_height, m_besideY, m_target;
  };
  for (auto const & w : {Watch{162, 197, 24, 44}, {176, 215, 26, 44}, {205, 251, 40, 44}, {180, 180, 24, 48}})
  {
    Screen const screen{m2::RectD(0, 0, w.m_width, w.m_height), false /* isRound */, {}, 1};
    m2::PointD const beside(w.m_width - w.m_target / 2, w.m_besideY);
    for (int form = 0; form < 3; ++form)
    {
      std::optional<m2::PointD> position;
      if (form > 0)
      {
        auto const anchor = GetFollowedAnchor({w.m_width, w.m_height}, false, 0.38, form == 2 /* isLow */);
        position = {anchor.x * w.m_width, anchor.y * w.m_height};
      }
      auto const dial = GetZoomDial(screen, beside, w.m_target, 28, position);
      TEST(dial, (w.m_width, form));
      TestTargets(screen, beside, *dial, w.m_target);
      TEST_ALMOST_EQUAL_ABS(dial->m_main.m_target.x, beside.x, 0.01, ());
      TEST_ALMOST_EQUAL_ABS(dial->m_in.m_target.x, beside.x, 0.01, ());
      if (w.m_height > 180)
        TEST_ALMOST_EQUAL_ABS(dial->m_out.m_target.x, beside.x, 0.01, ());
      else
        TEST_LESS(dial->m_out.m_target.x, beside.x, ());
      if (position)
        TEST_GREATER_OR_EQUAL(position->Length(dial->m_out.m_circle), 14 + kOwnMarkPoints, (w.m_width, form));
    }
  }
}
// The crown's steps are not seen: the rest falls evenly and is gone soon.
UNIT_TEST(NavigationScreen_GlideZoom)
{
  double shown = 16;
  int frames = 0;
  for (; shown != 15; ++frames)
  {
    double const next = GlideZoom(shown, 15, 1.0 / 60);
    TEST_LESS(next, shown, (frames));
    TEST_GREATER_OR_EQUAL(next, 15, (frames));
    shown = next;
  }
  TEST_LESS(frames, 25, ());
  // The same whatever the frames' rate.
  TEST_ALMOST_EQUAL_ABS(GlideZoom(GlideZoom(16, 15, 0.02), 15, 0.05), GlideZoom(16, 15, 0.07), 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GlideZoom(16, 15, 0.07), 15.368, 1e-3, ());
  TEST_EQUAL(GlideZoom(15, 15, 0.01), 15, ());
  TEST_EQUAL(GlideZoom(14, 15, 10), 15, ());
}

// Turned by steps of 0.1 at 30 a second, the map changes its scale by no more than 4 % a frame.
UNIT_TEST(NavigationScreen_GlideZoomEvenly)
{
  double target = 16, shown = 16;
  for (int frame = 0; frame < 60; ++frame)
  {
    if (frame % 2 == 0)
      target -= 0.1;
    double const next = GlideZoom(shown, target, 1.0 / 60);
    TEST_LESS(std::exp2(shown - next), 1.04, (frame));
    shown = next;
  }
}

UNIT_TEST(NavigationScreen_FrameZoom)
{
  // At rest and zooming in it is the shown one.
  TEST_EQUAL(GetFrameZoom(15, 15, {}), 15, ());
  TEST_EQUAL(GetFrameZoom(15.3, 16, 15), 15.3, ());
  // Zooming out it is ahead, a level at most, not past the end.
  TEST_EQUAL(GetFrameZoom(16, 15, 16), 15, ());
  TEST_EQUAL(GetFrameZoom(16, 12, 16), 15, ());
  TEST_EQUAL(GetFrameZoom(16, 12, {}), 15, ());
  // The last one is ahead enough.
  TEST_EQUAL(GetFrameZoom(15.8, 12, 15), 15, ());
  TEST_EQUAL(GetFrameZoom(15.4, 12, 15), 14.4, ());
  TEST_EQUAL(GetFrameZoom(12.2, 12, 12), 12, ());
  // It went farther out than now asked.
  TEST_EQUAL(GetFrameZoom(12.7, 12.5, 12), 12.5, ());
}
}  // namespace navigation_screen_tests
