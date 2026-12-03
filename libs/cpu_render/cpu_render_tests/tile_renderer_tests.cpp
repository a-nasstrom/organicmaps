#include "testing/testing.hpp"

#include "cpu_render/tile_renderer.hpp"

#include "indexer/classificator_loader.hpp"
#include "indexer/data_source.hpp"
#include "indexer/map_style_reader.hpp"

#include "platform/local_country_file.hpp"

#include "geometry/mercator.hpp"

#include <cmath>
#include <numbers>
#include <variant>

namespace tile_renderer_tests
{
using namespace cpu_render;

class TileRendererTest
{
public:
  TileRendererTest()
  {
    classificator::Load();
    GetStyleReader().SetCurrentStyle(MapStyleDefaultLight);
    classificator::EnsureStyleLoaded(MapStyleDefaultLight);
    auto const [id, result] = m_dataSource.RegisterMap(platform::LocalCountryFile::MakeForTesting("minsk-pass"));
    TEST_EQUAL(result, MwmSet::RegResult::Success, ());
  }

protected:
  static TileKey TileAt(m2::PointD const & pt, int zoom)
  {
    double const size = mercator::Bounds::kRangeX / (1 << zoom);
    return {static_cast<int>((pt.x - mercator::Bounds::kMinX) / size),
            static_cast<int>((mercator::Bounds::kMaxY - pt.y) / size), zoom};
  }

  // Central Minsk: the test map has buildings, roads and POIs there.
  m2::PointD const m_cityCenter = mercator::FromLatLon(53.8983673, 27.560646);
  FrozenDataSource m_dataSource;
};

UNIT_TEST(TileRenderer_TileRect)
{
  TEST_EQUAL(GetTileRect({0, 0, 0}), mercator::Bounds::FullRect(), ());
  // y grows to the south.
  TEST_EQUAL(GetTileRect({1, 0, 1}), m2::RectD(0, 0, 180, 180), ());
  TEST_EQUAL(GetTileRect({0, 1, 1}), m2::RectD(-180, -180, 0, 0), ());
}

UNIT_CLASS_TEST(TileRendererTest, TileRenderer_City)
{
  TileRenderer::Params params;
  params.m_visualScale = 2;
  TileRenderer const renderer(m_dataSource, params);
  TEST_EQUAL(renderer.GetTileSizePx(), 512, ());

  DisplayList const list = renderer.Render(TileAt(m_cityCenter, 17));
  TEST_EQUAL(list.m_tileSizePx, 512, ());
  TEST_EQUAL(list.m_backgroundColor >> 24, 0xFF, ("Background must be opaque"));
  TEST(!list.m_geometry.empty(), ());
  TEST(!list.m_overlays.empty(), ());

  size_t areas = 0, outlinedAreas = 0, lines = 0;
  for (auto const & primitive : list.m_geometry)
  {
    if (auto const * area = std::get_if<AreaPrimitive>(&primitive))
    {
      ++areas;
      TEST(!area->m_triangles.empty(), ());
      TEST_EQUAL(area->m_triangles.size() % 3, 0, ());
      TEST_EQUAL(area->m_outlineSegments.size() % 2, 0, ());
      if (!area->m_outlineSegments.empty())
        ++outlinedAreas;
    }
    else
    {
      auto const & line = std::get<LinePrimitive>(primitive);
      ++lines;
      TEST_GREATER_OR_EQUAL(line.m_points.size(), 2, ());
      TEST_GREATER_OR_EQUAL(line.m_style.m_width, 1.0f, ());
      TEST_NOT_EQUAL(line.m_style.m_color >> 24, 0, ("Invisible line"));
    }
  }
  TEST_GREATER(areas, 0, ());
  TEST_GREATER(lines, 0, ());
  TEST_GREATER(outlinedAreas, 0, ("Buildings are outlined at z17"));

  for (auto const & overlay : list.m_overlays)
  {
    TEST(overlay.m_position.x >= 0 && overlay.m_position.x < 512, (overlay.m_position));
    TEST(overlay.m_position.y >= 0 && overlay.m_position.y < 512, (overlay.m_position));
    TEST(!overlay.m_symbol.empty() || !overlay.m_text.empty(), ());
    if (!overlay.m_text.empty())
      TEST_GREATER_OR_EQUAL(overlay.m_textStyle.m_fontSize, 8.0f, ());
    if (overlay.m_isPathText)
      TEST(std::abs(overlay.m_angle) <= std::numbers::pi / 2 + 1e-5, (overlay.m_angle));
  }
}

UNIT_CLASS_TEST(TileRendererTest, TileRenderer_EmptyTile)
{
  TileRenderer const renderer(m_dataSource, {});
  // Far from the map: only the background.
  DisplayList const list = renderer.Render(TileAt(mercator::FromLatLon(-40, -120), 14));
  TEST(list.m_geometry.empty(), ());
  TEST(list.m_overlays.empty(), ());
  TEST_NOT_EQUAL(list.m_backgroundColor, 0, ());
}

UNIT_CLASS_TEST(TileRendererTest, TileRenderer_VisualScale)
{
  TileRenderer::Params params;
  params.m_visualScale = 1;
  TileRenderer const small(m_dataSource, params);
  params.m_visualScale = 2;
  TileRenderer const big(m_dataSource, params);

  TileKey const key = TileAt(m_cityCenter, 16);
  DisplayList const smallList = small.Render(key);
  DisplayList const bigList = big.Render(key);
  TEST_EQUAL(smallList.m_geometry.size(), bigList.m_geometry.size(), ());
  for (size_t i = 0; i < smallList.m_geometry.size(); ++i)
  {
    auto const * smallLine = std::get_if<LinePrimitive>(&smallList.m_geometry[i]);
    if (!smallLine)
      continue;
    auto const & bigLine = std::get<LinePrimitive>(bigList.m_geometry[i]);
    // Widths scale, except for the 1 pixel minimum.
    if (smallLine->m_style.m_width > 1)
      TEST_ALMOST_EQUAL_ABS(bigLine.m_style.m_width, smallLine->m_style.m_width * 2, 1e-3f, ());
    TEST_ALMOST_EQUAL_ABS(bigLine.m_points.front().x, smallLine->m_points.front().x * 2, 1e-2f, ());
    TEST_ALMOST_EQUAL_ABS(bigLine.m_points.front().y, smallLine->m_points.front().y * 2, 1e-2f, ());
  }
}
}  // namespace tile_renderer_tests
