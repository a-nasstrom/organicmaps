#include "testing/testing.hpp"

#include "wearable/navigation_screen.hpp"
#include "wearable/wearable_framework.hpp"

#include "indexer/classificator_loader.hpp"
#include "indexer/drawing_rules.hpp"
#include "indexer/drules_format.hpp"
#include "indexer/map_style.hpp"

#include "platform/measurement_utils.hpp"
#include "platform/platform.hpp"

#include "coding/internal/file_data.hpp"
#include "coding/string_utf8_multilang.hpp"
#include "coding/transliteration.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/scope_guard.hpp"
#include "base/string_utils.hpp"

#include "defines.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <random>
#include <set>
#include <string>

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
UNIT_TEST(WearableFramework_BrokenMapIsSkipped)
{
  // Maps cut short in their transfer or garbage: the other maps still register, as at the phone's start, and
  // a Debug build does not stop at the reader's asserts.
  auto const dir = base::JoinPath(GetPlatform().WritableDir(), "broken-map-test");
  TEST(Platform::MkDirRecursively(dir), (dir));
  SCOPE_GUARD(removeDir, [&] { Platform::RmDirRecursively(dir); });
  auto const source = base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm");
  TEST(base::CopyFileX(source, base::JoinPath(dir, "minsk-pass.mwm")), ());
  auto const sourceSize = std::filesystem::file_size(source);

  auto const copyCut = [&](std::string const & name, uintmax_t size)
  {
    auto const path = base::JoinPath(dir, name + DATA_FILE_EXTENSION);
    TEST(base::CopyFileX(source, path), ());
    std::filesystem::resize_file(path, size);
    return path;
  };
  // Shorter than the container's header.
  auto const tiny = copyCut("tiny", 4);
  // The head of a real map: the section table lies past the end.
  auto const head = copyCut("head", sourceSize / 2);
  // The last byte of the section table missing.
  copyCut("last-byte", sourceSize - 1);
  copyCut("empty", 0);
  {
    std::mt19937 random(7);
    std::string bytes(4096, '\0');
    for (auto & byte : bytes)
      byte = static_cast<char>(random());
    std::ofstream(base::JoinPath(dir, std::string("garbage") + DATA_FILE_EXTENSION), std::ios::binary) << bytes;
  }

  WearableFramework framework({});
  TEST(!framework.RegisterMap(tiny), ());
  TEST(!framework.RegisterMap(head), ());
  TEST(!framework.RegisterMap(base::JoinPath(dir, "missing.mwm")), ());
  TEST_EQUAL(framework.RegisterMaps(dir), 1, ());
  TEST_EQUAL(framework.GetCountries(), std::vector<std::string>{"minsk-pass"}, ());
  TEST_EQUAL(framework.GetMapVersions().size(), 1, ());
  // A missing file is not a broken one.
  TEST_EQUAL(framework.GetBrokenMaps(), (std::vector<std::string>{"empty", "garbage", "head", "last-byte", "tiny"}),
             ());

  // Downloaded again: no longer broken.
  TEST(!framework.DeregisterMap(head), ("never registered"));
  TEST(base::CopyFileX(source, head), ());
  TEST(framework.RegisterMap(head), ());
  TEST_EQUAL(framework.GetBrokenMaps(), (std::vector<std::string>{"empty", "garbage", "last-byte", "tiny"}), ());
  // Deleted: forgotten.
  framework.DeregisterMap(tiny);
  TEST_EQUAL(framework.GetBrokenMaps(), (std::vector<std::string>{"empty", "garbage", "last-byte"}), ());
}

