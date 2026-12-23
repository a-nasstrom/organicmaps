#include "testing/testing.hpp"

#include "cpu_render/hillshade.hpp"
#include "cpu_render/tile_renderer.hpp"

#include "indexer/classificator_loader.hpp"
#include "indexer/data_source.hpp"

#include "terrain/terrain_data.hpp"

#include "coding/point_coding.hpp"

#include <functional>
#include <variant>

namespace hillshade_tests
{
using namespace cpu_render;

cpu_render::TileKey const kTile{8900, 5900, 14};

// A grid of 4 x 4 nodes over the tile and around it with the heights of the function of the position:
// x from 0 at the west to 1 at the east, y from 0 at the south to 1 at the north.
terrain::TerrainData MakeTerrain(std::function<double(double x, double y)> const & height)
{
  m2::RectD rect = GetTileRect(kTile);
  rect.Scale(1.6);
  terrain::RasterPatch patch;
  for (int i = 0; i < 4; ++i)
  {
    m2::PointD const p(rect.minX() + rect.SizeX() * i / 3, rect.minY() + rect.SizeY() * i / 3);
    m2::PointU const u = PointDToPointU(p, terrain::kTerrainCoordBits);
    patch.m_columns.push_back(u.x);
    patch.m_rows.push_back(u.y);
  }
  for (int row = 0; row < 4; ++row)
    for (int column = 0; column < 4; ++column)
      patch.m_heights.push_back(static_cast<geometry::Altitude>(height(column / 3.0, row / 3.0)));
  terrain::TerrainData data;
  data.m_rasterPatches.push_back(std::move(patch));
  return data;
}

// The premultiplied gray value and alpha of the middle pixel.
std::pair<int, int> GetMiddle(ShadePrimitive const & shade)
{
  size_t const offset = (size_t{shade.m_height} / 2 * shade.m_width + shade.m_width / 2) * 4;
  return {shade.m_rgba[offset], shade.m_rgba[offset + 3]};
}

UNIT_TEST(Hillshade_SlopesTowardsAndAwayFromTheLight)
{
  // Some 3.6 km across: 1000 m of climb is a steep slope.
  auto const west = RenderHillshade(MakeTerrain([](double x, double) { return 1000 * x; }), GetTileRect(kTile), 64);
  TEST_EQUAL(west.m_width, 64, ());
  TEST_EQUAL(west.m_rgba.size(), 64 * 64 * 4, ());
  // Facing the light from the north-west: a white highlight.
  auto const [westValue, westAlpha] = GetMiddle(west);
  TEST_GREATER(westAlpha, 0, ());
  TEST_EQUAL(westValue, westAlpha, ());

  // Facing away: a black shadow, stronger than the highlight as on the phone.
  auto const east =
      RenderHillshade(MakeTerrain([](double x, double) { return 1000 * (1 - x); }), GetTileRect(kTile), 64);
  auto const [eastValue, eastAlpha] = GetMiddle(east);
  TEST_EQUAL(eastValue, 0, ());
  TEST_GREATER(eastAlpha, westAlpha, ());
}

UNIT_TEST(Hillshade_FlatAndEmpty)
{
  TEST(RenderHillshade(MakeTerrain([](double, double) { return 300; }), GetTileRect(kTile), 64).m_rgba.empty(), ());
  TEST(RenderHillshade(terrain::TerrainData(), GetTileRect(kTile), 64).m_rgba.empty(), ());
}

UNIT_TEST(Terrain_WatchStyles)
{
  classificator::Load();
  FrozenDataSource const dataSource;
  auto const render = [&](MapStyle style)
  {
    classificator::EnsureStyleLoaded(style);
    TileRenderer::Params params;
    params.m_style = style;
    params.m_readTerrain = [](m2::RectD const &, int, terrain::TerrainData & data)
    { data = MakeTerrain([](double x, double) { return 1000 * x; }); };
    return TileRenderer(dataSource, params).Render(kTile);
  };

  auto const dark = render(MapStyleOutdoorsDark);
  for (auto const style : {MapStyleOutdoorsNeonBlue, MapStyleOutdoorsRoadster})
  {
    auto const list = render(style);
    TEST_EQUAL(list.m_geometry.size(), dark.m_geometry.size(), (style));
    size_t shades = 0, contours = 0;
    for (size_t i = 0; i < list.m_geometry.size(); ++i)
    {
      if (std::holds_alternative<ShadePrimitive>(list.m_geometry[i]))
        ++shades;
      else if (auto const * line = std::get_if<LinePrimitive>(&list.m_geometry[i]))
      {
        ++contours;
        TEST_NOT_EQUAL(line->m_style.m_color, std::get<LinePrimitive>(dark.m_geometry[i]).m_style.m_color, (style));
      }
    }
    TEST_EQUAL(shades, 1, (style));
    TEST_GREATER(contours, 0, (style));
  }
}
}  // namespace hillshade_tests
