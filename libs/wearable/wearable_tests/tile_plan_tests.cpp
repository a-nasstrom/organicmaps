#include "testing/testing.hpp"

#include "wearable/tile_plan.hpp"
#include "wearable/wearable_framework.hpp"

#include "geometry/mercator.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

namespace tile_plan_tests
{
using namespace wearable;
using cpu_render::TileKey;
using Keys = std::vector<TileKey>;

auto Among(std::set<TileKey> const & rendered)
{
  return [&rendered](TileKey const & key) { return rendered.contains(key); };
}

UNIT_TEST(TilePlan_CoverZoom)
{
  TEST_EQUAL(GetCoverZoom(16), 12, ());
  TEST_EQUAL(GetCoverZoom(15), 12, ());
  // Its tiles are not seen smaller than they are, zoomed out by 3 levels.
  TEST_EQUAL(GetCoverZoom(14.9), 9, ());
  for (int zoom = 6; zoom <= WearableFramework::kMaxZoom; ++zoom)
  {
    int const cover = GetCoverZoom(zoom);
    TEST_GREATER_OR_EQUAL(zoom - cover, 3, (zoom));
    TEST_LESS_OR_EQUAL(zoom - cover, 5, (zoom));
    TEST_EQUAL(cover % 3, 0, (zoom));
  }
  // The map ends there.
  for (int const zoom : {2, 3, 4, 5})
    TEST_EQUAL(GetCoverZoom(zoom), 2, (zoom));
}

// The first change from rest: its tiles at once. The next ones in a row wait until the changes stop.
UNIT_TEST(TilePlan_PacerOfTaps)
{
  TilePacer pacer;
  TEST_EQUAL(pacer.GetStep(100, false), TileStep::Ahead, ());
  TEST_EQUAL(pacer.GetSecondsToNext(100, false), 0, ());

  pacer.OnZoom(100);
  TEST_EQUAL(pacer.GetStep(100, false), TileStep::View, ());
  TEST_ALMOST_EQUAL_ABS(pacer.GetSecondsToNext(100, false), 0.3, 1e-9, ());
  TEST_EQUAL(pacer.GetStep(100.31, false), TileStep::Ahead, ());

  for (double const now : {100.2, 100.4, 100.6})
  {
    pacer.OnZoom(now);
    TEST_EQUAL(pacer.GetStep(now, false), TileStep::Cover, ());
    TEST_ALMOST_EQUAL_ABS(pacer.GetSecondsToNext(now, false), 0.15, 1e-9, ());
  }
  TEST_EQUAL(pacer.GetStep(100.76, false), TileStep::View, ());
  TEST_ALMOST_EQUAL_ABS(pacer.GetSecondsToNext(100.76, false), 0.14, 1e-9, ());
  TEST_EQUAL(pacer.GetStep(100.91, false), TileStep::Ahead, ());

  // From rest again.
  pacer.OnZoom(102);
  TEST_EQUAL(pacer.GetStep(102, false), TileStep::View, ());
}

UNIT_TEST(TilePlan_PacerOfDrag)
{
  TilePacer pacer;
  for (double const now : {100.0, 100.02, 100.04})
  {
    pacer.OnDrag(now);
    TEST_EQUAL(pacer.GetStep(now, false), TileStep::View, ());
  }
  TEST_EQUAL(pacer.GetStep(100.35, false), TileStep::Ahead, ());
}

UNIT_TEST(TilePlan_PacerSaving)
{
  TilePacer pacer;
  TEST_EQUAL(pacer.GetStep(100, true), TileStep::View, ());
  TEST_EQUAL(pacer.GetSecondsToNext(100, true), 0, ());
  pacer.OnZoom(100);
  pacer.OnZoom(100.1);
  TEST_EQUAL(pacer.GetStep(100.1, true), TileStep::Cover, ());
  TEST_EQUAL(pacer.GetStep(101, true), TileStep::View, ());
}

UNIT_TEST(TilePlan_Order)
{
  Keys const view = {{10, 10, 6}, {11, 10, 6}, {9, 10, 6}};
  Keys const cover = {{1, 1, 3}, {0, 1, 3}};

  // Nothing at all: what is under the empty squares first, once.
  std::set<TileKey> rendered;
  TEST_EQUAL(GetTilePlan(view, cover, 3, TileStep::Cover, Among(rendered)).m_toRender, Keys({{1, 1, 3}}), ());
  TEST_EQUAL(GetTilePlan(view, cover, 3, TileStep::View, Among(rendered)).m_toRender,
             Keys({{1, 1, 3}, {10, 10, 6}, {11, 10, 6}, {9, 10, 6}}), ());
  TEST_EQUAL(GetTilePlan(view, cover, 3, TileStep::Ahead, Among(rendered)).m_toRender,
             Keys({{1, 1, 3}, {10, 10, 6}, {11, 10, 6}, {9, 10, 6}, {0, 1, 3}}), ());

  TEST_EQUAL(GetTilePlan(view, cover, 3, TileStep::Ahead, Among(rendered)).m_awaited, 4, ());

  // Covered, if by a tile from far out: the zoom goes on without new ones.
  for (TileKey const & coarse : {TileKey{1, 1, 3}, TileKey{0, 0, 0}, TileKey{2, 2, 4}})
  {
    rendered = {coarse};
    TEST_EQUAL(GetTilePlan(view, cover, 3, TileStep::Cover, Among(rendered)).m_toRender, Keys(), (coarse));
    TEST_EQUAL(GetTilePlan(view, cover, 3, TileStep::View, Among(rendered)).m_toRender, view, (coarse));
  }

  // One square is empty.
  rendered = {{10, 10, 6}, {11, 10, 6}};
  TEST_EQUAL(GetTilePlan(view, cover, 3, TileStep::View, Among(rendered)).m_toRender, Keys({{1, 1, 3}, {9, 10, 6}}),
             ());

  // All is there.
  rendered.insert(view.begin(), view.end());
  rendered.insert(cover.begin(), cover.end());
  auto const plan = GetTilePlan(view, cover, 3, TileStep::Ahead, Among(rendered));
  TEST(plan.m_toRender.empty(), (plan.m_toRender));
  TEST_EQUAL(plan.m_kept, Keys({{1, 1, 3}, {0, 1, 3}, {10, 10, 6}, {11, 10, 6}, {9, 10, 6}}), ());
}

Viewport GetWatch(double zoom, uint32_t width, uint32_t height)
{
  return {mercator::FromLatLon(46.7310, 14.1290), zoom, width, height};
}

bool IsDrawn(TileKey const & key, std::set<TileKey> const & rendered)
{
  for (int up = 0; up <= key.m_zoom; ++up)
    if (rendered.contains({key.m_x >> up, key.m_y >> up, key.m_zoom - up}))
      return true;
  return false;
}

// At rest a few tiles are enough for the whole screen 3 levels farther out, however the map is turned, and the view
// with its cover fits in the cache.
UNIT_TEST(TilePlan_CoverOfTheScreen)
{
  WearableFramework const framework({});
  uint32_t constexpr kMarginPx = 96;
  size_t most = 0, mostUpright = 0;
  for (auto const & [width, height] : {std::pair(324u, 394u), {422u, 514u}, {384u, 384u}, {480u, 480u}})
  {
    for (double zoom = 5; zoom <= 19; zoom += 0.25)
    {
      for (double const heading : {0.0, 30.0, 45.0, 200.0})
      {
        for (double const tilt : {0.0, 25.0})
        {
          Viewport viewport = GetWatch(zoom, width, height);
          viewport.m_heading = math::DegToRad(heading);
          viewport.m_tilt = MakeTilt(tilt, height);
          auto const plan = framework.GetTilePlan(viewport, kMarginPx, TileStep::Ahead, [](auto &&) { return false; });
          std::set<TileKey> const cover = [&]
          {
            std::set<TileKey> keys;
            int const coverZoom = GetCoverZoom(zoom);
            for (auto const & key : plan.m_kept)
              if (key.m_zoom == coverZoom)
                keys.insert(key);
            return keys;
          }();
          most = std::max(most, cover.size());
          bool const isUpright = heading == 0 && tilt == 0;
          if (isUpright)
            mostUpright = std::max(mostUpright, cover.size());
          TEST_LESS_OR_EQUAL(cover.size(), isUpright ? 4 : 8, (width, zoom, heading, tilt));
          TEST_LESS_OR_EQUAL(plan.m_kept.size(), 28, (width, zoom, heading, tilt));
          for (double const out : {1.0, 2.0, 3.0})
          {
            Viewport farther = viewport;
            farther.m_zoom = std::max(zoom - out, WearableFramework::kMinZoom);
            for (auto const & tile : framework.GetVisibleTiles(farther))
            {
              // Turned, the square of the tiles for any heading is wider than the screen.
              if (heading == 0)
                TEST(IsDrawn(tile.m_key, cover), (width, zoom, tilt, out, tile.m_key));
            }
          }
        }
      }
    }
  }
  LOG(LINFO, ("Tiles of the cover, at most", most, "not turned", mostUpright));
}

// Eight quick taps out: no tiles of the levels between, some of coarse ones instead.
UNIT_TEST(TilePlan_QuickTapsOut)
{
  WearableFramework const framework({});
  std::set<TileKey> rendered;
  auto const render = [&](double zoom, TileStep step)
  {
    auto const plan = framework.GetTilePlan(GetWatch(zoom, 422, 514), 96, step, Among(rendered));
    rendered.insert(plan.m_toRender.begin(), plan.m_toRender.end());
    return plan.m_toRender.size();
  };
  render(16, TileStep::Ahead);
  size_t count = 0;
  for (int zoom = 15; zoom >= 8; --zoom)
  {
    count += render(zoom, TileStep::Cover);
    for (auto const & tile : framework.GetVisibleTiles(GetWatch(zoom, 422, 514)))
      TEST(IsDrawn(tile.m_key, rendered), (zoom, tile.m_key));
  }
  TEST_LESS_OR_EQUAL(count, 8, ());
  count += render(8, TileStep::Ahead);
  TEST_LESS_OR_EQUAL(count, 20, ());
  TEST_EQUAL(render(8, TileStep::Ahead), 0, ());
}
}  // namespace tile_plan_tests