UNIT_TEST(WearableFramework_IsMapFileComplete)
{
  for (auto const * name : {"minsk-pass.mwm", "World.mwm", "WorldCoasts.mwm"})
    TEST(IsMapFileComplete(base::JoinPath(GetPlatform().ResourcesDir(), name)), (name));
  TEST(!IsMapFileComplete(base::JoinPath(GetPlatform().ResourcesDir(), "missing.mwm")), ());

  // Bytes after the section table, which the reader does not read either: the map is whole.
  auto const path = base::JoinPath(GetPlatform().WritableDir(), "trailing-bytes.mwm");
  SCOPE_GUARD(removeFile, [&] { base::DeleteFileX(path); });
  TEST(base::CopyFileX(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm"), path), ());
  std::ofstream(path, std::ios::binary | std::ios::app) << std::string(16, '\0');
  TEST(IsMapFileComplete(path), ());
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
}

// The colors of the tile's geometry in order.
std::vector<cpu_render::ColorArgb> GetColors(cpu_render::DisplayList const & list)
{
  std::vector<cpu_render::ColorArgb> colors;
  for (auto const & primitive : list.m_geometry)
    if (auto const * area = std::get_if<cpu_render::AreaPrimitive>(&primitive))
      colors.push_back(area->m_fillColor);
    else if (auto const * line = std::get_if<cpu_render::LinePrimitive>(&primitive))
      colors.push_back(line->m_style.m_color);
  return colors;
}

UNIT_TEST(WearableFramework_Styles)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  Viewport const viewport{mercator::FromLatLon(53.8983673, 27.560646), 16, 416, 496};
  auto const key = framework.GetVisibleTiles(viewport).front().m_key;
  auto const light = framework.RenderTile(key);
  TEST_EQUAL(framework.GetStyle(), MapStyleDefaultLight, ());

  // The dark style has its own background and symbols, as on the phone.
  framework.SetStyle(MapStyleDefaultDark);
  TEST_EQUAL(framework.GetStyle(), MapStyleDefaultDark, ());
  auto const dark = framework.RenderTile(key);
  TEST_NOT_EQUAL(dark.m_backgroundColor, light.m_backgroundColor, ());
  TEST_GREATER(framework.GetSymbolAtlas().GetSymbolsCount(), 100, ());

  // The outdoors style draws the same tile differently.
  framework.SetStyle(MapStyleOutdoorsLight);
  auto const outdoors = framework.RenderTile(key);
  TEST(!outdoors.m_geometry.empty(), ());
  TEST(GetColors(outdoors) != GetColors(light), ());

  // Each view has its own map, and its colors go to the route.
  auto const routeColor = [&]()
  {
    framework.GetUserLayer().SetRoute(
        {framework.FromScreen(viewport, {50, 50}), framework.FromScreen(viewport, {300, 300})});
    auto const frame = framework.GetUserFrame(viewport);
    return std::any_of(frame.m_lines.begin(), frame.m_lines.end(), [&](auto const & line)
    { return line.m_style.m_color == GetLook(GetView(framework.GetStyle())).m_route; });
  };
  for (auto const view : {View::NeonBlue, View::Roadster})
  {
    framework.SetStyle(GetMapStyle(view, false /* outdoors */));
    auto const neon = framework.RenderTile(key);
    TEST(GetColors(neon) != GetColors(dark), (view));
    TEST_NOT_EQUAL(neon.m_backgroundColor, dark.m_backgroundColor, (view));
    TEST_GREATER(framework.GetSymbolAtlas().GetSymbolsCount(), 100, (view));
    TEST(routeColor(), (view));
  }
  // Of the styles left only outdoors stays in the memory; chosen again, one draws as before.
  TEST(!classificator::IsStyleLoaded(MapStyleDefaultLight), ());
  TEST(!classificator::IsStyleLoaded(MapStyleOutdoorsNeonBlue), ());
  TEST(classificator::IsStyleLoaded(MapStyleOutdoorsLight), ());
  framework.SetStyle(MapStyleDefaultDark);
  TEST(GetColors(framework.RenderTile(key)) == GetColors(dark), ());
  framework.SetStyle(MapStyleOutdoorsRoadster);

  framework.SetStyle(MapStyleDefaultLight);
  TEST_EQUAL(framework.RenderTile(key).m_backgroundColor, light.m_backgroundColor, ());
  TEST(routeColor(), ());
}

UNIT_TEST(WearableFramework_SymbolsOfEveryView)
{
  WearableFramework framework({});
  std::set<std::string> pictures;
  for (uint8_t i = 0; i < static_cast<uint8_t>(View::Count); ++i)
  {
    for (bool const outdoors : {false, true})
    {
      auto const style = GetMapStyle(static_cast<View>(i), outdoors);
      framework.SetStyle(style);
      pictures.insert(framework.ReadSymbolsPng());

      size_t count = 0;
      std::set<std::string> missing;
      for (auto const & type : drule::DecodeRules(style).types)
      {
        for (auto const & element : type.elements)
        {
          if (!element.symbol)
            continue;
          ++count;
          if (!framework.GetSymbolAtlas().Find(element.symbol->name))
            missing.insert(element.symbol->name);
        }
      }
      TEST_GREATER(count, 1000, (style));
      TEST(missing.empty(), (style, missing));
      TEST(framework.GetSymbolAtlas().Find("route-point-finish"), (style));
      using Kind = cpu_render::OverlayKind;
      for (auto const & icon : {GetPlaceIcon(Kind::Water, ""), GetPlaceIcon(Kind::Toilets, ""),
                                GetPlaceIcon(Kind::Shelter, ""), GetPlaceIcon(Kind::Shelter, "alpine_hut-s")})
        TEST(framework.GetSymbolAtlas().Find(icon), (style, icon));
    }
  }
  // One for each view, the same with outdoors and without.
  TEST_EQUAL(pictures.size(), static_cast<size_t>(View::Count), ());
}

// The sample terrain block of the repository, kept as on the phone in a version folder.
std::string CopyTerrain(std::string const & terrainDir)
{
  auto const dir = base::JoinPath(terrainDir, "261104");
  TEST(Platform::MkDirRecursively(dir), (dir));
  auto const path = base::JoinPath(dir, "N43E007.twm");
  TEST(base::CopyFileX(base::JoinPath(GetPlatform().ResourcesDir(), "N43E007.twm"), path), ());
  return path;
}

size_t CountShades(cpu_render::DisplayList const & list)
{
  return std::count_if(list.m_geometry.begin(), list.m_geometry.end(), [](auto const & primitive)
  { return std::holds_alternative<cpu_render::ShadePrimitive>(primitive); });
}

UNIT_TEST(WearableFramework_Terrain)
{
  auto const terrainDir = base::JoinPath(GetPlatform().WritableDir(), "terrain-test");
  SCOPE_GUARD(removeDir, [&] { Platform::RmDirRecursively(terrainDir); });
  CopyTerrain(terrainDir);

  WearableFramework framework({});
  TEST_EQUAL(framework.RegisterTerrain(terrainDir), 1, ());
  // The mountains north of Nice.
  m2::PointD const center = mercator::FromLatLon(43.9, 7.3);
  TEST(framework.HasTerrain(m2::RectD(center, center)), ());
  TEST(!framework.HasTerrain(m2::RectD(mercator::FromLatLon(53.9, 27.5), mercator::FromLatLon(53.9, 27.5))), ());
  // The heights of the place page: the Alps' foothills there, nothing without terrain.
  auto const elevation = framework.GetElevation(center);
  TEST(elevation, ());
  TEST_GREATER(*elevation, 100, ());
  TEST_LESS(*elevation, 3000, ());
  TEST(!framework.GetElevation(mercator::FromLatLon(53.9, 27.5)), ());

  auto const key = framework.GetVisibleTiles(Viewport{center, 13, 512, 512}).front().m_key;
  auto const hidden = framework.RenderTile(key);
  TEST_EQUAL(CountShades(hidden), 0, ());
  TEST(hidden.m_geometry.empty(), ("No maps, no terrain"));

  // As the phone's terrain layer: the shading and contour lines with their heights.
  framework.SetTerrainVisible(true);
  auto const shown = framework.RenderTile(key);
  TEST_EQUAL(CountShades(shown), 1, ());
  TEST_GREATER(shown.m_geometry.size(), 10, ("Contour lines"));
  FakeMeasurer const measurer;
  Viewport const viewport{center, 13, 512, 512};
  auto const tiles = framework.GetVisibleTiles(viewport);
  for (auto const & tile : tiles)
    framework.RenderTile(tile.m_key);
  auto const placed = framework.PlaceOverlays(viewport, tiles, measurer);
  TEST(!placed.m_texts.empty(), ("Heights of the contour lines"));
  for (auto const & text : placed.m_texts)
    TEST(strings::IsASCIINumeric(text.m_text), (text.m_text));

  // On a watch the contour lines are wider than the phone's, and in the dark style lighter than its
  // #496149, hardly seen on dark forest.
  WearableFramework::Params darkParams;
  darkParams.m_style = MapStyleDefaultDark;
  WearableFramework dark(darkParams);
  TEST_EQUAL(dark.RegisterTerrain(terrainDir), 1, ());
  dark.SetTerrainVisible(true);
  size_t lines = 0;
  for (auto const & primitive : dark.RenderTile(key).m_geometry)
  {
    auto const * line = std::get_if<cpu_render::LinePrimitive>(&primitive);
    if (line == nullptr)
      continue;
    ++lines;
    TEST_GREATER((line->m_style.m_color >> 8) & 0xFF, 0x61, (line->m_style.m_color));
  }
  TEST_GREATER(lines, 10, ());

  // Not below the phone's first terrain zoom.
  TEST_EQUAL(CountShades(framework.RenderTile(framework.GetVisibleTiles(Viewport{center, 10, 512, 512}).front().m_key)),
             0, ());

  framework.DeregisterTerrain({"N43E007"});
  TEST(!framework.HasTerrain(m2::RectD(center, center)), ());
  TEST(!framework.GetElevation(center), ());
  TEST_EQUAL(CountShades(framework.RenderTile(key)), 0, ());
}
UNIT_TEST(WearableFramework_MapSettings)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto const countAreas = [](cpu_render::DisplayList const & list)
  {
    return std::count_if(list.m_geometry.begin(), list.m_geometry.end(), [](auto const & primitive)
    { return std::holds_alternative<cpu_render::AreaPrimitive>(primitive); });
  };
  // The tile of central Minsk with the most areas, buildings among them.
  cpu_render::TileKey key;
  cpu_render::DisplayList flat;
  for (auto const & tile :
       framework.GetVisibleTiles(Viewport{mercator::FromLatLon(53.8983673, 27.560646), 17, 2048, 2048}))
  {
    auto list = framework.RenderTile(tile.m_key);
    if (countAreas(list) > countAreas(flat))
    {
      key = tile.m_key;
      flat = std::move(list);
    }
  }
  TEST_GREATER(countAreas(flat), 0, ());

  // 3D buildings: walls and a raised roof each, also of the buildings to the south of the tile.
  framework.Set3dBuildings(true);
  auto const raised = framework.RenderTile(key);
  TEST_GREATER(countAreas(raised), countAreas(flat), ());
  framework.Set3dBuildings(false);
  TEST_EQUAL(countAreas(framework.RenderTile(key)), countAreas(flat), ());

  // Larger map labels.
  auto const maxFont = [](cpu_render::DisplayList const & list)
  {
    float size = 0;
    for (auto const & overlay : list.m_overlays)
      size = std::max(size, overlay.m_textStyle.m_fontSize);
    return size;
  };
  framework.SetLargeFont(true);
  auto const large = framework.RenderTile(key);
  TEST_ALMOST_EQUAL_ABS(maxFont(large), maxFont(flat) * 1.6f, 0.01f, ());
  framework.SetLargeFont(false);

  // Names in other scripts as they are: no Latin letters on the watches.
  int8_t const ru = StringUtf8Multilang::GetLangIndex("ru");
  std::string latin;
  TEST(!Transliteration::Instance().Transliterate("Минск", ru, latin), ());
}

