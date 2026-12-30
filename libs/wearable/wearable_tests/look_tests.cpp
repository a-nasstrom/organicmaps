#include "testing/testing.hpp"

#include "wearable/look.hpp"

#include "base/timegm.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace look_tests
{
using namespace wearable;
using Color = Look::Color;

std::vector<View> const kViews = {View::Light, View::Dark, View::NeonBlue, View::Roadster};

double Channel(Color color, int shift)
{
  return ((color >> shift) & 0xFF) / 255.0;
}

// `color` over an opaque `under`, as it is seen.
Color Over(Color color, Color under)
{
  double const alpha = Channel(color, 24);
  Color result = 0xFF000000;
  for (int const shift : {16, 8, 0})
  {
    double const mixed = Channel(color, shift) * alpha + Channel(under, shift) * (1 - alpha);
    result |= static_cast<Color>(std::lround(mixed * 255)) << shift;
  }
  return result;
}

// Of the web's accessibility guidelines (WCAG 2), of opaque colors.
double Luminance(Color color)
{
  auto const linear = [&](int shift)
  {
    double const c = Channel(color, shift);
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * linear(16) + 0.7152 * linear(8) + 0.0722 * linear(0);
}

double Contrast(Color text, Color surface)
{
  auto const [low, high] = std::minmax({Luminance(Over(text, surface)), Luminance(surface)});
  return (high + 0.05) / (low + 0.05);
}

UNIT_TEST(Look_Contrast)
{
  TEST_ALMOST_EQUAL_ABS(Contrast(0xFFFFFFFF, 0xFF000000), 21.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(Contrast(0xFF777777, 0xFFFFFFFF), 4.48, 0.01, ());
  // Half of the white over the black.
  TEST_EQUAL(Over(0x80FFFFFF, 0xFF000000), 0xFF808080, ());
}

UNIT_TEST(Look_EveryRoleIsSet)
{
  TEST_EQUAL(kViews.size(), static_cast<size_t>(View::Count), ());
  for (auto const view : kViews)
  {
    auto const colors = GetColors(GetLook(view));
    for (size_t i = 0; i < colors.size(); ++i)
    {
      TEST_NOT_EQUAL(colors[i], 0, (view, i));
      // Not one forgotten its alpha.
      TEST_NOT_EQUAL(colors[i] >> 24, 0, (view, i));
    }
  }
}

UNIT_TEST(Look_MapStyleOfAView)
{
  TEST_EQUAL(GetMapStyle(View::Light, false), MapStyleDefaultLight, ());
  TEST_EQUAL(GetMapStyle(View::Dark, false), MapStyleDefaultDark, ());
  TEST_EQUAL(GetMapStyle(View::Light, true), MapStyleOutdoorsWatchLight, ());
  TEST_EQUAL(GetMapStyle(View::Dark, true), MapStyleOutdoorsWatchDark, ());
  for (bool const outdoors : {false, true})
  {
    TEST_EQUAL(GetMapStyle(View::NeonBlue, outdoors), MapStyleOutdoorsNeonBlue, ());
    TEST_EQUAL(GetMapStyle(View::Roadster, outdoors), MapStyleOutdoorsRoadster, ());
    for (auto const view : kViews)
      TEST_EQUAL(GetView(GetMapStyle(view, outdoors)), view, (outdoors));
  }
}

UNIT_TEST(Look_StopAsOnTheMap)
{
  for (auto const view : {View::NeonBlue, View::Roadster})
  {
    TEST(HasPlainMarks(view), (view));
    TEST_EQUAL(GetLook(view).m_stop, GetLook(view).m_route, (view));
    TEST_EQUAL(GetLook(view).m_start, GetLook(view).m_stop, (view));
  }
  for (uint8_t i = 0; i < static_cast<uint8_t>(View::Count); ++i)
  {
    auto const & look = GetLook(static_cast<View>(i));
    TEST_GREATER_OR_EQUAL(Contrast(look.m_stop, look.m_panel), 3, (i));
    TEST_GREATER_OR_EQUAL(Contrast(look.m_start, look.m_panel), 3, (i));
  }
}

UNIT_TEST(Look_ColorsInTheOrderOfTheFields)
{
  auto const & look = GetLook(View::NeonBlue);
  auto const colors = GetColors(look);
  TEST_EQUAL(colors.front(), look.m_panel, ());
  TEST_EQUAL(colors[1], look.m_panelEdge, ());
  TEST_EQUAL(colors.back(), look.m_otherWayOutline, ());
}

// The route's blue in white on the light map, white in a dark edge on the dark ones.
UNIT_TEST(Look_Position)
{
  auto const & light = GetLook(View::Light);
  TEST_EQUAL(light.m_position, light.m_route, ());
  TEST_EQUAL(light.m_positionRim, 0xFFFFFFFF, ());
  for (auto const view : {View::Dark, View::NeonBlue, View::Roadster})
  {
    TEST_EQUAL(GetLook(view).m_position, 0xFFFFFFFF, (view));
    TEST(GetLook(view).m_positionRim != 0xFFFFFFFF, (view));
  }
  // The A of a chosen start is of the edge's color on the position's.
  for (auto const view : kViews)
    TEST_GREATER_OR_EQUAL(Contrast(GetLook(view).m_positionRim, GetLook(view).m_position), 3.0, (view));
}

// The colors both apps had as constants before the looks: nothing changes on the screen but the position.
UNIT_TEST(Look_LightAndDarkAsBefore)
{
  for (auto const view : {View::Light, View::Dark})
  {
    auto const & look = GetLook(view);
    // user_layer.cpp.
    TEST_EQUAL(look.m_route, 0xFF2F7CF6, ());
    TEST_EQUAL(look.m_routeOutline, 0xFFFFFFFF, ());
    TEST_EQUAL(look.m_approach, 0xFF34C759, ());
    TEST_EQUAL(look.m_chevron, 0xE6FFFFFF, ());
    // Wear OS's screens.
    TEST_EQUAL(look.m_panel, 0xFF000000, ());
    TEST_EQUAL(look.m_cardSurface, 0x1FFFFFFF, ());
    TEST_EQUAL(look.m_primaryText, 0xFFFFFFFF, ());
    TEST_EQUAL(look.m_secondaryText, 0xB3FFFFFF, ());
    TEST_EQUAL(look.m_accent, 0xFFFF9F0A, ());
    TEST_EQUAL(look.m_action, 0xFF0A84FF, ());
    TEST_EQUAL(look.m_good, 0xFF30D158, ());
    TEST_EQUAL(look.m_danger, 0xFFFF453A, ());
    TEST_EQUAL(look.m_pause, 0xFFFFD60A, ());
    TEST_EQUAL(look.m_heart, 0xFFFF453A, ());
    TEST_EQUAL(look.m_fillText, 0xFF000000, ());
    TEST_EQUAL(look.m_turnSurface, 0xFF1F733D, ());
    TEST_EQUAL(look.m_noticeText, 0xFFFFFFFF, ());
    TEST_EQUAL(look.m_noticeSurface, 0xFF202124, ());
    TEST_EQUAL(look.m_goodSurface, 0xFF248A3D, ());
    TEST_EQUAL(look.m_warningSurface, 0xFFD97800, ());
    TEST_EQUAL(look.m_dangerSurface, 0xFFD6332B, ());
  }
}

// The turn's arrow leads along the route: of its color in every view, on both watches. The part of the panel's line
// that is done stands out of the rest.
UNIT_TEST(Look_SidePanel)
{
  for (auto const view : kViews)
  {
    auto const & look = GetLook(view);
    TEST_EQUAL(look.m_turnArrow, look.m_route, (view));
    TEST_GREATER_OR_EQUAL(Contrast(look.m_progressDone, Over(look.m_panelEdge, look.m_panel)), 1.5, (view));
  }
}

// Another way is told from the route and from its own outline.
UNIT_TEST(Look_OtherWay)
{
  for (auto const view : kViews)
  {
    auto const & look = GetLook(view);
    TEST_GREATER_OR_EQUAL(Contrast(look.m_otherWay, look.m_route), 1.5, (view));
    TEST_GREATER_OR_EQUAL(Contrast(look.m_otherWay, look.m_otherWayOutline), 1.5, (view));
  }
}

UNIT_TEST(Look_TextIsLegible)
{
  double constexpr kMinContrast = 4.5;
  for (auto const view : kViews)
  {
    auto const & look = GetLook(view);
    Color const card = Over(look.m_cardSurface, look.m_panel);
    // Black: the screen with the wrist down, under any view.
    for (auto const surface : {look.m_panel, card, Color{0xFF000000}})
    {
      for (auto const text : {look.m_primaryText, look.m_secondaryText, look.m_accent, look.m_action, look.m_good,
                              look.m_danger, look.m_pause, look.m_heart})
      {
        TEST_GREATER_OR_EQUAL(Contrast(text, surface), kMinContrast, (view, text, surface));
      }
    }
    for (auto const surface : {look.m_panel, Color{0xFF000000}})
      TEST_GREATER_OR_EQUAL(Contrast(look.m_turnArrow, surface), kMinContrast, (view, surface));
    TEST_GREATER_OR_EQUAL(Contrast(look.m_fillText, look.m_good), kMinContrast, (view));
    TEST_GREATER_OR_EQUAL(Contrast(look.m_fillText, look.m_pause), kMinContrast, (view));
    TEST_GREATER_OR_EQUAL(Contrast(look.m_capsuleText, look.m_capsule), kMinContrast, (view));
    // The pale center of a dot is no symbol to read: only seen.
    TEST_GREATER_OR_EQUAL(Contrast(look.m_badgeSymbol, look.m_badge), HasDotBadges(view) ? 2.5 : kMinContrast, (view));

    for (auto const surface : {look.m_turnSurface, look.m_noticeSurface, look.m_dangerSurface})
      TEST_GREATER_OR_EQUAL(Contrast(look.m_noticeText, surface), kMinContrast, (view, surface));
    // White on today's green and orange is below the bound (4.4 and 3.2): kept, as nothing changes with the looks.
    bool const isToday = view == View::Light || view == View::Dark;
    TEST_GREATER_OR_EQUAL(Contrast(look.m_noticeText, look.m_goodSurface), isToday ? 4.3 : kMinContrast, (view));
    TEST_GREATER_OR_EQUAL(Contrast(look.m_noticeText, look.m_warningSurface), isToday ? 3.1 : kMinContrast, (view));
    // As lively as the other places ahead: the owner prefers it to 4.5.
    TEST_GREATER_OR_EQUAL(Contrast(look.m_noticeText, look.m_waterSurface), 3.0, (view));
  }
}

// Automatic: by the sun there, asked again as it rises or sets; without a place light. A view chosen by the user stays,
// whatever the sun does.
UNIT_TEST(Look_CurrentView)
{
  ms::LatLon constexpr kKlagenfurt(46.62, 14.30);
  ms::LatLon constexpr kTromso(69.65, 18.96);
  time_t const day = base::TimeGM(2026, 12, 14, 12, 0, 0);
  time_t const night = base::TimeGM(2026, 12, 14, 18, 0, 0);
  time_t const june = base::TimeGM(2026, 6, 20, 23, 0, 0);

  auto const atDay = GetCurrentView(Appearance::Auto, kKlagenfurt, day);
  TEST_EQUAL(atDay.m_view, View::Light, ());
  TEST(atDay.m_until, ());
  TEST_EQUAL(GetCurrentView(Appearance::Auto, kKlagenfurt, *atDay.m_until - 1).m_view, View::Light, ());
  TEST_EQUAL(GetCurrentView(Appearance::Auto, kKlagenfurt, *atDay.m_until).m_view, View::Dark, ());
  auto const atNight = GetCurrentView(Appearance::Auto, kKlagenfurt, night);
  TEST_EQUAL(atNight.m_view, View::Dark, ());
  TEST(atNight.m_until, ());

  // The polar night at noon, the polar day at midnight.
  TEST_EQUAL(GetCurrentView(Appearance::Auto, kTromso, day).m_view, View::Dark, ());
  TEST_EQUAL(GetCurrentView(Appearance::Auto, kTromso, june).m_view, View::Light, ());
  TEST(GetCurrentView(Appearance::Auto, kTromso, june).m_until, ());

  for (time_t const now : {day, night})
  {
    auto const nowhere = GetCurrentView(Appearance::Auto, {}, now);
    TEST_EQUAL(nowhere.m_view, View::Light, (now));
    TEST(!nowhere.m_until, (now));
    for (auto const & [appearance, view] :
         {std::pair{Appearance::Light, View::Light}, std::pair{Appearance::Dark, View::Dark},
          std::pair{Appearance::NeonBlue, View::NeonBlue}, std::pair{Appearance::Roadster, View::Roadster}})
    {
      auto const chosen = GetCurrentView(appearance, kKlagenfurt, now);
      TEST_EQUAL(chosen.m_view, view, (now));
      TEST(!chosen.m_until, (now));
    }
  }
}
}  // namespace look_tests
