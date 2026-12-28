#include "testing/testing.hpp"

#include "cpu_render/outdoor_places.hpp"
#include "cpu_render/tile_renderer.hpp"

#include "indexer/classificator.hpp"
#include "indexer/classificator_loader.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/map_style_reader.hpp"

#include "platform/local_country_file.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <variant>
#include <vector>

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

UNIT_CLASS_TEST(TileRendererTest, TileRenderer_OverlayKinds)
{
  TileRenderer::Params params;
  params.m_visualScale = 2;
  TileRenderer const renderer(m_dataSource, params);
  std::map<OverlayKind, size_t> counts;
  for (int const zoom : {13, 17, 18})
  {
    auto const center = TileAt(m_cityCenter, zoom);
    for (int dx = -2; dx <= 2; ++dx)
    {
      for (int dy = -2; dy <= 2; ++dy)
      {
        auto const list = renderer.Render({center.m_x + dx, center.m_y + dy, zoom});
        for (auto const & overlay : list.m_overlays)
        {
          ++counts[overlay.m_kind];
          TEST_EQUAL(overlay.m_isPathText, overlay.m_kind == OverlayKind::Way, (overlay.m_text));
          TEST_EQUAL(overlay.m_form, OverlayForm::Plain, (overlay.m_text));
          if (overlay.m_kind == OverlayKind::HouseNumber)
            TEST(overlay.m_symbol.empty(), (overlay.m_text));
        }
      }
    }
  }
  for (auto const kind : {OverlayKind::Other, OverlayKind::Way, OverlayKind::HouseNumber, OverlayKind::Place})
    TEST_GREATER(counts[kind], 0, (kind, counts));
}

UNIT_TEST(OutdoorPlaces_ByTypes)
{
  classificator::Load();
  auto const get = [](std::vector<base::StringIL> const & paths)
  {
    feature::TypesHolder types;
    for (auto const & path : paths)
      types.Add(classif().GetTypeByPath(path));
    return GetOutdoorPlace(types);
  };
  TEST_EQUAL(get({{"natural", "spring"}}), OutdoorPlace::Water, ());
  TEST_EQUAL(get({{"amenity", "drinking_water"}}), OutdoorPlace::Water, ());
  TEST_EQUAL(get({{"amenity", "toilets"}}), OutdoorPlace::Toilets, ());
  TEST_EQUAL(get({{"amenity", "shelter"}}), OutdoorPlace::Shelter, ());
  TEST_EQUAL(get({{"amenity", "shelter", "basic_hut"}}), OutdoorPlace::Hut, ());
  TEST_EQUAL(get({{"tourism", "alpine_hut"}}), OutdoorPlace::Hut, ());
  TEST_EQUAL(get({{"natural", "peak"}}), OutdoorPlace::Peak, ());
  TEST_EQUAL(get({{"natural", "volcano"}}), OutdoorPlace::Peak, ());
  TEST_EQUAL(get({{"natural", "volcano", "active"}}), OutdoorPlace::Peak, ());
  TEST(!get({{"amenity", "cafe"}}), ());
  // A stop's shelter.
  TEST(!get({{"amenity", "shelter", "public_transport"}}), ());
  TEST(!get({{"amenity", "shelter"}, {"highway", "bus_stop"}}), ());
}

UNIT_TEST(OutdoorPlaces_Passes)
{
  classificator::Load();
  auto const get = [](std::vector<base::StringIL> const & paths)
  {
    feature::TypesHolder types;
    for (auto const & path : paths)
      types.Add(classif().GetTypeByPath(path));
    return types;
  };
  TEST(IsPass(get({{"mountain_pass"}})), ());
  TEST(IsPass(get({{"natural", "saddle"}})), ());
  TEST(IsPass(get({{"tourism", "viewpoint"}, {"natural", "saddle"}})), ());
  TEST(!IsPass(get({{"natural", "peak"}})), ());
  // Not among the places ahead on a route.
  TEST(!GetOutdoorPlace(get({{"mountain_pass"}})), ());
  TEST(!GetOutdoorPlace(get({{"natural", "saddle"}})), ());
}