UNIT_TEST(WearableFramework_Units)
{
  WearableFramework::SetImperialUnits(true);
  TEST(measurement_utils::GetMeasurementUnits() == measurement_utils::Units::Imperial, ());
  WearableFramework::SetImperialUnits(false);
  TEST(measurement_utils::GetMeasurementUnits() == measurement_utils::Units::Metric, ());
}
UNIT_TEST(WearableFramework_HeadingUp)
{
  WearableFramework framework({});
  m2::PointD const center = mercator::FromLatLon(53.8983673, 27.560646);
  Viewport viewport{center, 16, 416, 496};
  viewport.m_heading = std::numbers::pi / 2;  // going east
  viewport.m_centerOffsetPx = {0, 100};

  // The center is drawn below the middle, east is up and north is to the left.
  m2::PointF const anchor = framework.ToScreen(viewport, center);
  TEST_ALMOST_EQUAL_ABS(anchor.x, 208.0f, 1e-3f, ());
  TEST_ALMOST_EQUAL_ABS(anchor.y, 348.0f, 1e-3f, ());
  m2::PointF const east = framework.ToScreen(viewport, center + m2::PointD(0.0001, 0));
  TEST_ALMOST_EQUAL_ABS(east.x, anchor.x, 1e-2f, ());
  TEST_LESS(east.y, anchor.y, ());
  m2::PointF const north = framework.ToScreen(viewport, center + m2::PointD(0, 0.0001));
  TEST_LESS(north.x, anchor.x, ());

  for (m2::PointF const px : {m2::PointF(0, 0), m2::PointF(416, 0), m2::PointF(100, 400)})
  {
    m2::PointF const back = framework.ToScreen(viewport, framework.FromScreen(viewport, px));
    TEST_ALMOST_EQUAL_ABS(back.x, px.x, 1e-2f, ());
    TEST_ALMOST_EQUAL_ABS(back.y, px.y, 1e-2f, ());
  }

  // The tiles cover every screen corner at any heading.
  for (double heading : {0.3, 1.0, 2.5, 4.0})
  {
    viewport.m_heading = heading;
    auto const tiles = framework.GetVisibleTiles(viewport);
    for (m2::PointF const corner : {m2::PointF(0, 0), m2::PointF(416, 0), m2::PointF(0, 496), m2::PointF(416, 496)})
    {
      m2::PointD const p = framework.FromScreen(viewport, corner);
      TEST(std::any_of(tiles.begin(), tiles.end(),
                       [&](VisibleTile const & t) { return cpu_render::GetTileRect(t.m_key).IsPointInside(p); }),
           (heading, corner));
    }
  }
}

