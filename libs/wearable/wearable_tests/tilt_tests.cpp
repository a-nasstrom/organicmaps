#include "testing/testing.hpp"

#include "wearable/navigation_screen.hpp"
#include "wearable/tilt.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace tilt_tests
{
using namespace wearable;

struct Watch
{
  uint32_t m_width, m_height;
  bool m_isRound;
  uint32_t m_margin;
  // The share of the panel at the left edge.
  double m_panel;
};

// The smallest and the largest of each platform with the margins of their frames.
std::vector<Watch> const kWatches = {{384, 384, true, 96, 0.32},
                                     {480, 480, true, 96, 0.32},
                                     {324, 394, false, 96, 0.38},
                                     {410, 502, false, 96, 0.38},
                                     {422, 514, false, 96, 0.38}};

class FakeMeasurer : public cpu_render::TextMeasurer
{
public:
  m2::PointF Measure(std::string const & text, float fontSize) const override
  {
    return {text.size() * fontSize * 0.5f, fontSize};
  }
};

Viewport MakeScreen(Watch const & watch, m2::PointD const & position, double zoom, double headingDegrees,
                    double tiltDegrees, double panel = 0, bool isLow = true)
{
  Viewport screen{position, zoom, watch.m_width, watch.m_height};
  m2::PointD const size(watch.m_width, watch.m_height);
  auto const anchor = screen::GetFollowedAnchor(size, watch.m_isRound, panel, isLow);
  screen.m_centerOffsetPx = m2::PointF((anchor.x - 0.5) * size.x, (anchor.y - 0.5) * size.y);
  screen.m_heading = headingDegrees * std::numbers::pi / 180;
  screen.m_tilt = MakeTilt(tiltDegrees, watch.m_height);
  return screen;
}

m2::PointD Apply(Tilt::Matrix const & m, m2::PointD const & p)
{
  double const w = m[6] * p.x + m[7] * p.y + m[8];
  return {(m[0] * p.x + m[1] * p.y + m[2]) / w, (m[3] * p.x + m[4] * p.y + m[5]) / w};
}

UNIT_TEST(Tilt_Matrix)
{
  for (auto const & watch : kWatches)
  {
    for (double const degrees : {0.0, 20.0, 25.0, 30.0, 35.0})
    {
      Tilt const tilt = MakeTilt(degrees, watch.m_height);
      TEST_EQUAL(tilt.IsFlat(), degrees == 0, ());
      double const w = watch.m_width, up = -screen::kAheadHeight * watch.m_height,
                   down = (1 - screen::kAheadHeight) * watch.m_height;
      for (m2::PointD const & screen :
           {m2::PointD(-w / 2, up), {w / 2, up}, {-w / 2, down}, {w / 2, down}, {0, 0}, {30, -50}})
      {
        m2::PointD const ground = tilt.Unproject(screen);
        TEST(tilt.Project(ground).EqualDxDy(screen, 1e-9), (degrees, screen));
        // The matrices tell the same.
        TEST(Apply(tilt.GetInverse(), screen).EqualDxDy(ground, 1e-9), (degrees, screen));
        TEST(Apply(tilt.GetMatrix(), ground).EqualDxDy(screen, 1e-9), (degrees, screen));
      }
      // The scale is 1 at the position, less ahead; at the angles used the far edge is not shrunk to half: one level of
      // tiles is enough.
      TEST_EQUAL(tilt.GetScale(0), 1, ());
      double const far = tilt.GetScale(tilt.Unproject({0, up}).y);
      if (degrees > 0 && degrees <= kTiltBicycle)
        TEST(far < 0.75 && far > 0.5, (degrees, far));
    }
  }
  // Beside the camera and behind it: below the screen, not above it.
  Tilt const tilt = MakeTilt(30, 400);
  for (double const y : {700.0, 800.0, 5000.0})
    TEST_GREATER(tilt.Project({0, y}).y, 400, (y));
}

// The numbers of the study (docs/wearables_research/map_tilt.md): the way ahead at 25° and 30° against the flat map.
UNIT_TEST(Tilt_SeesFartherAhead)
{
  double const top = -0.75 * 394;
  TEST_ALMOST_EQUAL_ABS(MakeTilt(25, 394).Unproject({0, top}).y / top, 1.70, 0.01, ());
  TEST_ALMOST_EQUAL_ABS(MakeTilt(30, 394).Unproject({0, top}).y / top, 2.04, 0.01, ());
}

UNIT_TEST(Tilt_WhenAndHowMuch)
{
  // On an outing at the zooms of a walk and a ride and nearer, all of it; without one, none at any.
  for (double const zoom : {16.0, 16.5, 17.0, 18.0, 19.0})
  {
    TEST_EQUAL(GetTiltDegrees(true, false, zoom), 25, (zoom));
    TEST_EQUAL(GetTiltDegrees(true, true, zoom), 30, (zoom));
  }
  for (double zoom = 2; zoom <= 19; zoom += 0.5)
    TEST_EQUAL(GetTiltDegrees(false, true, zoom), 0, (zoom));
  // Less with each step out, never by a jump, down to the flat map.
  TEST_ALMOST_EQUAL_ABS(GetTiltDegrees(true, true, screen::kGuidedZoomMin), 15.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetTiltDegrees(true, false, screen::kDoubleTapOverviewZoom), 6.25, 1e-9, ());
  for (double zoom = 16; zoom > 12; zoom -= 0.1)
  {
    double const less = GetTiltDegrees(true, true, zoom) - GetTiltDegrees(true, true, zoom - 0.1);
    TEST(less > 0 && less < 1, (zoom, less));
  }
  TEST_EQUAL(GetTiltDegrees(true, true, 12), 0, ());
  TEST_EQUAL(GetTiltDegrees(true, true, 5), 0, ());
  // The trials' setting.
  TEST_EQUAL(GetTiltDegrees(true, true, 17, 0), 0, ());
  TEST_EQUAL(GetTiltDegrees(true, true, 17, 22), 22, ());
  TEST_EQUAL(GetTiltDegrees(true, true, 17, 60), kTiltMax, ());
  TEST_EQUAL(GetTiltDegrees(true, true, 17, 5), kTiltMin, ());
  TEST_EQUAL(GetTiltDegrees(true, true, 14, 22), 11, ());
  TEST_EQUAL(GetTiltDegrees(false, true, 17, 30), 0, ());

  // In and out within 0.3 s.
  double shown = 0;
  for (int i = 0; i < 18; ++i)
    shown = StepTilt(shown, 30, 1.0 / 60);
  TEST_ALMOST_EQUAL_ABS(shown, 30.0, 1e-9, ());
  TEST_EQUAL(StepTilt(shown, 0, 0.1), 20, ());
  TEST_EQUAL(StepTilt(5, 0, 0.1), 0, ());
}

// The position stays at its place at any heading, the tiles cover the screen with its margin and fit the cache.
UNIT_TEST(Tilt_Frame)
{
  // Both watches' cache of tiles, and that of a hot Apple Watch.
  size_t constexpr kCache = 24, kHotCache = 12;
  WearableFramework framework({});
  size_t most = 0, mostOnOuting = 0, mostFlat = 0;
  for (auto const & watch : kWatches)
  {
    for (double const degrees : {25.0, 30.0})
    {
      for (double const panel : {0.0, watch.m_panel})
      {
        for (double const zoom : {18.0, 17.0, 16.75, 16.5, 16.25, 15.51})
        {
          for (int heading = 0; heading < 360; heading += 10)
          {
            // Anywhere among the tiles.
            for (int i = 0; i < 4; ++i)
            {
              m2::PointD const position =
                  mercator::FromLatLon(46.6215, 14.2990) + m2::PointD(i % 2, i / 2) * 0.0012 + m2::PointD(1e-4, 2e-4);
              Viewport const screen = MakeScreen(watch, position, zoom, heading, degrees, panel);
              Frame const frame = WearableFramework::GetFrame(screen, watch.m_margin);
              Viewport const tilted = frame.GetTilted();
              m2::PointF const corner = frame.m_screen.LeftBottom();
              m2::PointF const place = m2::PointF(watch.m_width / 2.0, watch.m_height / 2.0) + screen.m_centerOffsetPx;
              TEST(framework.ToScreen(screen, position).EqualDxDy(place, 1e-2f), ());
              TEST(framework.ToScreen(tilted, position).EqualDxDy(place + corner, 1e-2f), ());

              auto const tiles = framework.GetVisibleTiles(frame);
              m2::RectF const picture(0, 0, frame.m_ground.m_widthPx, frame.m_ground.m_heightPx);
              float const w = watch.m_width, h = watch.m_height;
              for (float share = 0; share <= 1; share += 0.125f)
              {
                for (auto const & px : {m2::PointF(share * w, 0), m2::PointF(share * w, h), m2::PointF(0, share * h),
                                        m2::PointF(w, share * h), m2::PointF(w / 2, share * h)})
                {
                  m2::PointD const p = framework.FromScreen(screen, px);
                  TEST(framework.ToScreen(screen, p).EqualDxDy(px, 1e-2f), (heading, px));
                  TEST(framework.ToScreen(tilted, p).EqualDxDy(px + corner, 2e-2f), (heading, px));
                  // Within the picture by the margin.
                  m2::RectF inner = picture;
                  inner.Inflate(-(watch.m_margin - 1.0f), -(watch.m_margin - 1.0f));
                  TEST(inner.IsPointInside(framework.ToScreen(frame.m_ground, p)), (heading, px));
                  TEST(std::any_of(tiles.begin(), tiles.end(), [&](VisibleTile const & t)
                  { return cpu_render::GetTileRect(t.m_key).IsPointInside(p); }),
                       (watch.m_width, degrees, zoom, heading, px));
                }
              }
              TEST_LESS_OR_EQUAL(tiles.size(), kCache, (watch.m_width, degrees, panel, zoom, heading));
              most = std::max(most, tiles.size());
              if (zoom >= 17)
                mostOnOuting = std::max(mostOnOuting, tiles.size());
              mostFlat =
                  std::max(mostFlat, framework
                                         .GetVisibleTiles(WearableFramework::GetFrame(
                                             MakeScreen(watch, position, zoom, heading, 0, panel), watch.m_margin))
                                         .size());
            }
          }
        }
      }
    }
  }
  // A hot watch keeps all that a walk or a ride shows, or each frame would render tiles again.
  TEST_LESS_OR_EQUAL(mostOnOuting, kHotCache, ());
  LOG(LINFO, ("Tiles at most: tilted", most, "at the zooms of a walk and a ride", mostOnOuting, "flat", mostFlat, "of",
              kCache, "or", kHotCache));
}

// Zoomed out and moved away from the position, its place then the screen's middle: the tiles of an outing's map, at the
// tilt of each zoom, against those of the flat one.
UNIT_TEST(Tilt_TilesAtEveryZoom)
{
  // No more than those of the flat map there, or than at the zooms of a walk and a ride.
  size_t constexpr kHotCache = 12;
  WearableFramework framework({});
  for (double zoom = 18; zoom >= 11; zoom -= 0.25)
  {
    size_t low = 0, moved = 0, flat = 0;
    for (auto const & watch : kWatches)
    {
      for (int i = 0; i < 16; ++i)
      {
        double const tile = 360 / std::exp2(zoom);
        m2::PointD const position =
            mercator::FromLatLon(46.6215, 14.2990) + m2::PointD(i % 4, i / 4) * (tile / 4) + m2::PointD(1e-5, 2e-5);
        double const degrees = GetTiltDegrees(true /* isOuting */, true /* isBicycle */, zoom);
        auto const count = [&](Viewport const & screen)
        { return framework.GetVisibleTiles(WearableFramework::GetFrame(screen, watch.m_margin)).size(); };
        for (int heading = 0; heading < 360; heading += 15)
        {
          low = std::max(low, count(MakeScreen(watch, position, zoom, heading, degrees, watch.m_panel)));
          flat = std::max(flat, count(MakeScreen(watch, position, zoom, heading, 0, watch.m_panel)));
        }
        // Moved, the map is north up.
        moved = std::max(moved, count(MakeScreen(watch, position, zoom, 0, degrees, 0, false /* isLow */)));
      }
    }
    LOG(LINFO, ("Tiles at most at", zoom, "following", low, "moved away", moved, "flat", flat));
    TEST_LESS_OR_EQUAL(std::max(low, moved), std::max(flat, kHotCache), (zoom, low, moved));
  }
}

// The picture is a rectangle, its tiles fill only the ground seen: a corner of the screen outside of it has none.
UNIT_TEST(Tilt_FrameIsSeen)
{
  WearableFramework framework({});
  m2::PointD const position = mercator::FromLatLon(46.6215, 14.2990);
  for (auto const & watch : kWatches)
  {
    float const w = watch.m_width, h = watch.m_height;
    auto const isSeen = [&](Frame const & frame, Viewport const & screen)
    {
      std::vector<m2::PointF> corners;
      for (auto const & corner : {m2::PointF(0, 0), m2::PointF(w, 0), m2::PointF(w, h), m2::PointF(0, h)})
        corners.push_back(framework.ToScreen(frame.m_ground, framework.FromScreen(screen, corner)));
      return WearableFramework::IsSeen(frame, corners, watch.m_margin / 2.0f);
    };
    for (double const degrees : {0.0, 25.0, 30.0})
    {
      auto const at = [&](double heading) { return MakeScreen(watch, position, 17, heading, degrees, watch.m_panel); };
      Frame const frame = WearableFramework::GetFrame(at(0), watch.m_margin);
      TEST(isSeen(frame, at(0)) && isSeen(frame, at(3)), (w, degrees));
      TEST(!isSeen(frame, at(40)) && !isSeen(frame, at(-40)), (w, degrees));
      // Leaving the tilt the same picture fills the screen.
      TEST(isSeen(frame, MakeScreen(watch, position, 17, 0, 0, watch.m_panel)), (w, degrees));
    }
  }
  // Beside the ground seen near the user, but on the picture.
  Frame const frame = WearableFramework::GetFrame(MakeScreen(kWatches[2], position, 17, 0, 30), 96);
  float const bottom = frame.m_ground.m_heightPx - 1.0f;
  TEST(!WearableFramework::IsSeen(frame, {{1, bottom}}, 0), ());
  TEST(WearableFramework::IsSeen(frame, {{frame.m_ground.m_widthPx / 2.0f, bottom - 1}}, 0), ());
}

// As flat, what is composed for a screen is what it was.
UNIT_TEST(Tilt_FlatFrame)
{
  Viewport const screen = MakeScreen(kWatches[0], mercator::FromLatLon(46.6215, 14.2990), 17, 40, 0);
  Frame const frame = WearableFramework::GetFrame(screen, 96);
  TEST_EQUAL(frame.m_ground.m_widthPx, 384 + 192, ());
  TEST_EQUAL(frame.m_ground.m_heightPx, 384 + 192, ());
  TEST_EQUAL(frame.m_ground.m_centerOffsetPx, screen.m_centerOffsetPx, ());
  TEST(frame.m_seen.empty(), ());
  TEST(frame.m_screen == m2::RectF(96, 96, 480, 480), ());
}

// The labels stand clear of each other as the screen shows them tilted, and a tap where one is seen finds it.
UNIT_TEST(Tilt_LabelsAndTaps)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  FakeMeasurer const measurer;
  m2::PointD const position = mercator::FromLatLon(53.8983673, 27.560646);
  size_t found = 0, badges = 0, capsules = 0;
  for (double const zoom : {15.0, 16.0, 17.0})
  {
    for (int heading = 0; heading < 360; heading += 60)
    {
      for (bool const isOuting : {false, true})
      {
        framework.SetOuting({isOuting, position, 324, false, {324, 394}});
        Frame const frame = WearableFramework::GetFrame(MakeScreen(kWatches[2], position, zoom, heading, 30), 96);
        auto const tiles = framework.GetVisibleTiles(frame);
        for (auto const & tile : tiles)
          framework.RenderTile(tile.m_key);
        auto const placed = framework.PlaceOverlays(frame, tiles, measurer);
        badges += placed.m_badges.size();
        capsules += placed.m_capsules.size();
        m2::PointD const anchor(m2::PointF(frame.m_ground.m_widthPx / 2.0f, frame.m_ground.m_heightPx / 2.0f) +
                                frame.m_ground.m_centerOffsetPx);
        auto const toScreen = [&](m2::PointF const & p)
        { return m2::PointF(anchor + frame.m_tilt.Project(m2::PointD(p) - anchor)); };
        std::vector<m2::RectF> drawn;
        auto const add = [&](m2::RectF rect)
        {
          rect.Offset(toScreen(rect.Center()) - rect.Center());
          // Rounding aside.
          rect.Inflate(-0.5f, -0.5f);
          for (auto const & other : drawn)
            TEST(!rect.IsIntersect(other), (zoom, heading, isOuting, rect, other));
          drawn.push_back(rect);
        };
        for (auto const & symbol : placed.m_symbols)
          add(symbol.m_rect);
        for (auto const & capsule : placed.m_capsules)
          add(capsule.m_rect);
        for (auto const & badge : placed.m_badges)
        {
          m2::PointF const radius(badge.m_radius, badge.m_radius);
          add({badge.m_center - radius, badge.m_center + radius});
        }
        for (auto const & text : placed.m_texts)
        {
          if (text.m_angle != 0)
            continue;
          m2::PointF const half = measurer.Measure(text.m_text, text.m_style.m_fontSize) / 2.0f;
          add({text.m_center - half, text.m_center + half});
        }
        for (auto const & target : placed.m_targets)
        {
          if (target.m_name.empty() && !target.m_featureId.IsValid())
            continue;
          // The finger comes to the picture's point through the screen's, as the watches bring it.
          m2::PointF const tap = target.m_rect.Center();
          auto const tapped = WearableFramework::GetTapped(frame, placed, tap, 1 /* radiusPx */, 16);
          TEST(tapped.m_target == &target, (zoom, heading, target.m_name));
          ++found;
        }
      }
    }
  }
  LOG(LINFO, ("Tapped", found, "badges", badges, "capsules", capsules));
  TEST_GREATER(found, 20, ());
  TEST_GREATER(badges + capsules, 0, ());
}
}  // namespace tilt_tests
