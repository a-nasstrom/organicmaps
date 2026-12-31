#include "testing/testing.hpp"

#include "cpu_render/outdoor_places.hpp"
#include "cpu_render/tile_renderer.hpp"

#include "indexer/classificator.hpp"
#include "indexer/classificator_loader.hpp"
#include "indexer/data_source.hpp"
#include "indexer/drawing_rules.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/map_style_reader.hpp"

#include "platform/local_country_file.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <utility>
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
  // None to rest in.
  TEST(!get({{"amenity", "shelter", "bomb_shelter"}}), ());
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

// The color of the lines of a road's type, opaque.
ColorArgb GetRoadColor(MapStyle style, int zoom, char const * way)
{
  auto const & c = classif(style);
  drule::KeysT keys;
  c.GetObject(c.GetTypeByPath({"highway", way}))->GetSuitable(zoom, feature::GeomType::Line, keys);
  for (auto const & key : keys)
    if (key.m_type == drule::line)
      return 0xFF000000 | drule::GetRules(style).Find(key)->GetLine()->color;
  return 0;
}

size_t CountLines(DisplayList const & list, ColorArgb color)
{
  auto const colors = GetLineColors(list);
  return std::count_if(colors.begin(), colors.end(), [&](ColorArgb c) { return (c | 0xFF000000) == color; });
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

// The phone's and the watches' own.
MapStyle constexpr kOutdoorStyles[] = {MapStyleOutdoorsLight,    MapStyleOutdoorsDark,       MapStyleOutdoorsNeonBlue,
                                       MapStyleOutdoorsRoadster, MapStyleOutdoorsWatchLight, MapStyleOutdoorsWatchDark};

LineLayerPrimitive const * GetTrails(DisplayList const & list)
{
  LineLayerPrimitive const * trails = nullptr;
  for (auto const & primitive : list.m_geometry)
    if (auto const * layer = std::get_if<LineLayerPrimitive>(&primitive))
    {
      TEST(!trails, ("One layer for a tile"));
      trails = layer;
    }
  return trails;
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

  size_t trails = 0;
  for (int const zoom : {12, 14, 17, 18})
  {
    auto const dark = render(MapStyleOutdoorsDark, true /* trails */, zoom);
    for (auto const style :
         {MapStyleOutdoorsNeonBlue, MapStyleOutdoorsRoadster, MapStyleOutdoorsWatchLight, MapStyleOutdoorsWatchDark})
    {
      auto const list = render(style, true /* trails */, zoom);
      TEST_EQUAL(list.m_geometry.size(), dark.m_geometry.size(), (style, zoom));
      // Numbers of houses are shown from zoom 18 on.
      if (zoom == 17)
        TEST_LESS(list.m_overlays.size(), dark.m_overlays.size(), (style));
      else
        TEST_EQUAL(list.m_overlays.size(), dark.m_overlays.size(), (style, zoom));
      TEST_NOT_EQUAL(list.m_backgroundColor, dark.m_backgroundColor, (style, zoom));

      // The roads over the trails keep the colors of the style, but the cycleways; of a path only the alpha may change.
      auto roads = GetLineColors(render(style, false /* trails */, zoom));
      std::erase_if(roads, [cycleway = GetRoadColor(style, zoom, "cycleway")](ColorArgb c)
      { return (c | 0xFF000000) == cycleway; });
      auto all = GetLineColors(list);
      for (auto * colors : {&roads, &all})
      {
        for (auto & color : *colors)
          color |= 0xFF000000;
        std::sort(colors->begin(), colors->end());
      }
      TEST(std::includes(all.begin(), all.end(), roads.begin(), roads.end()), (style, zoom));
      trails += GetTrails(list) != nullptr;
    }
  }
  TEST_GREATER(trails, 0, ("The test map has trails here"));
}

UNIT_TEST(TileRenderer_TrailColor)
{
  using Type = feature::RouteRelationBase::Type;
  auto constexpr kNone = feature::RouteRelationBase::kEmptyColor;
  TEST_EQUAL(GetTrailColor(Type::Hiking, dp::Color(255, 0, 0)), dp::Color(255, 0, 0), ());
  // On foot and by bicycle are told apart where the map has no color.
  TEST_EQUAL(GetTrailColor(Type::Hiking, kNone), GetTrailColor(Type::Foot, kNone), ());
  TEST_EQUAL(GetTrailColor(Type::Bicycle, kNone), GetTrailColor(Type::MTB, kNone), ());
  TEST_NOT_EQUAL(GetTrailColor(Type::Hiking, kNone), GetTrailColor(Type::Bicycle, kNone), ());
}

UNIT_TEST(TileRenderer_SoftenTrailColor)
{
  dp::Color const red(255, 0, 0), yellow(255, 255, 0), blue(0, 0, 255);
  auto const soft = [](dp::Color color, MapStyle style) { return dp::Color2HSL(SoftenTrailColor(color, style)); };
  for (auto const style : kOutdoorStyles)
  {
    TEST_ALMOST_EQUAL_ABS(soft(red, style).s, 0.65f, 0.02f, (style));
    // Where the map around is of the same color, the trail's stays stronger.
    TEST_ALMOST_EQUAL_ABS(soft(yellow, style).s, 0.85f, 0.02f, (style));
    TEST_ALMOST_EQUAL_ABS(soft(blue, style).s, style == MapStyleOutdoorsNeonBlue ? 0.85f : 0.65f, 0.02f, (style));
  }
  TEST_GREATER(soft(red, MapStyleOutdoorsRoadster).l, soft(red, MapStyleOutdoorsDark).l + 0.05f, ());
}

UNIT_CLASS_TEST(TileRendererTest, TileRenderer_Trails)
{
  classificator::EnsureStyleLoaded(MapStyleOutdoorsLight);
  TileRenderer::Params params;
  params.m_visualScale = 2;
  params.m_style = MapStyleOutdoorsLight;
  TileRenderer const plain(m_dataSource, params);
  params.m_relations.hiking = params.m_relations.cycling = true;
  TileRenderer const renderer(m_dataSource, params);
  // Thinner from afar.
  for (auto const & [zoom, minWidth] : {std::pair{12, 2.6f}, {13, 3.2f}, {14, 3.6f}, {15, 3.6f}})
  {
    auto const center = TileAt(m_cityCenter, zoom);
    size_t count = 0;
    float thinnest = 100;
    for (int dx = -1; dx <= 1; ++dx)
    {
      for (int dy = -1; dy <= 1; ++dy)
      {
        TileKey const key{center.m_x + dx, center.m_y + dy, zoom};
        TEST(!GetTrails(plain.Render(key)), ("Trails are off", key));
        auto const list = renderer.Render(key);
        auto const * trails = GetTrails(list);
        if (!trails)
          continue;
        // Under every road, pale, and only as large as the trails.
        ++count;
        TEST(!std::holds_alternative<LineLayerPrimitive>(list.m_geometry.back()), (key));
        TEST_LESS(trails->m_opacity, 1, (key));
        TEST(m2::RectF(0, 0, list.m_tileSizePx, list.m_tileSizePx).IsRectInside(trails->m_rect), (key));
        for (auto const & line : trails->m_lines)
        {
          TEST_EQUAL(line.m_style.m_color >> 24, 0xFF, ("Pale as a layer, not by itself"));
          thinnest = std::min(thinnest, line.m_style.m_width);
        }
      }
    }
    TEST_GREATER(count, 0, ("The test map has trails here", zoom));
    TEST_GREATER_OR_EQUAL(thinnest, 2 * minWidth, (zoom));
    TEST_LESS(thinnest, 2 * minWidth + 2, (zoom));
  }
}

// A cycleway with a trail is drawn over its band as a footway, in every look; without one it stays as it is.
UNIT_CLASS_TEST(TileRendererTest, TileRenderer_CyclewaysOfTrails)
{
  int constexpr kZoom = 14;
  for (auto const style : kOutdoorStyles)
  {
    classificator::EnsureStyleLoaded(style);
    TileRenderer::Params params;
    params.m_style = style;
    TileRenderer const plain(m_dataSource, params);
    params.m_relations.cycling = true;
    TileRenderer const renderer(m_dataSource, params);
    auto const cycleway = GetRoadColor(style, kZoom, "cycleway"), footway = GetRoadColor(style, kZoom, "footway");
    size_t cycleways = 0, plainCycleways = 0, footways = 0, plainFootways = 0;
    auto const center = TileAt(m_cityCenter, kZoom);
    for (int dx = -2; dx <= 2; ++dx)
    {
      for (int dy = -2; dy <= 2; ++dy)
      {
        TileKey const key{center.m_x + dx, center.m_y + dy, kZoom};
        auto const before = plain.Render(key), after = renderer.Render(key);
        cycleways += CountLines(after, cycleway);
        plainCycleways += CountLines(before, cycleway);
        footways += CountLines(after, footway);
        plainFootways += CountLines(before, footway);
      }
    }
    TEST_GREATER(cycleways, 0, ("Those without a trail", style));
    TEST_LESS(cycleways, plainCycleways, (style));
    TEST_GREATER(footways, plainFootways, (style));
    TEST_LESS_OR_EQUAL(footways - plainFootways, plainCycleways - cycleways, (style));
  }
}

// Cycleways are drawn from zoom 12 on, as the trails: at 11 they are but scraps, with the trails turned on too.
UNIT_CLASS_TEST(TileRendererTest, TileRenderer_NoCyclewaysFromAfar)
{
  struct Counts
  {
    size_t m_cycleways = 0;
    size_t m_lines = 0;
    size_t m_trails = 0;
  };
  auto const count = [this](MapStyle style, int zoom, bool trails)
  {
    classificator::EnsureStyleLoaded(style);
    TileRenderer::Params params;
    params.m_style = style;
    params.m_relations.cycling = trails;
    TileRenderer const renderer(m_dataSource, params);
    auto const cycleway = GetRoadColor(style, zoom, "cycleway");
    TEST_NOT_EQUAL(cycleway, 0, ("In the style", style, zoom));
    auto const center = TileAt(m_cityCenter, zoom);
    Counts counts;
    for (int dx = -1; dx <= 1; ++dx)
    {
      for (int dy = -1; dy <= 1; ++dy)
      {
        auto const list = renderer.Render({center.m_x + dx, center.m_y + dy, zoom});
        counts.m_cycleways += CountLines(list, cycleway);
        counts.m_lines += GetLineColors(list).size();
        counts.m_trails += GetTrails(list) != nullptr;
      }
    }
    return counts;
  };
  for (auto const style : kOutdoorStyles)
  {
    for (bool const trails : {false, true})
    {
      auto const far = count(style, 11, trails), near = count(style, 12, trails);
      TEST_EQUAL(far.m_cycleways, 0, (style, trails));
      TEST_GREATER(far.m_lines, 0, ("Streets stay", style, trails));
      TEST_GREATER(near.m_cycleways, 0, (style, trails));
      TEST_EQUAL(near.m_trails > 0, trails, (style));
    }
  }
  // With "Outdoors" off the phone's style has none there either.
  for (auto const style : {MapStyleDefaultLight, MapStyleDefaultDark})
  {
    classificator::EnsureStyleLoaded(style);
    TEST_EQUAL(GetRoadColor(style, 11, "cycleway"), 0, (style));
  }
}

// The bright dashes of Neon Blue's paths are translucent on a trail's band, and only there.
UNIT_CLASS_TEST(TileRendererTest, TileRenderer_PathsOnTrails)
{
  int constexpr kZoom = 14;
  auto const center = TileAt(m_cityCenter, kZoom);
  for (auto const style : kOutdoorStyles)
  {
    classificator::EnsureStyleLoaded(style);
    auto const countPale = [&](bool trails)
    {
      TileRenderer::Params params;
      params.m_style = style;
      params.m_relations.hiking = params.m_relations.cycling = trails;
      TileRenderer const renderer(m_dataSource, params);
      size_t count = 0;
      for (int dx = -2; dx <= 2; ++dx)
        for (int dy = -2; dy <= 2; ++dy)
          for (auto const & primitive : renderer.Render({center.m_x + dx, center.m_y + dy, kZoom}).m_geometry)
            if (auto const * line = std::get_if<LinePrimitive>(&primitive); line && !line->m_style.m_dashes.empty())
              count += (line->m_style.m_color >> 24) == 0x70;
      return count;
    };
    TEST_EQUAL(countPale(false /* trails */), 0, (style));
    TEST_EQUAL(countPale(true /* trails */) > 0, style == MapStyleOutdoorsNeonBlue, (style));
  }
}

// The color of the band at a length of the road; `drawn` from the bottom up.
ColorArgb GetColorAt(std::vector<LinePrimitive> const & drawn, double length)
{
  ColorArgb color = 0;
  for (auto const & line : drawn)
  {
    auto const & dashes = line.m_style.m_dashes;
    if (dashes.empty() || std::fmod(line.m_style.m_dashPhase + length, dashes[0] + dashes[1]) < dashes[0])
      color = line.m_style.m_color;
  }
  return color;
}

UNIT_TEST(TileRenderer_TrailBand)
{
  LinePart const part{{{0, 0}, {100, 0}}, 0};
  auto const one = MakeTrailBand(part, {1}, 10, 9);
  TEST_EQUAL(one.size(), 1, ());
  TEST(one[0].m_style.m_dashes.empty(), ());

  // The colors take equal turns, each at one place of the period.
  for (size_t const count : {2, 3})
  {
    std::vector<ColorArgb> colors;
    for (size_t i = 0; i < count; ++i)
      colors.push_back(static_cast<ColorArgb>(i + 1));
    auto const band = MakeTrailBand(part, colors, 10, 9);
    std::vector<ColorArgb> turns;
    for (size_t i = 0; i < 2 * count; ++i)
    {
      turns.push_back(GetColorAt(band, 9.0 * i + 1));
      TEST_EQUAL(GetColorAt(band, 9.0 * i + 8), turns.back(), (count, i));
    }
    TEST(std::equal(turns.begin(), turns.begin() + count, turns.begin() + count), (turns));
    std::sort(turns.begin(), turns.begin() + count);
    TEST(std::equal(colors.begin(), colors.end(), turns.begin()), (turns));
  }
}

UNIT_TEST(TileRenderer_LineChains)
{
  LineChains chains;
  auto const add = [&](std::vector<m2::PointF> points, float width = 2)
  {
    LineStyle style;
    style.m_width = width;
    chains.Add({std::move(points), style});
  };
  // Whichever way the lines go.
  add({{0, 0}, {1, 0}});
  add({{2, 0}, {1, 0}});
  add({{-1, 0}, {0, 0}});
  // Another width, a third line at a meeting, one apart.
  add({{2, 0}, {3, 0}}, 5);
  add({{1, 0}, {1, 1}});
  add({{7, 7}, {8, 8}, {9, 7}});
  // A ring closed by its last line, and one more from where it closed.
  add({{9, 7}, {7, 7}});
  add({{7, 7}, {7, 9}});
  auto const lines = chains.Finish();
  std::vector<std::vector<m2::PointF>> points;
  for (auto const & line : lines)
    points.push_back(line.m_points);
  std::vector<std::vector<m2::PointF>> const expected = {
      {{2, 0}, {1, 0}, {0, 0}, {-1, 0}}, {{2, 0}, {3, 0}}, {{1, 0}, {1, 1}}, {{7, 7}, {8, 8}, {9, 7}, {7, 7}, {7, 9}}};
  TEST_EQUAL(points, expected, ());
  TEST(chains.Finish().empty(), ());
}

// The turns of the trails' colors go on from a tile to its neighbour at every zoom with a size of its own.
UNIT_TEST(TileRenderer_DashesAcrossTiles)
{
  double constexpr kScale = 2, kSize = 512;
  for (int const zoom : {12, 13, 14})
  {
    TileKey const left = {2250 << (zoom - 12), 1250 << (zoom - 12), zoom}, right = {left.m_x + 1, left.m_y, zoom};
    float const dash = static_cast<float>(GetTrailSize(zoom).m_dash * kScale);
    auto const leftRect = GetTileRect(left);
    double const unit = leftRect.SizeX() / kSize;
    // A winding way from the left tile to the right one, back and there again, with points too close to be kept.
    std::vector<m2::PointD> way;
    for (int i = 0; i <= 5000; ++i)
    {
      double const x = 512 + 400 * std::sin(i / 500.0), y = 256 + 60 * std::sin(i / 37.0);
      way.emplace_back(leftRect.minX() + x * unit, leftRect.minY() + y * unit);
    }
    for (std::vector<ColorArgb> const & colors : {std::vector<ColorArgb>{1, 2}, {1, 2, 3}})
    {
      double const period = static_cast<double>(dash) * colors.size();
      // The place in the period at every kept point, by its place in the left tile's pixels.
      auto const getPhases = [&](TileKey const & key)
      {
        auto const rect = GetTileRect(key);
        auto clip = rect;
        clip.Inflate(32 * unit, 32 * unit);
        LineCutter cutter(rect, clip, 1 / unit, 0.5f);
        for (auto const & p : way)
          cutter.Add(p);
        auto const parts = cutter.Finish();
        TEST_GREATER(parts.size(), 1, ("Leaves the tile and comes back", key));
        std::map<std::pair<int64_t, int64_t>, double> phases;
        for (auto const & part : parts)
        {
          double const phase = MakeTrailBand(part, colors, 10, dash)[1].m_style.m_dashPhase;
          double length = 0;
          for (size_t i = 0; i < part.m_points.size(); ++i)
          {
            if (i > 0)
              length += part.m_points[i - 1].Length(part.m_points[i]);
            double const x = part.m_points[i].x + (key.m_x - left.m_x) * kSize;
            phases[{std::llround(x * 50), std::llround(part.m_points[i].y * 50)}] = std::fmod(phase + length, period);
          }
        }
        return phases;
      };
      auto const inLeft = getPhases(left), inRight = getPhases(right);
      size_t shared = 0;
      for (auto const & [point, phase] : inLeft)
      {
        auto const it = inRight.find(point);
        if (it == inRight.end())
          continue;
        ++shared;
        double const d = std::abs(it->second - phase);
        TEST_LESS(std::min(d, period - d), 0.05, (point, zoom, colors.size()));
      }
      TEST_GREATER(shared, 20, (inLeft.size(), inRight.size(), zoom));
    }
  }
}
}  // namespace tile_renderer_tests