// The position beside a panel and low, on the watches' smallest and largest screens: the map's points and the screen's
// go one into the other, a tap at the position's place is the position, and the tiles cover the screen, its margin of a
// frame too, at any heading.
struct WatchScreen
{
  uint32_t m_width, m_height;
  bool m_isRound;
  double m_panel;
};
// The smallest and the largest of each platform, with the share of their panel.
std::initializer_list<WatchScreen> const kWatchScreens = {
    {384, 384, true, 0.32}, {480, 480, true, 0.32}, {324, 394, false, 0.38}, {422, 514, false, 0.38}};

Viewport MakeFollowing(WatchScreen const & watch, double panel, m2::PointD const & position, double zoom)
{
  Viewport viewport{position, zoom, watch.m_width, watch.m_height};
  m2::PointD const size(watch.m_width, watch.m_height);
  auto const anchor = screen::GetFollowedAnchor(size, watch.m_isRound, panel, true /* isLow */);
  viewport.m_centerOffsetPx = m2::PointF((anchor.x - 0.5) * size.x, (anchor.y - 0.5) * size.y);
  return viewport;
}

// The tiles of a north-up map beside the panel are drawn on whole pixels: between them they would be soft.
UNIT_TEST(WearableFramework_TilesOnWholePixels)
{
  auto const isWhole = [](float px) { return std::abs(px - std::round(px)) < 1e-3; };
  for (auto const & watch : kWatchScreens)
  {
    for (double const panel : {0.0, watch.m_panel})
    {
      auto const viewport = MakeFollowing(watch, panel, mercator::FromLatLon(46.6215, 14.2990), 17);
      TEST(isWhole(viewport.m_centerOffsetPx.x) && isWhole(viewport.m_centerOffsetPx.y), (watch.m_width, panel));
      auto const frame = WearableFramework::GetFrame(viewport, 96);
      auto const space = WearableFramework::GetTileSpace(frame.m_ground);
      // From the square's corner to the frame's.
      TEST(isWhole(space.m_anchor.x - space.m_viewport.m_widthPx / 2.0f), (watch.m_width, panel, space.m_anchor));
      TEST(isWhole(space.m_anchor.y - space.m_viewport.m_heightPx / 2.0f), (watch.m_width, panel, space.m_anchor));
    }
  }
}

