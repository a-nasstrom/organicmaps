#include "testing/testing.hpp"

#include "wearable/wearable_framework.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

namespace wearable_framework_tests
{
using namespace wearable;

class FakeMeasurer : public cpu_render::TextMeasurer
{
public:
  m2::PointF Measure(std::string const & text, float fontSize) const override
  {
    return {fontSize * 0.5f * text.size(), fontSize};
  }
};

UNIT_TEST(WearableFramework_ViewportMath)
{
  WearableFramework framework({});
  TEST_EQUAL(framework.GetTileSizePx(), 512, ());

  // At zoom 0 the world is one tile of 512 pixels.
  Viewport const world{{0, 0}, 0, 512, 512};
  TEST(framework.ToScreen(world, {0, 0}).EqualDxDy(m2::PointF(256, 256), 1e-4f), ());
  TEST(framework.ToScreen(world, {-180, 180}).EqualDxDy(m2::PointF(0, 0), 1e-4f), ());

  Viewport const viewport{{27.5, 64.2}, 15.3, 416, 496};
  m2::PointF const px(10, 400);
  m2::PointF const back = framework.ToScreen(viewport, framework.FromScreen(viewport, px));
  TEST_ALMOST_EQUAL_ABS(back.x, px.x, 1e-3f, ());
  TEST_ALMOST_EQUAL_ABS(back.y, px.y, 1e-3f, ());

  TEST_EQUAL(WearableFramework::ClampZoom(0), WearableFramework::kMinZoom, ());
  TEST_EQUAL(WearableFramework::ClampZoom(25), WearableFramework::kMaxZoom, ());
}

UNIT_TEST(WearableFramework_ZoomToFit)
{
  WearableFramework framework({});
  m2::PointD const center = mercator::FromLatLon(53.9, 27.56);
  m2::RectD const rect = mercator::RectByCenterXYAndSizeInMeters(center, 1000);
  double const zoom = framework.GetZoomToFit(rect, 400, 480);
  // The rect fits at this zoom and does not at the next one.
  Viewport viewport{center, zoom, 400, 480};
  m2::RectF const screen(0, 0, 400, 480);
  TEST(screen.IsPointInside(framework.ToScreen(viewport, {rect.minX(), rect.minY()})), (zoom));
  TEST(screen.IsPointInside(framework.ToScreen(viewport, {rect.maxX(), rect.maxY()})), (zoom));
  viewport.m_zoom = zoom + 1;
  TEST(!screen.IsPointInside(framework.ToScreen(viewport, {rect.maxX(), rect.maxY()})), (zoom));

  TEST_EQUAL(framework.GetZoomToFit(m2::RectD(center, center), 400, 480), 16, ());
  TEST_EQUAL(framework.GetZoomToFit(mercator::Bounds::FullRect(), 400, 480), WearableFramework::kMinZoom, ());
}

UNIT_TEST(WearableFramework_VisibleTiles)
{
  WearableFramework framework({});
  // Zoom 15.4 rounds to tile zoom 15, drawn 2^0.4 times bigger.
  Viewport const viewport{{27.5, 64.2}, 15.4, 416, 496};
  auto const tiles = framework.GetVisibleTiles(viewport);
  TEST(!tiles.empty(), ());

  m2::RectF covered;
  for (auto const & tile : tiles)
  {
    TEST_EQUAL(tile.m_key.m_zoom, 15, ());
    TEST_ALMOST_EQUAL_ABS(tile.m_screenRect.SizeX(), 512 * std::exp2(0.4f), 1e-2f, ());
    TEST(tile.m_screenRect.IsIntersect(m2::RectF(0, 0, 416, 496)), (tile.m_key));
    covered.Add(tile.m_screenRect);
  }
  TEST(covered.IsRectInside(m2::RectF(0, 0, 416, 496)), (covered));
}

UNIT_TEST(WearableFramework_RenderAndPlace)
{
  WearableFramework framework({});
  TEST(!framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "missing.mwm")), ());
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  m2::RectD const bounds = framework.GetCountryMapsBounds();
  TEST(!bounds.IsEmptyInterior(), ());
  TEST_GREATER(framework.GetSymbolAtlas().GetSymbolsCount(), 100, ());

  // Central Minsk, where the test map has data.
  m2::PointD const center = mercator::FromLatLon(53.8983673, 27.560646);
  TEST(bounds.IsPointInside(center), ());
  Viewport const viewport{center, 16, 416, 496};
  auto const tiles = framework.GetVisibleTiles(viewport);
  FakeMeasurer const measurer;
  // Tiles that were not rendered yet have no labels.
  TEST(framework.PlaceOverlays(viewport, tiles, measurer).m_texts.empty(), ());

  for (auto const & tile : tiles)
    TEST(framework.RenderTile(tile.m_key).m_overlays.empty(), ("Overlays stay in the framework"));
  auto const placed = framework.PlaceOverlays(viewport, tiles, measurer);
  TEST(!placed.m_texts.empty() || !placed.m_symbols.empty(), ());
  for (auto const & symbol : placed.m_symbols)
    TEST(framework.GetSymbolAtlas().Find(symbol.m_name), (symbol.m_name));
  for (auto const & text : placed.m_texts)
    TEST(m2::RectF(0, 0, 416, 496).IsPointInside(text.m_center), (text.m_text, text.m_center));

  // A bookmark in the center wins over the map labels there.
  framework.GetUserLayer().SetTracksAndBookmarks({}, {{center, 0xFFFF0000, "Bookmark"}});
  auto const user = framework.GetUserFrame(viewport);
  TEST_EQUAL(user.m_marks.size(), 1, ());
  TEST(user.m_marks[0].m_center.EqualDxDy({208, 248}, 1e-2f), (user.m_marks[0].m_center));
  auto const withUser = framework.PlaceOverlays(viewport, tiles, measurer, user.m_labels);
  TEST(!withUser.m_texts.empty(), ());
  TEST_EQUAL(withUser.m_texts.front().m_text, "Bookmark", ());
}

UNIT_TEST(WearableFramework_DeregisterMap)
{
  WearableFramework framework({});
  std::string const path = base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm");
  TEST(framework.RegisterMap(path), ());
  TEST(!framework.GetCountryMapsBounds().IsEmptyInterior(), ());
  auto const versions = framework.GetMapVersions();
  TEST_EQUAL(versions.size(), 1, ());
  TEST_GREATER(versions.at("minsk-pass"), 100000, ("YYMMDD"));
  TEST(framework.DeregisterMap(path), ());
  TEST(framework.GetCountryMapsBounds().IsEmptyInterior(), ());
  TEST(!framework.DeregisterMap(path), ());
  TEST(framework.RegisterMap(path), ());
}
}  // namespace wearable_framework_tests