UNIT_TEST(OutdoorPlaces_Paths)
{
  classificator::Load();
  auto const isPath = [](base::StringIL const & path)
  {
    feature::TypesHolder types;
    types.Add(classif().GetTypeByPath(path));
    return IsPath(types);
  };
  TEST(isPath({"highway", "path"}), ());
  TEST(isPath({"highway", "path", "bridge"}), ());
  TEST(isPath({"highway", "track"}), ());
  TEST(isPath({"highway", "footway"}), ());
  TEST(isPath({"highway", "steps"}), ());
  // Streets, cycleways and other dashed lines stay on the map from afar.
  TEST(!isPath({"highway", "residential"}), ());
  TEST(!isPath({"highway", "pedestrian"}), ());
  TEST(!isPath({"highway", "cycleway"}), ());
  TEST(!isPath({"highway", "primary", "tunnel"}), ());
  TEST(!isPath({"route", "ferry"}), ());
  TEST(!isPath({"railway", "rail"}), ());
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

// The colors of the lines, sorted.
std::vector<ColorArgb> GetLineColors(DisplayList const & list)
{
  std::vector<ColorArgb> colors;
  for (auto const & primitive : list.m_geometry)
    if (auto const * line = std::get_if<LinePrimitive>(&primitive))
      colors.push_back(line->m_style.m_color);
  std::sort(colors.begin(), colors.end());
  return colors;
}

// Paths and tracks are drawn from zoom 13 on: from afar their dashes are noise.
UNIT_CLASS_TEST(TileRendererTest, TileRenderer_NoPathsFromAfar)
{
  classificator::EnsureStyleLoaded(MapStyleOutdoorsLight);
  TileRenderer::Params params;
  params.m_visualScale = 2;
  params.m_style = MapStyleOutdoorsLight;
  TileRenderer const renderer(m_dataSource, params);
  auto const countLines = [&](int zoom, std::vector<float> const & dashes)
  {
    auto const center = TileAt(m_cityCenter, zoom);
    size_t count = 0;
    for (int dx = -1; dx <= 1; ++dx)
      for (int dy = -1; dy <= 1; ++dy)
        for (auto const & primitive : renderer.Render({center.m_x + dx, center.m_y + dy, zoom}).m_geometry)
          if (auto const * line = std::get_if<LinePrimitive>(&primitive))
            count += line->m_style.m_dashes == dashes;
    return count;
  };
  // Of a track and of a path in Roads.mapcss, on a 2x screen.
  TEST_GREATER(countLines(13, {14, 6}), 0, ());
  TEST_EQUAL(countLines(12, {12, 5}), 0, ());
  TEST_EQUAL(countLines(12, {7, 4}), 0, ());
  // Streets stay.
  TEST_GREATER(countLines(12, {}), 0, ());
}

UNIT_CLASS_TEST(TileRendererTest, TileRenderer_WatchStyles)
{
  auto const render = [this](MapStyle style, bool trails, int zoom)
  {
    classificator::EnsureStyleLoaded(style);
    TileRenderer::Params params;
    params.m_style = style;
    params.m_relations.hiking = params.m_relations.cycling = trails;
    params.m_relations.dark = true;
    return TileRenderer(m_dataSource, params).Render(TileAt(m_cityCenter, zoom));
  };

  size_t stripes = 0;
  for (int const zoom : {12, 14, 17})
  {
    auto const dark = render(MapStyleOutdoorsDark, true /* trails */, zoom);
    for (auto const style : {MapStyleOutdoorsNeonBlue, MapStyleOutdoorsRoadster})
    {
      auto const list = render(style, true /* trails */, zoom);
      TEST_EQUAL(list.m_geometry.size(), dark.m_geometry.size(), (style, zoom));
      TEST_EQUAL(list.m_overlays.size(), dark.m_overlays.size(), (style, zoom));
      TEST_NOT_EQUAL(list.m_backgroundColor, dark.m_backgroundColor, (style, zoom));

      // The roads under the trails keep the colors of the style: the trails only add their stripes.
      auto const roads = GetLineColors(render(style, false /* trails */, zoom));
      auto const all = GetLineColors(list);
      TEST(std::includes(all.begin(), all.end(), roads.begin(), roads.end()), (style, zoom));
      stripes += all.size() - roads.size();
    }
  }
  TEST_GREATER(stripes, 0, ("The test map has trails here"));
}

UNIT_TEST(TileRenderer_OffsetPolyline)
{
  // A straight line going east moves down: to the right of its direction on the screen.
  auto const straight = OffsetPolyline({{0, 0}, {10, 0}, {20, 0}}, 3);
  TEST_EQUAL(straight.size(), 3, ());
  for (auto const & p : straight)
    TEST_ALMOST_EQUAL_ABS(p.y, 3.0f, 1e-4f, ());

  // A right angle keeps its corner on the miter, at the same distance from both legs.
  auto const corner = OffsetPolyline({{0, 0}, {10, 0}, {10, 10}}, -2);
  TEST_EQUAL(corner.size(), 3, ());
  TEST_ALMOST_EQUAL_ABS(corner[1].x, 12.0f, 1e-4f, ());
  TEST_ALMOST_EQUAL_ABS(corner[1].y, -2.0f, 1e-4f, ());

  // A sharp corner: outside the turn it is cut instead of a long spike; inside, one point at the clamped
  // miter instead of two that cross. The line turns back down, to its right.
  auto const outer = OffsetPolyline({{0, 0}, {10, 0}, {0, 1}}, -2);
  TEST_EQUAL(outer.size(), 4, ());
  for (auto const & p : outer)
    TEST_LESS(p.x, 13.0f, ());
  auto const inner = OffsetPolyline({{0, 0}, {10, 0}, {0, 1}}, 2);
  TEST_EQUAL(inner.size(), 3, ());
  TEST_LESS(inner[1].x, 10.0f, ());
  // A U-turn has no bisector: a bevel.
  TEST_EQUAL(OffsetPolyline({{0, 0}, {10, 0}, {0, 0}}, 2).size(), 4, ());
}
}  // namespace tile_renderer_tests