// The following is left for a flat map, north up: what is in the screen's middle stays there, and a place chosen slides
// from where it is on that map to the middle, not from where the following showed it.
UNIT_TEST(WearableFramework_LeaveFollowing)
{
  WearableFramework framework({});
  WatchScreen const watch{324, 394, false, 0.38};
  m2::PointF const middle(162, 197), finger(224, 100);
  for (double const tilt : {0.0, 25.0, 30.0})
  {
    for (double const heading : {0.0, 90.0, 180.0})
    {
      auto following = MakeFollowing(watch, watch.m_panel, mercator::FromLatLon(46.6215, 14.2990), 17);
      following.m_heading = heading * std::numbers::pi / 180;
      following.m_tilt = MakeTilt(tilt, watch.m_height);
      m2::PointD const place = framework.FromScreen(following, finger);

      // Turned as it was.
      Viewport left{framework.FromScreen(following, middle), 17, watch.m_width, watch.m_height};
      left.m_heading = following.m_heading;
      TEST(framework.ToScreen(following, left.m_center).EqualDxDy(middle, 0.5f), (tilt, heading));
      // As MWMWatchMap.centerByDragging.
      m2::PointF const pan = middle - framework.ToScreen(left, place);
      Viewport slid = left;
      Viewport corner{left.m_center, 17, 0, 0};
      corner.m_heading = left.m_heading;
      slid.m_center = framework.FromScreen(corner, m2::PointF(0, 0) - pan);
      TEST(framework.ToScreen(slid, place).EqualDxDy(middle, 0.5f), (tilt, heading));
    }
  }
}

UNIT_TEST(WearableFramework_FollowedBesideAPanel)
{
  WearableFramework framework({});
  m2::PointD const position = mercator::FromLatLon(46.6215, 14.2990);
  struct Watch
  {
    uint32_t m_width, m_height;
    bool m_isRound;
  };
  for (auto const & [width, height, isRound] :
       {Watch{384, 384, true}, {480, 480, true}, {324, 394, false}, {410, 502, false}})
  {
    for (double const panel : {0.0, 0.32})
    {
      m2::PointD const size(width, height);
      auto const anchor = screen::GetFollowedAnchor(size, isRound, panel, true /* isLow */);
      // The screen, then a frame composed bigger around it, as both watches draw it.
      for (uint32_t const margin : {0, 96})
      {
        Viewport viewport{position, 17.5, width + 2 * margin, height + 2 * margin};
        viewport.m_centerOffsetPx = m2::PointF((anchor.x - 0.5) * size.x, (anchor.y - 0.5) * size.y);
        float const w = viewport.m_widthPx, h = viewport.m_heightPx;
        for (int degrees = 0; degrees < 360; degrees += 10)
        {
          viewport.m_heading = degrees * std::numbers::pi / 180;
          m2::PointF const place(margin + anchor.x * size.x, margin + anchor.y * size.y);
          TEST(framework.ToScreen(viewport, position).EqualDxDy(place, 1e-2f), (width, panel, degrees));
          TEST_LESS(mercator::DistanceOnEarth(framework.FromScreen(viewport, place), position), 0.01, ());
          auto const tiles = framework.GetVisibleTiles(viewport);
          // Along all the edges, the corners included: the rest is within them.
          for (float share = 0; share <= 1; share += 0.125f)
          {
            for (auto const & px : {m2::PointF(share * w, 0), m2::PointF(share * w, h), m2::PointF(0, share * h),
                                    m2::PointF(w, share * h)})
            {
              m2::PointD const p = framework.FromScreen(viewport, px);
              TEST(framework.ToScreen(viewport, p).EqualDxDy(px, 1e-2f), (width, panel, degrees, px));
              TEST(std::any_of(tiles.begin(), tiles.end(), [&](VisibleTile const & t)
              { return cpu_render::GetTileRect(t.m_key).IsPointInside(p); }),
                   (width, panel, degrees, px));
            }
          }
        }
      }
    }
  }
}

