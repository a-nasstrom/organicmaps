#include "testing/testing.hpp"

#include "wearable/scale_ring.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/locale.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"

#include "base/math.hpp"

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace scale_ring_tests
{
using namespace wearable;
using measurement_utils::Units;

// The smallest watch, pixels.
double constexpr kSide = 324;

std::string Text(std::string const & number, std::string const & units)
{
  return number + platform::kNarrowNonBreakingSpace + units;
}

// The scale at which a ring of the radius takes this share of the screen's smaller side.
double ScaleAt(double meters, double share)
{
  return 2 * meters / (share * kSide);
}

double GetShare(ScaleRing const & ring, double metersPerPx)
{
  return 2 * ring.m_meters / (metersPerPx * kSide);
}

// Zoomed out from the nearest, the texts in their order, each once.
std::vector<std::string> GetTexts(Units units, double maxMetersPerPx)
{
  std::vector<std::string> texts;
  for (double scale = 0.05; scale < maxMetersPerPx; scale *= 1.01)
  {
    auto const ring = GetScaleRing(scale, kSide, units);
    if (texts.empty() || texts.back() != ring.m_text)
      texts.push_back(ring.m_text);
  }
  return texts;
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

UNIT_TEST(ScaleRing_SeriesInMeters)
{
  std::vector<std::string> const expected = {
      Text("5", "m"),    Text("10", "m"),    Text("20", "m"),   Text("50", "m"),   Text("100", "m"),
      Text("200", "m"),  Text("500", "m"),   Text("1", "km"),   Text("2", "km"),   Text("5", "km"),
      Text("10", "km"),  Text("20", "km"),   Text("50", "km"),  Text("100", "km"), Text("200", "km"),
      Text("500", "km"), Text("1000", "km"), Text("2000", "km")};
  TEST_EQUAL(GetTexts(Units::Metric, 1e6), expected, ());
}

UNIT_TEST(ScaleRing_SeriesInFeet)
{
  std::vector<std::string> const expected = {
      Text("20", "ft"),   Text("50", "ft"),
      Text("100", "ft"),  Text("200", "ft"),
      Text("500", "ft"),  Text("1000", "ft"),
      Text("2000", "ft"), Text(measurement_utils::ToStringPrecision(0.5, 1), "mi"),
      Text("1", "mi"),    Text("2", "mi"),
      Text("5", "mi"),    Text("10", "mi"),
      Text("20", "mi"),   Text("50", "mi"),
      Text("100", "mi"),  Text("200", "mi"),
      Text("500", "mi"),  Text("1000", "mi"),
      Text("2000", "mi")};
  TEST_EQUAL(GetTexts(Units::Imperial, 1e6), expected, ());
}

UNIT_TEST(ScaleRing_Meters)
{
  TEST_EQUAL(GetScaleRing(ScaleAt(200, 0.6), kSide, Units::Metric).m_meters, 200, ());
  TEST_EQUAL(GetScaleRing(ScaleAt(1000, 0.6), kSide, Units::Metric).m_meters, 1000, ());
  TEST_ALMOST_EQUAL_ABS(GetScaleRing(ScaleAt(152.4, 0.6), kSide, Units::Imperial).m_meters, 152.4, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(GetScaleRing(ScaleAt(804.672, 0.6), kSide, Units::Imperial).m_meters, 804.672, 1e-6, ());
}

// The largest that is not wider than 80 % of the screen's smaller side.
UNIT_TEST(ScaleRing_Border)
{
  TEST_EQUAL(GetScaleRing(ScaleAt(200, 0.799), kSide, Units::Metric).m_meters, 200, ());
  TEST_EQUAL(GetScaleRing(ScaleAt(200, 0.801), kSide, Units::Metric).m_meters, 100, ());
  // The same map on a larger screen.
  TEST_EQUAL(GetScaleRing(ScaleAt(200, 0.801), kSide * 1.3, Units::Metric).m_meters, 200, ());
}

// Zoomed on and on, the shown ring grows or shrinks with the map before it gives way.
UNIT_TEST(ScaleRing_StaysWhileItFits)
{
  for (auto const units : {Units::Metric, Units::Imperial})
  {
    std::string const name(DebugPrint(units));
    for (double const step : {1.003, 1 / 1.003})
    {
      double const from = step > 1 ? 0.15 : 19'000;
      double const to = step > 1 ? 19'000 : 0.15;
      double shown = 0;
      size_t changes = 0;
      for (double scale = from; step > 1 ? scale < to : scale > to; scale *= step)
      {
        auto const ring = GetScaleRing(scale, kSide, units, shown);
        TEST_LESS_OR_EQUAL(GetShare(ring, scale), 0.8, (name, scale, ring.m_text));
        TEST_GREATER_OR_EQUAL(GetShare(ring, scale), 0.28, (name, scale, ring.m_text));
        if (shown != 0 && ring.m_meters != shown)
        {
          ++changes;
          TEST_EQUAL(ring.m_meters > shown, step > 1, (name, scale, ring.m_text));
          // Back a little at the border, and the new one stays.
          TEST_EQUAL(GetScaleRing(scale / 1.05, kSide, units, ring.m_meters).m_meters, ring.m_meters, (name, scale));
          TEST_EQUAL(GetScaleRing(scale * 1.05, kSide, units, ring.m_meters).m_meters, ring.m_meters, (name, scale));
        }
        shown = ring.m_meters;
      }
      TEST_GREATER(changes, 14, (name, step));
    }
  }
}

UNIT_TEST(ScaleRing_OtherUnitsDoNotKeepTheShownOne)
{
  double const scale = ScaleAt(200, 0.6);
  TEST_EQUAL(GetScaleRing(scale, kSide, Units::Imperial, 200).m_text, Text("500", "ft"), ());
  // Nor does one of another place, far from this scale.
  TEST_EQUAL(GetScaleRing(scale, kSide, Units::Metric, 5000).m_meters, 200, ());
  TEST_EQUAL(GetScaleRing(scale, kSide, Units::Metric, 10).m_meters, 200, ());
}

// Every place and zoom of the map on every screen has a ring that fits.
UNIT_TEST(ScaleRing_FitsEverywhere)
{
  for (auto const units : {Units::Metric, Units::Imperial})
  {
    std::string const name(DebugPrint(units));
    for (double const lat : {0.0, 46.62, 60.0, 85.0, 90.0, -90.0})
    {
      for (double const zoom : {WearableFramework::kMinZoom, 16.0, WearableFramework::kMaxZoom})
      {
        for (double const side : {324.0, 422.0, 480.0})
        {
          double const scale = GetMetersPerPixel(lat, zoom, 512);
          TEST_GREATER(scale, 0, (lat, zoom));
          auto const ring = GetScaleRing(scale, side, units);
          double const share = 2 * ring.m_meters / (scale * side);
          TEST_LESS_OR_EQUAL(share, 0.8, (name, lat, zoom, side, ring.m_text));
          TEST_GREATER(share, 0.28, (name, lat, zoom, side, ring.m_text));
        }
      }
    }
  }
  TEST_EQUAL(GetScaleRing(GetMetersPerPixel(0, 2, 512), kSide, Units::Metric).m_text, Text("2000", "km"), ());
  TEST_EQUAL(GetScaleRing(GetMetersPerPixel(0, 19, 512), kSide, Units::Metric).m_text, Text("10", "m"), ());
}

// The points of a ring on the screen, from right below its center on clockwise, as GetScaleRingLine's on the flat map.
std::vector<m2::PointD> MakeLine(m2::PointD const & center, double radius)
{
  std::vector<m2::PointD> line;
  for (int i = 0; i < 48; ++i)
  {
    double const angle = math::DegToRad(45 + i * 7.5);
    line.emplace_back(center.x + radius * std::cos(angle), center.y + radius * std::sin(angle));
  }
  return line;
}

m2::RectD GetBox(m2::PointD const & middle, m2::PointD const & size)
{
  return m2::RectD(middle - size / 2, middle + size / 2);
}

UNIT_TEST(ScaleRing_Line)
{
  for (ms::LatLon const center : {ms::LatLon(0, 0), ms::LatLon(46.62, 14.3), ms::LatLon(-80, 179.9)})
  {
    for (double const meters : {10.0, 500.0, 200'000.0})
    {
      auto const line = GetScaleRingLine(center, meters, 0);
      TEST_EQUAL(line.size(), 48, ());
      for (auto const & point : line)
      {
        TEST_ALMOST_EQUAL_ABS(ms::DistanceOnEarth(center, point) / meters, 1.0, 1e-3, (center, meters, point));
        // Not on the other side of the map.
        TEST_LESS(std::abs(point.m_lon - center.m_lon), 90, (center, meters, point));
      }
    }
  }
}

// The first point is right of and below the center however the map is turned, and the line is as wide as told.
UNIT_TEST(ScaleRing_LineOnTheScreen)
{
  WearableFramework const framework({});
  ms::LatLon const center(46.62, 14.3);
  double constexpr kMeters = 200;
  for (double const heading : {0.0, 90.0, 200.0})
  {
    Viewport viewport{mercator::FromLatLon(center), 16, 324, 394};
    viewport.m_heading = math::DegToRad(heading);
    double const radius = kMeters / GetMetersPerPixel(center.m_lat, 16, framework.GetTileSizePx());
    std::vector<m2::PointD> points;
    for (auto const & point : GetScaleRingLine(center, kMeters, heading))
      points.emplace_back(framework.ToScreen(viewport, mercator::FromLatLon(point)));
    auto const expected = MakeLine({162, 197}, radius);
    for (size_t i = 0; i < points.size(); ++i)
      TEST_LESS(points[i].Length(expected[i]), 0.5, (heading, i, points[i], expected[i]));
  }
}

UNIT_TEST(ScaleRing_TextRightBelow)
{
  screen::Screen const watch{m2::RectD(0, 0, 324, 394), false, {}, 2};
  m2::PointD const center(162, 197), text(70, 30);
  auto const line = MakeLine(center, 80);
  TEST_EQUAL(GetScaleRingTextPlace(line, center, text, watch), line.front(), ());
}

// A small ring: the text goes out of it, the same way, off the position's mark.
UNIT_TEST(ScaleRing_TextLeavesTheMarkAlone)
{
  screen::Screen const watch{m2::RectD(0, 0, 324, 394), false, {}, 2};
  m2::PointD const center(162, 197), text(70, 30);
  auto const line = MakeLine(center, 28);
  auto const place = GetScaleRingTextPlace(line, center, text, watch);
  TEST(screen::IsNameClearOf(center, 24, GetBox(place, text)), (place));
  TEST_ALMOST_EQUAL_ABS(place.x - center.x, place.y - center.y, 1e-6, ());
  TEST_LESS(place.Length(line.front()), 30, (place));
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
        auto const place = GetScaleRingTextPlace(MakeLine(center, radius), center, text, watch);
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
    auto const place = GetScaleRingTextPlace(MakeLine(center, radius), center, text, watch);
    TEST_GREATER(place.x, center.x, (radius));
    TEST_GREATER(place.y, center.y, (radius));
  }
  m2::RectD const name(134, 328, 314, 358);
  watch.m_controls.push_back(name);
  for (double const radius : {40.0, 50.0, 80.0})
  {
    auto const place = GetScaleRingTextPlace(MakeLine(center, radius), center, text, watch);
    TEST_GREATER(place.x, center.x, (radius));
    TEST_LESS(GetBox(place, text).maxY(), name.minY(), (radius));
  }
}

// No place at all: over a control rather than not on the screen, and right below where the ring is not on it.
UNIT_TEST(ScaleRing_TextWithoutPlace)
{
  m2::PointD const center(162, 197), text(70, 30);
  screen::Screen const covered{m2::RectD(0, 0, 324, 394), false, {{0, 0, 324, 394}}, 2};
  auto const line = MakeLine(center, 80);
  TEST_EQUAL(GetScaleRingTextPlace(line, center, text, covered), line.front(), ());
  auto const wide = MakeLine(center, 1000);
  TEST_EQUAL(GetScaleRingTextPlace(wide, center, text, covered), wide.front(), ());
  // Points at the center itself, as beyond the map's edge.
  auto const place = GetScaleRingTextPlace(MakeLine(center, 0), center, text, covered);
  TEST(screen::IsNameClearOf(center, 24, GetBox(place, text)), (place));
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

// Wherever the map follows the position, the largest ring is whole beside the panel, and there is always one to show.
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
          for (auto const & point : MakeLine(position, room.m_sidePx / 2 - 1e-6))
          {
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
