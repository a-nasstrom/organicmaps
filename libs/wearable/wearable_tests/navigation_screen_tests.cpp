#include "testing/testing.hpp"

#include "wearable/navigation_screen.hpp"

#include "geometry/mercator.hpp"

#include <cmath>

namespace navigation_screen_tests
{
using namespace wearable::screen;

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

UNIT_TEST(NavigationScreen_NoticeOverTurn)
{
  TEST(MayNoticeOverTurn(151), ());
  TEST(!MayNoticeOverTurn(150), ());
  TEST(!MayNoticeOverTurn(20), ());
  // No turn known: nothing to cover.
  TEST(MayNoticeOverTurn(-1), ());
}

// Where the point is on the screen with the camera, as the watches draw it (north up).
m2::PointD OnScreen(ms::LatLon const & point, Camera const & camera, m2::RectD const & screen, double tileSizePx)
{
  double const pxPerUnit = tileSizePx * std::exp2(camera.m_zoom) / mercator::Bounds::kRangeX;
  m2::PointD const p = mercator::FromLatLon(point);
  m2::PointD const c = mercator::FromLatLon(camera.m_center);
  return {screen.Center().x + (p.x - c.x) * pxPerUnit, screen.Center().y - (p.y - c.y) * pxPerUnit};
}

UNIT_TEST(NavigationScreen_FreeArea)
{
  m2::RectD const screen(0, 0, 200, 240);
  // At 2 px a point the marks keep 28 px from the edges.
  TEST_EQUAL(GetFreeArea(screen, false /* isRound */, {}, 2), m2::RectD(28, 28, 172, 212), ());
  // A density that makes the margin 10 px.
  double constexpr kTenPx = 10.0 / kMarkMarginPoints;

  // The bottom bar takes the bottom, the menu the top left, the zoom buttons on the right what is beside them.
  m2::RectD const bar(0, 200, 200, 240);
  m2::RectD const menu(0, 0, 40, 40);
  m2::RectD const zoom(170, 90, 200, 150);
  auto const free = GetFreeArea(screen, false, {zoom, menu, bar}, kTenPx);
  TEST_EQUAL(free, m2::RectD(10, 50, 160, 190), ());
  for (auto const & control : {bar, menu, zoom})
    TEST(!free.IsIntersect(m2::Inflate(control, 9.0, 9.0)), (control, free));

  // A control off the free area cuts nothing.
  TEST_EQUAL(GetFreeArea(screen, false, {m2::RectD(-50, -50, -10, -10)}, 0), screen, ());
  // One over the whole screen leaves it as it is.
  TEST_EQUAL(GetFreeArea(screen, false, {m2::RectD(-10, -10, 210, 250)}, 0), screen, ());
}

UNIT_TEST(NavigationScreen_FreeAreaRound)
{
  // The square inside the circle; the menu on the rim at the top left only cuts what of it is under the menu.
  m2::RectD const screen(0, 0, 200, 200);
  double const half = 100 / std::sqrt(2.0);
  auto const square = GetFreeArea(screen, true /* isRound */, {}, 0);
  TEST_ALMOST_EQUAL_ABS(square.minX(), 100 - half, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(square.maxY(), 100 + half, 1e-9, ());

  m2::RectD const menu(25, 25, 55, 55);
  auto const free = GetFreeArea(screen, true, {menu}, 0);
  TEST(!free.IsIntersect(m2::Inflate(menu, -0.1, -0.1)), (free));
  TEST(free.IsPointInside(screen.Center()), (free));
  TEST_GREATER(free.SizeX() * free.SizeY(), 0.7 * square.SizeX() * square.SizeY(), ());
}

UNIT_TEST(NavigationScreen_FitIntoFreeArea)
{
  m2::RectD const screen(0, 0, 200, 240);
  m2::RectD const free(10, 50, 160, 190);
  double constexpr kTile = 256;
  ms::LatLon const southWest(46.60, 14.28), northEast(46.64, 14.33);
  auto const camera = FitIntoFreeArea(southWest, northEast, free, screen, kTile);
  // Both ends inside the free area, and the area as large as fits: one side spans it.
  auto const sw = OnScreen(southWest, camera, screen, kTile);
  auto const ne = OnScreen(northEast, camera, screen, kTile);
  auto const inside = m2::Inflate(free, 1e-6, 1e-6);
  TEST(inside.IsPointInside(sw), (sw));
  TEST(inside.IsPointInside(ne), (ne));
  bool const spansX = std::abs(ne.x - sw.x - free.SizeX()) < 1e-6;
  bool const spansY = std::abs(sw.y - ne.y - free.SizeY()) < 1e-6;
  TEST(spansX || spansY, (sw, ne));

  // A point at the largest zoom, in the free area's middle.
  auto const point = FitIntoFreeArea(southWest, southWest, free, screen, kTile);
  TEST_EQUAL(point.m_zoom, kFitMaxZoom, ());
  auto const shown = OnScreen(southWest, point, screen, kTile);
  TEST_ALMOST_EQUAL_ABS(shown.x, free.Center().x, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(shown.y, free.Center().y, 1e-6, ());
}

UNIT_TEST(NavigationScreen_MoveIntoFreeArea)
{
  m2::RectD const free(10, 50, 160, 190);
  // A pin already clear of the controls stays where it was dropped.
  TEST_EQUAL(GetMoveIntoFreeArea({100, 100}, free), m2::PointD::Zero(), ());
  // Under the card at the bottom: to the free area's middle.
  TEST_EQUAL(GetMoveIntoFreeArea({100, 220}, free), m2::PointD(-15, -100), ());
}
}  // namespace navigation_screen_tests