UNIT_TEST(WearableFramework_HeadingUpLabels)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  Viewport viewport{mercator::FromLatLon(53.8983673, 27.560646), 16, 416, 496};
  viewport.m_heading = 2.5;
  viewport.m_centerOffsetPx = {60, 80};
  auto const tiles = framework.GetVisibleTiles(viewport);
  for (auto const & tile : tiles)
    framework.RenderTile(tile.m_key);
  FakeMeasurer const measurer;
  auto const placed = framework.PlaceOverlays(viewport, tiles, measurer);
  TEST(!placed.m_texts.empty(), ());
  float constexpr kHalfPi = std::numbers::pi_v<float> / 2;
  for (auto const & text : placed.m_texts)
  {
    TEST(m2::RectF(0, 0, 416, 496).IsPointInside(text.m_center), (text.m_text, text.m_center));
    // Readable: never upside down.
    TEST(text.m_angle > -kHalfPi - 1e-4f && text.m_angle <= kHalfPi + 1e-4f, (text.m_text, text.m_angle));
  }
}

UNIT_TEST(WearableFramework_NamesAlongBends)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  FakeMeasurer const measurer;
  m2::PointD const center = mercator::FromLatLon(53.8983673, 27.560646);
  auto const place = [&](Frame const & frame)
  {
    auto const tiles = framework.GetVisibleTiles(frame);
    for (auto const & tile : tiles)
      framework.RenderTile(tile.m_key);
    return framework.PlaceOverlays(frame, tiles, measurer).m_texts;
  };
  auto const countBent = [](std::vector<cpu_render::PlacedText> const & texts)
  { return std::ranges::count_if(texts, [](auto const & text) { return !text.m_letters.empty(); }); };

  float constexpr kHalfPi = std::numbers::pi_v<float> / 2;
  int64_t bent = 0;
  for (double const zoom : {13.8, 15.0, 16.3})
  {
    for (int degrees = 0; degrees < 360; degrees += 40)
    {
      Viewport viewport{center, zoom, 800, 800};
      viewport.m_heading = degrees * std::numbers::pi / 180;
      Frame const frame = WearableFramework::GetFrame(viewport, 0 /* marginPx */);
      auto const texts = place(frame);
      bent += countBent(texts);
      for (auto const & text : texts)
      {
        if (text.m_letters.empty())
          continue;
        TEST(text.m_angle > -kHalfPi - 1e-4f && text.m_angle <= kHalfPi + 1e-4f, (text.m_text, text.m_angle));
        // From left to right in the name's own axes.
        for (size_t i = 1; i < text.m_letters.size(); ++i)
          TEST_LESS(text.m_letters[i - 1].m_offset.x, text.m_letters[i].m_offset.x, (text.m_text, i));
      }
    }
    // Neither on a tilted map nor on an outing.
    Viewport tilted{center, zoom, 800, 800};
    tilted.m_tilt = MakeTilt(30, 800);
    TEST_EQUAL(countBent(place(WearableFramework::GetFrame(tilted, 0))), 0, (zoom));
    framework.SetOuting({true /* isActive */, center, 324, false, {324, 394}});
    TEST_EQUAL(countBent(place(WearableFramework::GetFrame({center, zoom, 800, 800}, 0))), 0, (zoom));
    framework.SetOuting({});
  }
  TEST_GREATER(bent, 0, ());
}

