#include "testing/testing.hpp"

#include "wearable/scale_ring.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/locale.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace scale_ring_tests
{
using namespace wearable;
using measurement_utils::Units;

std::string Text(std::string number, std::string const & units)
{
  if (auto const point = number.find('.'); point != std::string::npos)
    number.replace(point, 1, platform::GetCurrentLocale().m_decimalSeparator);
  return number + platform::kNarrowNonBreakingSpace + units;
}

UNIT_TEST(ScaleRing_MetersPerPixel)
{
  // The equator in the 512 pixels of the only tile of zoom 0.
  TEST_ALMOST_EQUAL_ABS(GetMetersPerPixel(0, 0, 512), 40'074'156.0 / 512, 1.0, ());
  // Each level is twice as near, and a parallel at 60° half as long.
  TEST_ALMOST_EQUAL_ABS(GetMetersPerPixel(0, 16, 512) / GetMetersPerPixel(0, 17, 512), 2.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetMetersPerPixel(60, 16, 512) / GetMetersPerPixel(0, 16, 512), 0.5, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetMetersPerPixel(-60, 16.5, 512), GetMetersPerPixel(60, 16.5, 512), 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetMetersPerPixel(0, 16, 384) / GetMetersPerPixel(0, 16, 512), 512.0 / 384, 1e-9, ());
}

// The same as the map's own projection: two points at the height of the screen's middle.
UNIT_TEST(ScaleRing_MetersPerPixelAsTheMap)
{
  WearableFramework const framework({});
  for (double const lat : {0.0, 46.62, -33.9, 69.6})
  {
    for (double const zoom : {10.0, 14.5, 19.0})
    {
      Viewport const viewport{mercator::FromLatLon(lat, 14.3), zoom, 324, 394};
      float constexpr kPixels = 100;
      auto const left = framework.FromScreen(viewport, m2::PointF(112, 197));
      auto const right = framework.FromScreen(viewport, m2::PointF(112 + kPixels, 197));
      double const expected = mercator::DistanceOnEarth(left, right) / kPixels;
      TEST_ALMOST_EQUAL_ABS(GetMetersPerPixel(lat, zoom, framework.GetTileSizePx()) / expected, 1.0, 1e-3, (lat, zoom));
    }
  }
}

// The ring stays, the distance changes.
UNIT_TEST(ScaleRing_OneSize)
{
  for (double const side : {120.0, 324.0, 480.0})
    for (double scale = 0.05; scale < 10'000; scale *= 1.01)
      TEST_EQUAL(GetScaleRing(scale, side, Units::Metric).m_radiusPx, 0.26 * side, (side, scale));
}

UNIT_TEST(ScaleRing_Texts)
{
  auto const getText = [](double meters, Units units)
  {
    double constexpr kSidePx = 300;
    auto const ring = GetScaleRing(meters / GetScaleRing(1, kSidePx, units).m_radiusPx, kSidePx, units);
    return ring.m_text;
  };
  for (auto const & [meters, number, unit] :
       std::vector<std::tuple<double, std::string, std::string>>{{8.46, "8.5", "m"},
                                                                 {9.96, "10", "m"},
                                                                 {84.7, "85", "m"},
                                                                 {99.6, "100", "m"},
                                                                 {343, "340", "m"},
                                                                 {994, "990", "m"},
                                                                 {996, "1.0", "km"},
                                                                 {1240, "1.2", "km"},
                                                                 {12'400, "12", "km"},
                                                                 {1'240'000, "1200", "km"}})
    TEST_EQUAL(getText(meters, Units::Metric), Text(number, unit), (meters));

  double constexpr kFoot = 0.3048, kMile = 1609.344;
  for (auto const & [meters, number, unit] :
       std::vector<std::tuple<double, std::string, std::string>>{{84.7 * kFoot, "85", "ft"},
                                                                 {1240 * kFoot, "1200", "ft"},
                                                                 {0.49 * kMile, "2600", "ft"},
                                                                 {0.501 * kMile, "0.50", "mi"},
                                                                 {0.746 * kMile, "0.75", "mi"},
                                                                 {1.24 * kMile, "1.2", "mi"},
                                                                 {124 * kMile, "120", "mi"}})
    TEST_EQUAL(getText(meters, Units::Imperial), Text(number, unit), (meters));
}

// The number is the distance within 5 % at every place and zoom.
UNIT_TEST(ScaleRing_Error)
{
  for (double const lat : {0.0, 46.62, 60.0, 85.0, 90.0, -90.0})
  {
    for (double zoom = WearableFramework::kMinZoom; zoom <= WearableFramework::kMaxZoom; zoom += 0.01)
    {
      double const scale = GetMetersPerPixel(lat, zoom, 512);
      TEST_GREATER(scale, 0, (lat, zoom));
      auto const ring = GetScaleRing(scale, 324, Units::Metric);
      std::string text = ring.m_text;
      std::ranges::replace(text, ',', '.');
      double const meters = std::stod(text) * (text.ends_with("km") ? 1000 : 1);
      TEST_LESS_OR_EQUAL(std::abs(meters / (scale * ring.m_radiusPx) - 1), 0.0501, (lat, zoom, ring.m_text));
    }
  }
}

m2::RectD GetBox(m2::PointD const & middle, m2::PointD const & size)
{
  return m2::RectD(middle - size / 2, middle + size / 2);
}

ScaleRingShape GetFlatShape(m2::PointD const & center, double radius, m2::PointD const & text,
                            screen::Screen const & screen)
{
  return GetScaleRingShape(center, radius, {}, {162, 197}, text, screen);
}

// A circle with a gap for the text, the text in its middle.
UNIT_TEST(ScaleRing_Shape)
{
  screen::Screen const watch{m2::RectD(0, 0, 324, 394), false, {}, 2};
  for (m2::PointD const & center : {m2::PointD(162, 197), m2::PointD(200, 150)})
  {
    double constexpr kRadius = 80;
    m2::PointD const text(70, 30);
    auto const shape = GetFlatShape(center, kRadius, text, watch);
    double const diagonal = kRadius / std::numbers::sqrt2;
    TEST(shape.m_textCenter.EqualDxDy(center + m2::PointD(diagonal, diagonal), 1e-6), (shape.m_textCenter));
    // The gap of 2 points.
    auto const box = m2::Inflate(GetBox(shape.m_textCenter, text), 4.0, 4.0);
    for (auto const & point : shape.m_line)
    {
      TEST_ALMOST_EQUAL_ABS(point.Length(center), kRadius, 0.1, (point));
      TEST(!m2::Inflate(box, -1e-6, -1e-6).IsPointInside(point), (point, box));
    }
    // It goes to the box and from it.
    for (auto const & end : {shape.m_line.front(), shape.m_line.back()})
      TEST(m2::Inflate(box, 1e-6, 1e-6).IsPointInside(end), (end, box));
    // The other side is whole.
    TEST(std::ranges::any_of(shape.m_line, [&](m2::PointD const & point)
    { return point.EqualDxDy(center - m2::PointD(diagonal, diagonal), 1e-6); }),
         ());
  }
}

// It lies on the leaned map: lower, nearer, it is wider; around the anchor as wide as on the flat one.
UNIT_TEST(ScaleRing_ShapeOnTheLeanedMap)
{
  screen::Screen const watch{m2::RectD(0, 0, 324, 394), false, {}, 2};
  Tilt const tilt = MakeTilt(25, 394);
  m2::PointD const anchor(162, 280);
  double constexpr kRadius = 80;
  auto const shape = GetScaleRingShape(anchor, kRadius, tilt, anchor, {60, 30}, watch);
  double top = 1e9, left = 1e9;
  for (auto const & point : shape.m_line)
  {
    TEST_ALMOST_EQUAL_ABS(tilt.Unproject(point - anchor).Length(), kRadius, 0.5, (point));
    top = std::min(top, point.y);
    left = std::min(left, point.x);
  }
  TEST_LESS(anchor.y - top, kRadius * std::cos(math::DegToRad(25.0)), ());
  TEST_ALMOST_EQUAL_ABS(anchor.x - left, kRadius, 2.0, ());
}

// A small ring: the text goes out of it, the same way, off the position's mark, and the line is whole.
UNIT_TEST(ScaleRing_TextLeavesTheMarkAlone)
{
  screen::Screen const watch{m2::RectD(0, 0, 324, 394), false, {}, 2};
  m2::PointD const center(162, 197), text(70, 30);
  auto const [line, place] = GetFlatShape(center, 28, text, watch);
  TEST(screen::IsNameClearOf(center, 24, GetBox(place, text)), (place));
  TEST_ALMOST_EQUAL_ABS(place.x - center.x, place.y - center.y, 1e-6, ());
  auto const whole = GetFlatShape(center, 28, text, {m2::RectD(0, 0, 0, 0), false, {}, 2}).m_line;
  TEST(!line.empty() && !whole.empty(), ());

  // The mark takes the middle of the ring, the text is far out of it.
  auto const small = GetFlatShape(center, 10, text, watch).m_line;
  TEST(small.front().EqualDxDy(small.back(), 1e-9), ());
}

// Wherever the ring is, its text is whole on the screen and clear of what lies over the map, on the line.
UNIT_TEST(ScaleRing_TextOnTheSeenPart)
{
  m2::PointD const text(76, 30);
  // The panel at the left with the clock's band; the position in the middle of the rest, and low.
  std::vector<m2::RectD> const controls = {{0, 0, 124, 394}, {0, 0, 324, 70}};
  for (bool const isRound : {false, true})
  {
    double const height = isRound ? 324 : 394;
    screen::Screen const watch{m2::RectD(0, 0, 324, height), isRound, controls, 2};
    for (double const y : {0.5, 0.7})
    {
      for (double const radius : {40.0, 60.0, 80.0})
      {
        m2::PointD const center(224, y * height);
        auto const place = GetFlatShape(center, radius, text, watch).m_textCenter;
        auto const box = GetBox(place, text);
        TEST_GREATER(place.Length(center), radius - 1e-6, (isRound, y, box));
        TEST_GREATER(box.minX(), 124, (isRound, y, radius, box));
        TEST_GREATER(box.minY(), 70, (isRound, y, radius, box));
        TEST_LESS(box.maxX(), 324, (isRound, y, radius, box));
        TEST_LESS(box.maxY(), height, (isRound, y, radius, box));
        if (isRound)
          for (auto const & corner : {box.LeftTop(), box.RightTop(), box.LeftBottom(), box.RightBottom()})
            TEST_LESS(corner.Length({162, 162}), 162, (y, radius, box));
      }
    }
  }
}

// As on the smallest watch while a track is recorded: right below while there is room, above the name of the way.
UNIT_TEST(ScaleRing_TextBesideThePanel)
{
  screen::Screen watch{m2::RectD(0, 0, 324, 394), false, {{0, 0, 124, 394}, {0, 0, 324, 56}, {0, 366, 324, 394}}, 2};
  m2::PointD const center(224, 296), text(76, 31);
  for (double const radius : {40.0, 45.0, 50.0})
  {
    auto const place = GetFlatShape(center, radius, text, watch).m_textCenter;
    TEST_GREATER(place.x, center.x, (radius));
    TEST_GREATER(place.y, center.y, (radius));
  }
  m2::RectD const name(134, 328, 314, 358);
  watch.m_controls.push_back(name);
  for (double const radius : {40.0, 50.0, 80.0})
  {
    auto const place = GetFlatShape(center, radius, text, watch).m_textCenter;
    TEST_GREATER(place.x, center.x, (radius));
    TEST_LESS(GetBox(place, text).maxY(), name.minY(), (radius));
  }
}

// No place at all: over a control rather than not on the screen, and right below where the ring is not on it.
UNIT_TEST(ScaleRing_TextWithoutPlace)
{
  m2::PointD const center(162, 197), text(70, 30);
  screen::Screen const covered{m2::RectD(0, 0, 324, 394), false, {{0, 0, 324, 394}}, 2};
  for (double const radius : {80.0, 1000.0})
  {
    double const diagonal = radius / std::numbers::sqrt2;
    TEST(GetFlatShape(center, radius, text, covered)
             .m_textCenter.EqualDxDy(center + m2::PointD(diagonal, diagonal), 1e-6),
         (radius));
  }
}

UNIT_TEST(ScaleRing_RoomOfTheWholeScreen)
{
  for (bool const isRound : {false, true})
  {
    auto const room = GetScaleRingRoom({384, 384}, isRound, 0, {});
    TEST_EQUAL(room.m_center, m2::PointD(192, 192), (isRound));
    TEST_ALMOST_EQUAL_ABS(room.m_sidePx, 384.0, 1e-9, (isRound));
  }
  TEST_ALMOST_EQUAL_ABS(GetScaleRingRoom({324, 394}, false, 0, {}).m_sidePx, 324.0, 1e-9, ());
}

// The panel takes 120 pixels: around the position in the middle of the rest, and the same once the map is moved.
UNIT_TEST(ScaleRing_RoomBesideThePanel)
{
  double constexpr kPanel = 120.0 / 384;
  for (bool const isRound : {false, true})
  {
    for (std::optional<m2::PointD> const & followed : {std::optional(m2::PointD(252, 192)), {}})
    {
      auto const room = GetScaleRingRoom({384, 384}, isRound, kPanel, followed);
      TEST(room.m_center.EqualDxDy({252, 192}, 1e-6), (isRound, room.m_center));
      TEST_ALMOST_EQUAL_ABS(room.m_sidePx, 264.0, 1e-6, (isRound));
    }
  }
}

// 60 to the right of and 80 below the middle: 100 from it, so 92 to the rim.
UNIT_TEST(ScaleRing_RoomOfALowPosition)
{
  double constexpr kPanel = 120.0 / 384;
  m2::PointD const low(252, 272);
  TEST_ALMOST_EQUAL_ABS(GetScaleRingRoom({384, 384}, true, kPanel, low).m_sidePx, 184.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(GetScaleRingRoom({384, 384}, false, kPanel, low).m_sidePx, 224.0, 1e-6, ());
}

// Wherever the map follows the position, its room is whole beside the panel, and there is always one to show.
UNIT_TEST(ScaleRing_RoomHoldsTheRing)
{
  for (bool const isRound : {false, true})
  {
    for (double const height : {324.0, 394.0})
    {
      m2::PointD const size(324, isRound ? 324 : height);
      for (double const panel : {0.0, 0.31, 0.38})
      {
        for (bool const isLow : {false, true})
        {
          auto const anchor = screen::GetFollowedAnchor(size, isRound, panel, isLow);
          m2::PointD const position(anchor.x * size.x, anchor.y * size.y);
          auto const room = GetScaleRingRoom(size, isRound, panel, position);
          TEST_EQUAL(room.m_center, position, ());
          TEST_GREATER(position.x - room.m_sidePx / 2, panel * size.x - 1e-6, (isRound, panel, isLow));
          for (int degrees = 0; degrees < 360; degrees += 5)
          {
            double const angle = math::DegToRad(static_cast<double>(degrees));
            m2::PointD const point =
                position + m2::PointD(std::cos(angle), std::sin(angle)) * (room.m_sidePx / 2 - 1e-6);
            TEST(m2::RectD({0, 0}, size).IsPointInside(point), (isRound, panel, isLow, point));
            if (isRound)
              TEST_LESS(point.Length(size / 2), size.x / 2, (panel, isLow, point));
          }
        }
      }
    }
  }
  // Gliding back from off the screen or under the panel.
  for (m2::PointD const & away : {m2::PointD(-500, 100), m2::PointD(20, 160), m2::PointD(162, 900)})
    TEST_ALMOST_EQUAL_ABS(GetScaleRingRoom({324, 324}, true, 0.31, away).m_sidePx, 0.3 * 324, 1e-6, (away));
}

UNIT_TEST(ScaleRing_Fader)
{
  ScaleRingFader fader;
  TEST(fader.IsSettled(), ());
  TEST_EQUAL(fader.Get(), 0, ());

  // Whole at once, for 1.5 s.
  fader.Aim();
  TEST_EQUAL(fader.Get(), 1, ());
  TEST(!fader.IsSettled(), ());
  fader.Step(1.49);
  TEST_EQUAL(fader.Get(), 1, ());

  // Gone in 0.4 s more.
  fader.Step(0.21);
  TEST_ALMOST_EQUAL_ABS(fader.Get(), 0.5, 1e-9, ());
  TEST(!fader.IsSettled(), ());
  fader.Step(0.21);
  TEST_EQUAL(fader.Get(), 0, ());
  TEST(fader.IsSettled(), ());
  fader.Step(1);
  TEST(fader.IsSettled(), ());
}

UNIT_TEST(ScaleRing_FaderZoomedAgain)
{
  ScaleRingFader fader;
  // Each change holds it anew, also while it fades.
  for (double const seconds : {1.0, 1.7})
  {
    fader.Aim();
    fader.Step(seconds);
  }
  TEST_LESS(fader.Get(), 1, ());
  fader.Aim();
  fader.Step(1.4);
  TEST_EQUAL(fader.Get(), 1, ());
  // The screen dimmed or the map hidden: at once.
  fader.Step(std::numeric_limits<double>::infinity());
  TEST(fader.IsSettled(), ());
  TEST_EQUAL(fader.Get(), 0, ());
}
}  // namespace scale_ring_tests
