#include "testing/testing.hpp"

#include "wearable/scale_ring.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/locale.hpp"

#include "geometry/mercator.hpp"

#include <cmath>
#include <limits>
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