UNIT_TEST(WearableFramework_OtherWays)
{
  WearableFramework framework({});
  FakeMeasurer const measurer;
  Viewport const viewport{mercator::FromLatLon(53.8983673, 27.560646), 15, 416, 496};
  auto const at = [&](float x, float y) { return framework.FromScreen(viewport, {x, y}); };
  auto & layer = framework.GetUserLayer();
  layer.SetRoute({at(200, 50), at(200, 450)});
  std::vector<m2::PointD> const left = {at(200, 50), at(80, 250), at(200, 450)};
  std::vector<m2::PointD> const right = {at(200, 50), at(320, 250), at(200, 450)};
  layer.SetOtherWays({{left, {left}, "+9 min"}, {right, {right}, "-15 min"}});
  framework.SetOtherWaysScreen({m2::RectD(0, 0, 416, 496), false /* isRound */, {m2::RectD(0, 0, 416, 200)}, 2});

  auto const placed = framework.PlaceOverlays(viewport, framework.GetVisibleTiles(viewport), measurer);
  TEST_EQUAL(placed.m_capsules.size(), 2, ());
  for (size_t i = 0; i < 2; ++i)
  {
    auto const & capsule = placed.m_capsules[i];
    TEST_EQUAL(capsule.m_text.m_text, layer.GetOtherWays()[i].m_label, ());
    TEST_NOT_EQUAL(capsule.m_edgeColor, 0, ());
    TEST_GREATER_OR_EQUAL(capsule.m_rect.minY(), 200, ());
    TEST(framework.GetOtherWayAt(viewport, capsule.m_text.m_center, 1) == i, (i));
  }
  TEST(!placed.m_capsules[0].m_rect.IsIntersect(placed.m_capsules[1].m_rect), ());

  // Off the user, on an outing or not; placed again once they are elsewhere.
  m2::PointF const taken = placed.m_capsules[0].m_text.m_center;
  Outing outing{false /* isActive */, at(taken.x, taken.y), 416, false /* isRoundScreen */, {416, 496}};
  TEST(framework.SetOuting(outing), ());
  auto const aside = framework.PlaceOverlays(viewport, framework.GetVisibleTiles(viewport), measurer).m_capsules;
  TEST_EQUAL(aside.size(), 2, ());
  TEST(screen::IsNameClearOf(m2::PointD(taken), 24, m2::RectD(aside[0].m_rect)), ());
  TEST(!framework.SetOuting(outing), ());
  outing.m_position = at(20, 480);
  TEST(framework.SetOuting(outing), ());
  framework.PlaceOverlays(viewport, framework.GetVisibleTiles(viewport), measurer);
  TEST(!framework.SetOuting(outing), ());

  // By the line, by the finger's reach; the route is nearer; nothing there.
  TEST(framework.GetOtherWayAt(viewport, {140, 140}, 20) == 0, ());
  TEST(framework.GetOtherWayAt(viewport, {260, 140}, 20) == 1, ());
  TEST(!framework.GetOtherWayAt(viewport, {195, 250}, 200), ());
  TEST(!framework.GetOtherWayAt(viewport, {20, 20}, 40), ());

  // The middle of the first one would leave no place to the other, short and all of it beside that.
  std::vector<m2::PointD> const middle = {at(80, 210), at(80, 490)};
  layer.SetOtherWays({{middle, {middle}, "+9 min"}, {left, {{at(80, 340), at(80, 360)}}, "-15 min"}});
  auto const both = framework.PlaceOverlays(viewport, framework.GetVisibleTiles(viewport), measurer).m_capsules;
  TEST_EQUAL(both.size(), 2, ());
  TEST(!both[0].m_rect.IsIntersect(both[1].m_rect), ());

  layer.SetOtherWays({});
  TEST(framework.PlaceOverlays(viewport, framework.GetVisibleTiles(viewport), measurer).m_capsules.empty(), ());
  TEST(!framework.GetOtherWayAt(viewport, {140, 140}, 20), ());
}

