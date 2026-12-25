#include "testing/testing.hpp"

#include "wearable/point_direction.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/distance.hpp"
#include "platform/measurement_utils.hpp"

#include "geometry/mercator.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace point_direction_tests
{
using namespace wearable;
using screen::Screen;

ms::LatLon const kTarget{46.638376, 14.287646};
// Of a mark and its room, as point_direction.cpp has them.
double constexpr kInset = 12;
m2::PointD const kText(40, 16);

// The smallest watches of both kinds, a pixel a point.
Screen MakeScreen(bool isRound)
{
  return {isRound ? m2::RectD(0, 0, 192, 192) : m2::RectD(0, 0, 162, 197), isRound, {}, 1};
}

// Flat, the position in the middle of what is seen unless given.
DirectionScene MakeScene(Screen const & screen, double panelWidth, m2::PointD const & target)
{
  DirectionScene scene;
  scene.m_target = target;
  scene.m_position = m2::PointD(0, 0);
  scene.m_center = {screen.m_rect.SizeX() * (1 + panelWidth) / 2, screen.m_rect.SizeY() / 2};
  scene.m_screen = screen;
  scene.m_panelWidth = panelWidth;
  scene.m_textSize = kText;
  return scene;
}

m2::RectD GetBox(m2::PointD const & middle, m2::PointD const & size)
{
  return {middle - size / 2, middle + size / 2};
}

m2::PointD GetWay(double degrees)
{
  double const angle = math::DegToRad(degrees);
  return {std::sin(angle), -std::cos(angle)};
}

void TestDirectionAngle(double got, double expected)
{
  double const apart = std::remainder(got - expected, 360);
  TEST_LESS(std::abs(apart), 0.5, (got, expected));
}

UNIT_TEST(PointDirection_ReachedOnce)
{
  PointDirection direction;
  TEST(!direction.OnPosition(kTarget), ("No target"));
  direction.Set(kTarget, "Fork");
  // 1° of latitude is 111.2 km: 35 m and 28 m.
  TEST(!direction.OnPosition({kTarget.m_lat + 0.000315, kTarget.m_lon}), ());
  TEST(direction.OnPosition({kTarget.m_lat + 0.00025, kTarget.m_lon}), ());
  TEST(!direction.OnPosition(kTarget), ());
  // It stays, and is not told as the user goes away and comes back.
  TEST(!direction.OnPosition({kTarget.m_lat + 0.01, kTarget.m_lon}), ());
  TEST(!direction.OnPosition(kTarget), ());
  TEST(direction.GetTarget(), ());
  // Chosen anew it is told anew.
  direction.Set(kTarget, "Fork");
  TEST(direction.OnPosition(kTarget), ());
  direction.Clear();
  TEST(!direction.GetTarget(), ());
  TEST(!direction.OnPosition(kTarget), ());
}

UNIT_TEST(PointDirection_Distance)
{
  auto const units = measurement_utils::GetMeasurementUnits();
  PointDirection direction;
  TEST_EQUAL(direction.GetDistance(kTarget), "", ());
  direction.Set(kTarget, "");
  auto const text = [&](double degrees) { return direction.GetDistance({kTarget.m_lat + degrees, kTarget.m_lon}); };
  auto const expected = [](double value, platform::Distance::Units unit)
  { return platform::Distance(value, unit).ToString(); };
  WearableFramework::SetImperialUnits(false);
  TEST_EQUAL(text(0.003), expected(330, platform::Distance::Units::Meters), ());
  TEST_EQUAL(text(0.03), expected(3.3, platform::Distance::Units::Kilometers), ());
  WearableFramework::SetImperialUnits(units == measurement_utils::Units::Imperial);
}

// A place's card, the plate of a picked point and the direction's mark tell one number, whatever the way and the units.
UNIT_TEST(PointDirection_OneDistanceEverywhere)
{
  auto const units = measurement_utils::GetMeasurementUnits();
  PointDirection direction;
  direction.Set(kTarget, "");
  PickedPoint picked;
  picked.m_point = mercator::FromLatLon(kTarget);
  for (bool const isImperial : {false, true})
  {
    WearableFramework::SetImperialUnits(isImperial);
    for (int degrees = 0; degrees < 360; degrees += 15)
    {
      for (double const far : {0.0001, 0.0009, 0.0014, 0.0123, 0.4})
      {
        double const angle = math::DegToRad(static_cast<double>(degrees));
        ms::LatLon const user(kTarget.m_lat + far * std::cos(angle), kTarget.m_lon + far * std::sin(angle));
        auto const text = FormatDistance(user, kTarget);
        TEST_EQUAL(direction.GetDistance(user), text, (degrees, far));
        TEST_EQUAL(GetPickDetail(picked, mercator::FromLatLon(user)), text, (degrees, far));
      }
    }
  }
  WearableFramework::SetImperialUnits(units == measurement_utils::Units::Imperial);
}

UNIT_TEST(PointDirection_SurvivesRestart)
{
  TEST_EQUAL(PointDirection().Save(), "", ());
  for (std::string const name : {"", "Хижина  под горой 1", "46 14 0 x"})
  {
    for (bool const isReached : {false, true})
    {
      PointDirection direction;
      direction.Set({-46.638376, 179.5}, name);
      if (isReached)
        direction.OnPosition({-46.638376, 179.5});
      auto restored = PointDirection::Restore(direction.Save());
      TEST(restored.GetTarget(), (name));
      TEST_EQUAL(restored.GetTarget()->m_name, name, ());
      TEST_ALMOST_EQUAL_ABS(restored.GetTarget()->m_point.m_lat, -46.638376, 1e-7, ());
      TEST_ALMOST_EQUAL_ABS(restored.GetTarget()->m_point.m_lon, 179.5, 1e-7, ());
      TEST_EQUAL(restored.OnPosition({-46.638376, 179.5}), !isReached, (name));
    }
  }
  for (char const * broken : {"", " ", "46.6", "46.6 14.2", "46.6 14.2 0", "a b 0 name", "46.6 b 0 name"})
    TEST(!PointDirection::Restore(broken).GetTarget(), (broken));
}

// In every direction on every screen: on the way to the target, at the edge of what is seen, the distance whole and off
// the marks.
UNIT_TEST(PointDirection_EdgeMark)
{
  for (bool const isRound : {false, true})
  {
    auto const screen = MakeScreen(isRound);
    for (double const panelWidth : {0.0, 0.33})
    {
      double const panel = panelWidth * screen.m_rect.SizeX();
      for (int degrees = 0; degrees < 360; degrees += 5)
      {
        auto const scene = MakeScene(screen, panelWidth, GetWay(degrees) * 5000);
        auto const marks = GetDirectionMarks(scene);
        TEST(!marks.m_target, (degrees));
        TEST(marks.m_edge && marks.m_text, (degrees));
        TestDirectionAngle(marks.m_angle, degrees);
        auto const way = *marks.m_edge - scene.m_center;
        TestDirectionAngle(math::RadToDeg(std::atan2(way.x, -way.y)), degrees);

        // At an edge and not over it.
        auto const & p = *marks.m_edge;
        double left = p.x - panel;
        double toEdge = std::min({left, screen.m_rect.maxX() - p.x, p.y, screen.m_rect.maxY() - p.y});
        if (isRound)
          toEdge = std::min(left, screen.m_rect.SizeX() / 2 - p.Length(screen.m_rect.Center()));
        TEST_GREATER(toEdge, kInset - 0.2, (isRound, panelWidth, degrees));
        // The corners of a square screen are round.
        TEST_LESS(toEdge, isRound ? kInset + 0.2 : 24, (isRound, panelWidth, degrees));

        auto const box = GetBox(*marks.m_text, kText);
        TEST(!box.IsIntersect(GetBox(p, {19, 19})), (isRound, panelWidth, degrees));
        TEST(screen::IsNameClearOf(scene.m_center, 12, box), (isRound, panelWidth, degrees));
        TEST_GREATER(box.minX(), panel, (isRound, panelWidth, degrees));
        box.ForEachCorner([&](m2::PointD const & corner)
        {
          TEST(screen.m_rect.IsPointInside(corner), (panelWidth, degrees));
          if (isRound)
            TEST_LESS(corner.Length(screen.m_rect.Center()), 96, (panelWidth, degrees));
        });
      }
    }
  }
}

// The edge mark and the target's meet: neither jumps as the target comes in.
UNIT_TEST(PointDirection_ComesIn)
{
  for (bool const isRound : {false, true})
  {
    for (int degrees = 0; degrees < 360; degrees += 15)
    {
      std::optional<m2::PointD> last;
      bool wasTarget = false;
      for (double far = 300; far > 20; far -= 1)
      {
        auto const marks = GetDirectionMarks(MakeScene(MakeScreen(isRound), 0.33, GetWay(degrees) * far));
        TEST_NOT_EQUAL(marks.m_target.has_value(), marks.m_edge.has_value(), ());
        auto const mark = marks.m_target ? *marks.m_target : *marks.m_edge;
        TEST(!wasTarget || marks.m_target, (degrees, far));
        wasTarget = marks.m_target.has_value();
        if (last)
          TEST_LESS(mark.Length(*last), 1.2, (isRound, degrees, far));
        last = mark;
      }
      TEST(wasTarget, (degrees));
    }
  }
}

UNIT_TEST(PointDirection_TargetOnScreen)
{
  auto const screen = MakeScreen(false);
  auto const marks = GetDirectionMarks(MakeScene(screen, 0, {30, -40}));
  TEST_EQUAL(*marks.m_target, m2::PointD(111, 58.5), ());
  TEST(!marks.m_edge, ());
  // Under it.
  TEST_ALMOST_EQUAL_ABS(marks.m_text->x, 111.0, 1e-6, ());
  TEST_GREATER(marks.m_text->y, 58.5 + 10 + kText.y / 2, ());

  // Right above the position its distance is beside it.
  auto const above = GetDirectionMarks(MakeScene(screen, 0, {0, -30}));
  TEST(screen::IsNameClearOf(screen.m_rect.Center(), 12, GetBox(*above.m_text, kText)), (*above.m_text));
  // The user is there.
  auto const there = GetDirectionMarks(MakeScene(screen, 0, {0, 0}));
  TEST_EQUAL(*there.m_target, screen.m_rect.Center(), ());
}

// The marks alone, as there is no distance: at the edge from the middle of what is seen.
UNIT_TEST(PointDirection_NoPosition)
{
  auto scene = MakeScene(MakeScreen(true), 0, {5000, 0});
  scene.m_position = {};
  auto const out = GetDirectionMarks(scene);
  TEST(out.m_edge && !out.m_target && !out.m_text, ());
  TestDirectionAngle(out.m_angle, 90);
  TEST_ALMOST_EQUAL_ABS(out.m_edge->x, 192 - kInset, 0.2, ());
  TEST_ALMOST_EQUAL_ABS(out.m_edge->y, 96.0, 0.2, ());

  scene.m_target = {30, 0};
  auto const in = GetDirectionMarks(scene);
  TEST_EQUAL(*in.m_target, m2::PointD(126, 96), ());
  TEST(!in.m_edge && !in.m_text, ());
}

// The map moved away from the position: from the middle of what is seen.
UNIT_TEST(PointDirection_PositionNotSeen)
{
  auto scene = MakeScene(MakeScreen(false), 0.33, {5000, 0});
  scene.m_position = m2::PointD(-3000, 2000);
  auto const marks = GetDirectionMarks(scene);
  TEST(marks.m_edge, ());
  TestDirectionAngle(marks.m_angle, 90);
  TEST_ALMOST_EQUAL_ABS(marks.m_edge->x, 162 - kInset, 0.2, ());
}

// Under a button or a card nothing is seen: before them on the same way.
UNIT_TEST(PointDirection_ClearOfControls)
{
  auto screen = MakeScreen(false);
  m2::RectD const bar(0, 0, 162, 40), button(125, 80, 162, 115), card(0, 140, 162, 197);
  screen.m_controls = {bar, button, card};
  auto const test = [&](m2::PointD const & target, double degrees)
  {
    auto const marks = GetDirectionMarks(MakeScene(screen, 0, target));
    TEST(marks.m_edge && !marks.m_target, (target));
    TestDirectionAngle(marks.m_angle, degrees);
    for (auto const & control : screen.m_controls)
    {
      TEST(!control.IsIntersect(GetBox(*marks.m_edge, {20, 20})), (target, control));
      TEST(!control.IsIntersect(GetBox(*marks.m_text, kText)), (target, control));
    }
  };
  test({0, -5000}, 0);
  test({5000, 0}, 90);
  test({0, 5000}, 180);
  test({-5000, 5000}, 225);
  // The target itself under the bar and under the button.
  test({0, -80}, 0);
  test({60, 0}, 90);

  // Around the position no room is left: at the edge all the same.
  screen.m_controls = {{0, 0, 162, 197}};
  auto const marks = GetDirectionMarks(MakeScene(screen, 0, {5000, 0}));
  TEST_ALMOST_EQUAL_ABS(marks.m_edge->x, 162 - kInset, 0.2, ());
}

// The position near the edge the target is beyond, or near a button on the way there: from the middle of what is seen,
// off the position, which is there too, off the clock and the button.
UNIT_TEST(PointDirection_NoRoomFromPosition)
{
  auto const test = [](Screen const & screen, double panelWidth, m2::PointD const & position, m2::PointD const & way)
  {
    auto scene = MakeScene(screen, panelWidth, position + way * 5000);
    scene.m_position = position;
    auto const marks = GetDirectionMarks(scene);
    TEST(marks.m_edge && marks.m_text && !marks.m_target, (position, way));
    auto const place = scene.m_center + position;
    TEST(screen::IsNameClearOf(place, 12, GetBox(*marks.m_edge, {19, 19})), (position, way, *marks.m_edge));
    TEST(screen::IsNameClearOf(place, 12, GetBox(*marks.m_text, kText)), (position, way, *marks.m_text));
    for (auto const & control : screen.m_controls)
    {
      TEST(!control.IsIntersect(GetBox(*marks.m_edge, {19, 19})), (position, way, control));
      TEST(!control.IsIntersect(GetBox(*marks.m_text, kText)), (position, way, control));
    }
    // Almost the same way: the target is far.
    TEST_LESS(std::abs(std::remainder(marks.m_angle - math::RadToDeg(std::atan2(way.x, -way.y)), 360)), 2, (position));
  };
  for (bool const isRound : {false, true})
  {
    for (double const panelWidth : {0.0, 0.33})
    {
      auto screen = MakeScreen(isRound);
      double const width = screen.m_rect.SizeX();
      screen.m_controls = {{0, 0, width, 20}, {width - 60, 24, width - 20, 64}};
      double const right = (1 - panelWidth) / 2 * width;
      double const top = -screen.m_rect.SizeY() / 2;
      for (double const y : {24, 30, 36})
        test(screen, panelWidth, {0, top + y}, {0, -1});
      test(screen, panelWidth, {right - 14, 0}, {1, 0});
      test(screen, panelWidth, {14 - right, 0}, {-1, 0});
      // Half of the arrow is seen.
      test(screen, panelWidth, {right - 4, 0}, {1, 0});
      test(screen, panelWidth, {right - 80, top + 40}, {1, 0});
    }
  }
}

// The distance is beside the way's name while it has room there, and the mark is where it is without the name.
UNIT_TEST(PointDirection_ClearOfTheWayName)
{
  int over = 0;
  for (int degrees = 0; degrees < 360; degrees += 5)
  {
    auto scene = MakeScene(MakeScreen(true), 0, GetWay(degrees) * 5000);
    scene.m_center.y = 144;
    auto const without = GetDirectionMarks(scene);
    scene.m_wayName = GetBox(scene.m_center + m2::PointD(0, 23), {60, 14});
    auto const marks = GetDirectionMarks(scene);
    TEST_EQUAL(*marks.m_edge, *without.m_edge, (degrees));
    if (!scene.m_wayName->IsIntersect(GetBox(*marks.m_text, kText)))
      continue;
    // Only with the target behind; it is where it would be without the name, which gives way.
    ++over;
    TEST_LESS(std::abs(degrees - 180), 55, ());
    TEST_EQUAL(*marks.m_text, *without.m_text, (degrees));
  }
  TEST_GREATER(over, 0, ());
}

// The low position of a turned map beside the panel (SE 40 mm, pixels): the distance is not over the user's arrow.
UNIT_TEST(PointDirection_BesideThePanel)
{
  Screen const screen{m2::RectD(0, 0, 324, 394), false, {{0, 0, 324, 80}, {0, 0, 122, 394}}, 2};
  m2::PointD const position(223, 294), textSize(84, 34);
  for (int degrees = 0; degrees < 360; degrees += 5)
  {
    auto scene = MakeScene(screen, 0.377, GetWay(degrees) * 5000);
    scene.m_center = position;
    scene.m_textSize = textSize;
    auto const marks = GetDirectionMarks(scene);
    TEST(marks.m_edge && marks.m_text, (degrees));
    auto const box = GetBox(*marks.m_text, textSize);
    TEST(screen::IsNameClearOf(position, 18, box), (degrees, *marks.m_edge, box));
    TEST(!box.IsIntersect(GetBox(*marks.m_edge, {36, 36})), (degrees, *marks.m_edge, box));
    for (auto const & control : screen.m_controls)
      TEST(!control.IsIntersect(box), (degrees, control, box));
  }
}

// By the map's own camera: turned, leaned back, the target behind the camera too.
UNIT_TEST(PointDirection_OnTheMap)
{
  WearableFramework const framework({});
  Screen const screen{m2::RectD(0, 0, 324, 394), false, {}, 2};
  m2::PointD const position = mercator::FromLatLon(kTarget);
  for (double const tilt : {0.0, kTiltMax})
  {
    for (double const heading : {0.0, 70.0, 200.0})
    {
      Viewport viewport{position, 16, 324, 394};
      viewport.m_heading = math::DegToRad(heading);
      viewport.m_centerOffsetPx = {0, 40};
      viewport.m_tilt = MakeTilt(tilt, 394);
      for (double const meters : {30.0, 5000.0, 300000.0})
      {
        for (int azimuth = 0; azimuth < 360; azimuth += 10)
        {
          auto const target =
              position + m2::PointD(std::sin(math::DegToRad(azimuth)), std::cos(math::DegToRad(azimuth))) *
                             mercator::MetersToMercator(meters / std::cos(math::DegToRad(kTarget.m_lat)));
          auto const marks = framework.GetDirectionMarks(viewport, target, position, screen, 0.2, {80, 32});
          auto const place = m2::PointD(framework.ToScreen(viewport, target));
          if (marks.m_target)
          {
            TEST_LESS(marks.m_target->Length(place), 0.01, (tilt, heading, meters, azimuth));
            continue;
          }
          TEST_GREATER(meters, 30, (tilt, heading, azimuth));
          // Where a near point of the same way is seen.
          m2::PointD const near = position + (target - position) * (10 / meters);
          auto const way = m2::PointD(framework.ToScreen(viewport, near)) - m2::PointD(162, 237);
          TestDirectionAngle(marks.m_angle, math::RadToDeg(std::atan2(way.x, -way.y)));
        }
      }
    }
  }
}

UNIT_TEST(PointDirection_Tapped)
{
  double constexpr kRadius = 22;
  auto const test = [](DirectionMarks const & marks, m2::PointD const & mark)
  {
    for (int degrees = 0; degrees < 360; degrees += 45)
    {
      TEST(IsOnDirectionMark(marks, mark + GetWay(degrees) * (kRadius - 0.1), kRadius), (degrees));
      TEST(!IsOnDirectionMark(marks, mark + GetWay(degrees) * (kRadius + 0.1), kRadius), (degrees));
    }
  };
  for (bool const isRound : {false, true})
  {
    Screen const screen = MakeScreen(isRound);
    auto const seen = GetDirectionMarks(MakeScene(screen, 0, {30, -40}));
    TEST(seen.m_target && !seen.m_edge, ());
    test(seen, *seen.m_target);
    // The target is out of the map: its mark is at the edge.
    auto const away = GetDirectionMarks(MakeScene(screen, 0, {3000, -4000}));
    TEST(!away.m_target && away.m_edge, ());
    test(away, *away.m_edge);
  }
  TEST(!IsOnDirectionMark({}, {0, 0}, kRadius), ("Not shown"));
}

UNIT_TEST(PointDirection_Marks)
{
  for (auto const view : {View::Light, View::Dark, View::NeonBlue, View::Roadster})
  {
    for (auto const & parts : {GetDirectionTargetMark(view), GetDirectionEdgeMark(view)})
    {
      TEST_EQUAL(parts.back().m_color, GetLook(view).m_accent, (view));
      TEST_NOT_EQUAL(parts.front().m_color, parts.back().m_color, (view));
      for (auto const & part : parts)
        for (auto const & p : part.m_line)
          TEST_LESS(p.Length() + part.m_width / 2, 10.5, (view));
    }
    // Up.
    auto const line = GetDirectionEdgeMark(view).back().m_line;
    auto const top = std::ranges::min_element(line, {}, [](m2::PointD const & p) { return p.y; });
    TEST_EQUAL(top->x, 0, (view));
    // The corner that points is told from the others.
    TEST_EQUAL(line.size(), 3, (view));
    TEST_GREATER((line[0] - line[1]).Length(), 1.2 * (line[1] - line[2]).Length(), (view));
  }
}
}  // namespace point_direction_tests
