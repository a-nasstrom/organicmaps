#include "testing/testing.hpp"

#include "cpu_render/hillshade.hpp"
#include "cpu_render/tile_renderer.hpp"

#include "indexer/classificator_loader.hpp"
#include "indexer/data_source.hpp"

#include "terrain/terrain_data.hpp"
#include "terrain/terrain_serdes.hpp"
#include "terrain/terrain_utils.hpp"

#include "platform/measurement_utils.hpp"
#include "platform/settings.hpp"

#include "coding/point_coding.hpp"

#include "base/scope_guard.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <string>
#include <variant>
#include <vector>

namespace hillshade_tests
{
using namespace cpu_render;

cpu_render::TileKey const kTile{8900, 5900, 14};
cpu_render::TileKey const kFarTile{1112, 737, 11};

// A grid of `nodes` x `nodes` over the tile and around it with the heights of the function of the position:
// x from 0 at the west to 1 at the east, y from 0 at the south to 1 at the north.
terrain::TerrainData MakeTerrain(std::function<double(double x, double y)> const & height, TileKey const & key = kTile,
                                 int nodes = 4)
{
  m2::RectD rect = GetTileRect(key);
  rect.Scale(1.6);
  terrain::RasterPatch patch;
  int const last = nodes - 1;
  for (int i = 0; i < nodes; ++i)
  {
    m2::PointD const p(rect.minX() + rect.SizeX() * i / last, rect.minY() + rect.SizeY() * i / last);
    m2::PointU const u = PointDToPointU(p, terrain::kTerrainCoordBits);
    patch.m_columns.push_back(u.x);
    patch.m_rows.push_back(u.y);
  }
  for (int row = 0; row < nodes; ++row)
    for (int column = 0; column < nodes; ++column)
      patch.m_heights.push_back(static_cast<geometry::Altitude>(height(double(column) / last, double(row) / last)));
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

UNIT_TEST(Hillshade_Strength)
{
  auto const terrain = MakeTerrain([](double x, double) { return 1000 * (1 - x); });
  auto const [fullValue, fullAlpha] = GetMiddle(RenderHillshade(terrain, GetTileRect(kTile), 64));
  auto const [halfValue, halfAlpha] = GetMiddle(RenderHillshade(terrain, GetTileRect(kTile), 64, 0.5));
  TEST_ALMOST_EQUAL_ABS(halfAlpha * 2, fullAlpha, 1, ());
  TEST_EQUAL(halfValue, fullValue, ("Black"));
}

DisplayList RenderTerrain(MapStyle style, std::function<double(double x, double y)> const & height,
                          measurement_utils::Units units = measurement_utils::Units::Metric,
                          TileKey const & key = kTile, int nodes = 4)
{
  auto const before = measurement_utils::GetMeasurementUnits();
  SCOPE_GUARD(restore, [before] { settings::Set(settings::kMeasurementUnits, before); });
  settings::Set(settings::kMeasurementUnits, units);
  classificator::EnsureStyleLoaded(style);
  FrozenDataSource const dataSource;
  TileRenderer::Params params;
  params.m_style = style;
  params.m_readTerrain = [&](m2::RectD const &, int, terrain::TerrainData & data)
  { data = MakeTerrain(height, key, nodes); };
  return TileRenderer(dataSource, params).Render(key);
}

std::vector<LineStyle> GetLines(DisplayList const & list)
{
  std::vector<LineStyle> lines;
  for (auto const & primitive : list.m_geometry)
    if (auto const * line = std::get_if<LinePrimitive>(&primitive))
      lines.push_back(line->m_style);
  return lines;
}

std::set<std::string> GetHeights(DisplayList const & list)
{
  std::set<std::string> heights;
  for (auto const & overlay : list.m_overlays)
    if (overlay.m_kind == OverlayKind::ContourHeight)
      heights.insert(overlay.m_text);
  return heights;
}

// From some 190 m at the west edge of the tile to 810 m at the east one, and from 150 to 850 m with the margin drawn.
double Slope(double x, double)
{
  return 1000 * x;
}

UNIT_TEST(Contours_ByRank)
{
  classificator::Load();
  for (auto const style :
       {MapStyleOutdoorsWatchLight, MapStyleOutdoorsWatchDark, MapStyleOutdoorsNeonBlue, MapStyleOutdoorsRoadster})
  {
    auto const list = RenderTerrain(style, Slope);
    auto const lines = GetLines(list);
    // Each 50 m, of them 200, 400, 600 and 800 m are the index ones.
    TEST_EQUAL(lines.size(), 15, (style));
    auto const [thin, bold] = std::minmax_element(lines.begin(), lines.end(),
                                                  [](auto const & a, auto const & b) { return a.m_width < b.m_width; });
    TEST_LESS(thin->m_width, bold->m_width, (style));
    TEST_LESS(thin->m_color >> 24, bold->m_color >> 24, (style));
    TEST_EQUAL(thin->m_color & 0xFFFFFF, bold->m_color & 0xFFFFFF, (style));
    TEST_EQUAL(std::count_if(lines.begin(), lines.end(), [&](auto const & l) { return l.m_width == bold->m_width; }), 4,
               (style));
    TEST_EQUAL(GetHeights(list), (std::set<std::string>{"200", "400", "600", "800"}), (style));
  }
  // 623 to 2657 feet, each 100.
  auto const feet = RenderTerrain(MapStyleOutdoorsWatchLight, Slope, measurement_utils::Units::Imperial);
  TEST_EQUAL(GetHeights(feet), (std::set<std::string>{"1000′", "1500′", "2000′", "2500′"}), ());
}

// A few pale lines, 2500 m and 10000 feet of them no bolder than the rest and without a height.
UNIT_TEST(Contours_FromAfar)
{
  classificator::Load();
  auto const mountain = [](double x, double) { return 4000 * x; };
  for (auto const style :
       {MapStyleOutdoorsWatchLight, MapStyleOutdoorsWatchDark, MapStyleOutdoorsNeonBlue, MapStyleOutdoorsRoadster})
  {
    // From 600 to 3400 m with the margin drawn, 1970 to 11150 feet.
    for (auto const & [units, count] :
         {std::pair{measurement_utils::Units::Metric, 5}, {measurement_utils::Units::Imperial, 5}})
    {
      auto const list = RenderTerrain(style, mountain, units, kFarTile);
      auto const lines = GetLines(list);
      TEST_EQUAL(lines.size(), count, (style, count));
      for (auto const & line : lines)
        TEST(line.m_width == lines[0].m_width && line.m_color == lines[0].m_color, (style, count));
      TEST(GetHeights(list).empty(), (style, count));
    }
    // Some are index ones from the next zoom on.
    auto const next = GetLines(RenderTerrain(style, mountain, measurement_utils::Units::Metric, {2224, 1474, 12}));
    TEST_EQUAL(next.size(), 15, (style));
    TEST(std::any_of(next.begin(), next.end(), [&](auto const & l) { return l.m_width > next[0].m_width; }), (style));
  }
}

UNIT_TEST(Contours_FewPointsFromAfar)
{
  classificator::Load();
  auto const waves = [](double x, double y) { return 4000 * x + 300 * std::sin(60 * y); };
  double constexpr kFarStep = 3 * 2;  // pixels
  int constexpr kNodes = terrain::kMaxRasterCells + 1;
  // The shortest step of the points, but the last one of a line, which stays wherever it is.
  auto const getShortest = [&](TileKey const & key)
  {
    double shortest = 1000;
    size_t points = 0;
    for (auto const & primitive :
         RenderTerrain(MapStyleOutdoorsWatchLight, waves, measurement_utils::Units::Metric, key, kNodes).m_geometry)
    {
      if (auto const * line = std::get_if<LinePrimitive>(&primitive))
      {
        points += line->m_points.size();
        for (size_t i = 1; i + 1 < line->m_points.size(); ++i)
          shortest = std::min(shortest, line->m_points[i - 1].Length(line->m_points[i]));
      }
    }
    TEST_GREATER(points, 100, (key));
    return shortest;
  };
  TEST_GREATER(getShortest(kFarTile), kFarStep - 0.01, ());
  TEST_LESS(getShortest({2224, 1474, 12}), kFarStep / 2, ());
}

UNIT_TEST(Contours_DepthsAreBlue)
{
  classificator::Load();
  auto const isBlue = [](ColorArgb color) { return (color & 0xFF) > ((color >> 16) & 0xFF) + 0x30; };
  for (auto const style : {MapStyleOutdoorsWatchLight, MapStyleOutdoorsWatchDark})
  {
    for (auto const & line : GetLines(RenderTerrain(style, Slope)))
      TEST(!isBlue(line.m_color), (style));
    auto const depths = GetLines(RenderTerrain(style, [](double x, double y) { return -Slope(x, y); }));
    TEST(!depths.empty(), (style));
    for (auto const & line : depths)
      TEST(isBlue(line.m_color), (style));
  }
}

// With "Outdoors" off the lines are those of the phone.
UNIT_TEST(Contours_OfTheDefaultStyle)
{
  classificator::Load();
  for (auto const style : {MapStyleDefaultLight, MapStyleDefaultDark})
  {
    auto const list = RenderTerrain(style, Slope);
    terrain::IsolinesStyle const isolines(style, kTile.m_zoom, measurement_utils::Units::Metric);
    size_t count = 0;
    std::set<std::string> heights;
    for (int altitude = isolines.GetStep(); altitude < 1000; altitude += isolines.GetStep())
    {
      if (altitude < 150 || altitude > 850)
        continue;
      ++count;
      if (isolines.GetPathTextRule(altitude))
        heights.insert(std::to_string(altitude));
    }
    TEST_EQUAL(GetLines(list).size(), count, (style));
    TEST_EQUAL(GetHeights(list), heights, (style));
  }
}

UNIT_TEST(Terrain_WatchStyles)
{
  classificator::Load();
  auto const dark = RenderTerrain(MapStyleOutdoorsDark, Slope);
  for (auto const style :
       {MapStyleOutdoorsNeonBlue, MapStyleOutdoorsRoadster, MapStyleOutdoorsWatchLight, MapStyleOutdoorsWatchDark})
  {
    auto const list = RenderTerrain(style, Slope);
    TEST_EQUAL(list.m_geometry.size(), dark.m_geometry.size(), (style));
    size_t shades = 0;
    for (size_t i = 0; i < list.m_geometry.size(); ++i)
    {
      if (auto const * shade = std::get_if<ShadePrimitive>(&list.m_geometry[i]))
      {
        ++shades;
        // Weaker on the dark ground of the watch.
        TEST_EQUAL(shade->m_rgba == std::get<ShadePrimitive>(dark.m_geometry[i]).m_rgba,
                   style != MapStyleOutdoorsWatchDark, (style));
      }
      else if (auto const * line = std::get_if<LinePrimitive>(&list.m_geometry[i]))
      {
        TEST_NOT_EQUAL(line->m_style.m_color, std::get<LinePrimitive>(dark.m_geometry[i]).m_style.m_color, (style));
      }
    }
    TEST_EQUAL(shades, 1, (style));
  }
}
}  // namespace hillshade_tests