UNIT_TEST(WearableFramework_Outing)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  FakeMeasurer const measurer;
  Viewport viewport{mercator::FromLatLon(53.8983673, 27.560646), 17, 416, 496};
  auto const place = [&]() { return framework.PlaceOverlays(viewport, framework.GetVisibleTiles(viewport), measurer); };
  for (auto const & tile : framework.GetVisibleTiles(viewport))
    framework.RenderTile(tile.m_key);
  auto const before = place();
  TEST(!before.m_symbols.empty() && !before.m_texts.empty() && !before.m_targets.empty(), ());
  TEST(before.m_capsules.empty() && before.m_badges.empty() && !before.m_wayName, ());

  // The nearest named street to the middle, taken from the map's own labels: the user stands at its label.
  auto const street =
      std::find_if(before.m_texts.begin(), before.m_texts.end(), [](auto const & text) { return text.m_angle != 0; });
  TEST(street != before.m_texts.end(), ());
  m2::PointD const position = framework.FromScreen(viewport, street->m_center);
  // Followed, as in the app: at the edge of the screen the name has no room.
  m2::PointD const middle = viewport.m_center;
  viewport.m_center = position;

  for (double const heading : {0.0, 1.0})
  {
    viewport.m_heading = heading;
    for (auto const & tile : framework.GetVisibleTiles(viewport))
      framework.RenderTile(tile.m_key);
    framework.SetOuting({});
    m2::PointF const screen(416, 496);
    TEST(framework.SetOuting({true, position, 416, false, screen}), ());
    // The same again, or a step aside: nothing to place again.
    TEST(!framework.SetOuting({true, position, 416, false, screen}), ());

    // Without tiles rendered again: neither icons nor the text of a town stay, and a tap finds nothing hidden.
    auto const onOuting = place();
    TEST(onOuting.m_symbols.empty() && onOuting.m_texts.empty(), (onOuting.m_texts.size()));
    TEST_EQUAL(onOuting.m_targets.size(), onOuting.m_capsules.size() + onOuting.m_badges.size(), ());
    TEST(onOuting.m_wayName, ());
    TEST_EQUAL(onOuting.m_wayName->m_text.m_text, street->m_text, ());
    // Upright under the user.
    TEST_EQUAL(onOuting.m_wayName->m_text.m_angle, 0, ());
    TEST_EQUAL(onOuting.m_wayName->m_text.m_center.x, 0, ());
    TEST_GREATER(onOuting.m_wayName->m_rect.minY(), 0, ());
    // Its place is kept free.
    m2::RectF rect = onOuting.m_wayName->m_rect;
    rect.Offset(framework.ToScreen(viewport, position));
    for (auto const & target : onOuting.m_targets)
      TEST(!rect.IsIntersect(target.m_rect), (target.m_name));
  }

  // On a round screen the rim is that of the screen, not of the bigger frame composed for it.
  Viewport round = viewport;
  round.m_heightPx = round.m_widthPx;
  round.m_centerOffsetPx = {0, round.m_heightPx / 4.0f};
  framework.SetOuting({true, position, 416, true /* isRoundScreen */, {416, 416}});
  auto const placeWith = [&](uint32_t marginPx)
  {
    Frame const frame = WearableFramework::GetFrame(round, marginPx);
    return framework.PlaceOverlays(frame, framework.GetVisibleTiles(frame), measurer).m_wayName;
  };
  auto const alone = placeWith(0), withMargin = placeWith(96);
  TEST(alone && withMargin, ());
  TEST(alone->m_rect == withMargin->m_rect, (alone->m_rect, withMargin->m_rect));

  // Colors of the view.
  framework.SetStyle(MapStyleOutdoorsRoadster);
  TEST_EQUAL(place().m_wayName->m_fillColor, GetLook(View::Roadster).m_capsule, ());

  // A trail's or a track's name where the way along it has none, and only on it; a way's own name is before it.
  auto & user = framework.GetUserLayer();
  auto const nameless = mercator::FromLatLon(10, 10);
  user.SetRoute({nameless, mercator::FromLatLon(10, 10.01)}, {}, "Alpe-Adria-Trail");
  TEST(framework.SetOuting({true, nameless, 300}), ());
  viewport.m_center = nameless;
  auto const getName = [&]
  {
    auto const name = framework.PlaceOverlays(viewport, {}, measurer).m_wayName;
    return name ? name->m_text.m_text : std::string();
  };
  framework.SetOuting({true, nameless, 416, false, {416, 496}});
  TEST_EQUAL(getName(), "Alpe-Adria-Trail", ());
  TEST(framework.SetOuting({true, mercator::FromLatLon(10.001, 10), 416, false, {416, 496}}), ());
  TEST_EQUAL(getName(), "", ());
  viewport.m_center = position;
  user.SetRoute({position, position + m2::PointD(1e-3, 0)}, {}, "Alpe-Adria-Trail");
  TEST(framework.SetOuting({true, position, 416, false, {416, 496}}), ());
  TEST_EQUAL(getName(), street->m_text, ());
  user.SetRoute({});

  // Away from any way there is no name, and it is told once that it is gone.
  TEST(framework.SetOuting({true, mercator::FromLatLon(10, 10), 300}), ());
  TEST(!place().m_wayName, ());
  TEST(!framework.SetOuting({true, {}, 300}), ());

  // Ended: everything as before.
  framework.SetStyle(MapStyleDefaultLight);
  TEST(framework.SetOuting({}), ());
  TEST(!framework.SetOuting({}), ());
  viewport.m_heading = 0;
  viewport.m_center = middle;
  for (auto const & tile : framework.GetVisibleTiles(viewport))
    framework.RenderTile(tile.m_key);
  auto const after = place();
  TEST_EQUAL(after.m_symbols.size(), before.m_symbols.size(), ());
  TEST_EQUAL(after.m_texts.size(), before.m_texts.size(), ());
  TEST(!after.m_wayName, ());
}

// On a route its next places are told, and the one the user looks at whatever its turn, before the others beside it.
UNIT_TEST(WearableFramework_SelectedPlaceStays)
{
  WearableFramework framework({});
  FakeMeasurer const measurer;
  Viewport const viewport{mercator::FromLatLon(46.62, 14.30), 17, 400, 400};
  std::vector<cpu_render::Overlay> water(3);
  m2::PointF const places[] = {{100, 100}, {200, 300}, {208, 300}};
  for (size_t i = 0; i < water.size(); ++i)
  {
    water[i].m_kind = cpu_render::OverlayKind::Water;
    water[i].m_position = places[i];
  }
  auto const getBadges = [&]
  {
    std::vector<m2::PointF> centers;
    for (auto const & symbol : framework.PlaceOverlays(viewport, {}, measurer, water).m_symbols)
      centers.emplace_back(symbol.m_rect.Center());
    return centers;
  };
  Outing const outing{true, {}, 400, false, {400, 400}};
  framework.SetOuting(outing);
  using Centers = std::vector<m2::PointF>;
  TEST_EQUAL(getBadges(), Centers({places[0], places[1]}), ());

  // A route elsewhere has none of them.
  auto & user = framework.GetUserLayer();
  user.SetRoute({mercator::FromLatLon(10, 10), mercator::FromLatLon(10, 10.01)});
  TEST(framework.SetOuting(outing), ("The labels are placed again"));
  TEST_EQUAL(getBadges(), Centers(), ());
  auto const select = [&](m2::PointF const & px)
  {
    user.SetTracksAndBookmarks({}, {{.m_point = framework.FromScreen(viewport, px), .m_shape = MarkShape::Halo}});
    return getBadges();
  };
  TEST_EQUAL(select(places[2]), Centers({places[2]}), ());
  user.SetRoute({});
  framework.SetOuting(outing);
  TEST_EQUAL(select(places[2]), Centers({places[2], places[0]}), ());
}
}  // namespace wearable_framework_tests
