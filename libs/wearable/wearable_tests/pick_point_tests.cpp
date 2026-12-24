#include "testing/testing.hpp"

#include "wearable/pick_point.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/locale.hpp"
#include "platform/measurement_utils.hpp"
#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/logging.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace pick_point_tests
{
using namespace wearable;
using Kind = PickedPoint::Kind;

double constexpr kRadius = 0.001;

UNIT_TEST(PickPoint_JunctionOfThreeDirections)
{
  m2::PointD const fork(27.5, 64.2);
  m2::PointD const west = fork - m2::PointD(0.01, 0), east = fork + m2::PointD(0.01, 0);
  m2::PointD const north = fork + m2::PointD(0, 0.01), south = fork - m2::PointD(0, 0.01);
  m2::PointD const near = fork + m2::PointD(0.0004, 0.0004);

  TEST(!GetNearestJunction({}, near, kRadius), ());
  TEST(!GetNearestJunction({{{west, fork, east}, "Main"}}, near, kRadius), ("A bend of one way"));
  TEST(!GetNearestJunction({{{west, fork}, "Main"}, {{fork, east}, "Main"}}, near, kRadius), ("The way goes on"));
  TEST(!GetNearestJunction({{{west, east}, "Main"}, {{north, south}, "Bridge"}}, near, kRadius),
       ("One over the other: no common point"));

  // A path parts from a way in its middle.
  auto const parted = GetNearestJunction({{{west, fork, east}, "Main"}, {{fork, north}, ""}}, near, kRadius);
  TEST(parted, ());
  TEST_EQUAL(parted->m_point, fork, ());
  TEST_EQUAL(parted->m_name, "Main", ());

  // Three ways end at one point; as many as two names are told, each once.
  auto const met = GetNearestJunction(
      {{{west, fork}, "Main"}, {{fork, east}, "Main"}, {{north, fork}, "Mill"}, {{south, fork}, "Hill"}}, near,
      kRadius);
  TEST(met, ());
  TEST_EQUAL(met->m_name, "Main / Mill", ());
  TEST_EQUAL(GetNearestJunction({{{west, fork, east}, ""}, {{fork, north}, ""}}, near, kRadius)->m_name, "", ());

  // Farther than the radius.
  TEST(!GetNearestJunction({{{west, fork, east}, "Main"}, {{fork, north}, ""}}, near, 0.0003), ());
}

UNIT_TEST(PickPoint_RoadInTwoMapsIsNoJunction)
{
  m2::PointD const point(27.5, 64.2), step(0.01, 0.002);
  // As each of the two maps at the border keeps its points.
  m2::PointD const shift(3e-7, -3e-7);
  std::vector<PickWay> const twice = {{{point - step, point, point + step}, "Main"},
                                      {{point - step + shift, point + shift, point + step + shift}, "Main"}};
  TEST(!GetNearestJunction(twice, point, kRadius), ());
}

UNIT_TEST(PickPoint_NearestJunction)
{
  m2::PointD const first(27.5, 64.2), second(27.5004, 64.2), up(0, 0.01);
  std::vector<PickWay> const ways = {
      {{first - m2::PointD(0.01, 0), first, second, second + m2::PointD(0.01, 0)}, "Main"},
      {{first, first + up}, "First"},
      {{second, second + up}, "Second"}};
  TEST_EQUAL(GetNearestJunction(ways, first + m2::PointD(0.0001, 0), kRadius)->m_name, "Main / First", ());
  TEST_EQUAL(GetNearestJunction(ways, second - m2::PointD(0.0001, 0), kRadius)->m_name, "Main / Second", ());
}

UNIT_TEST(PickPoint_Detail)
{
  auto const units = measurement_utils::GetMeasurementUnits();
  WearableFramework::SetImperialUnits(false);
  PickedPoint picked;
  picked.m_point = mercator::FromLatLon(46.5, 14.25);
  TEST_EQUAL(GetPickDetail(picked, {}), "46.5, 14.25", ());
  // 334 m, as the distances are rounded.
  TEST_EQUAL(GetPickDetail(picked, mercator::FromLatLon(46.503, 14.25)),
             std::string("330") + platform::kNarrowNonBreakingSpace + "m", ());
  WearableFramework::SetImperialUnits(units == measurement_utils::Units::Imperial);
}

UNIT_TEST(PickPoint_Marks)
{
  for (auto const view : {View::Light, View::Dark, View::NeonBlue, View::Roadster})
  {
    for (int i = 0; i < static_cast<int>(PickMarkLook::Count); ++i)
    {
      auto const look = static_cast<PickMarkLook>(i);
      auto const still = GetPickMark(look, view, 0 /* lift */, false /* hasTarget */);
      auto const caught = GetPickMark(look, view, 0 /* lift */, true /* hasTarget */);
      TEST_EQUAL(still.size(), caught.size(), (look));
      auto const accent = GetLook(view).m_accent;
      auto const hasAccent = [&](auto const & parts)
      { return std::ranges::any_of(parts, [&](auto const & part) { return part.m_color == accent; }); };
      TEST(!hasAccent(still) && hasAccent(caught), (view, look));
      for (auto const & part : still)
      {
        TEST_GREATER_OR_EQUAL(part.m_line.size(), 2, (look));
        // A dark and a light one lie together: seen on any map.
        for (auto const & p : part.m_line)
          TEST(std::abs(p.x) <= 16 && p.y <= 16 && p.y >= -32, (look, p));
      }
    }
  }
  // The pin's tip is on the point once the map stands, over it while it moves.
  auto const lowest = [](std::vector<PickMarkPart> const & parts)
  {
    // The pin itself is the part before its hole.
    double y = -100;
    for (auto const & p : parts[parts.size() - 2].m_line)
      y = std::max(y, p.y);
    return y;
  };
  TEST_ALMOST_EQUAL_ABS(lowest(GetPickMark(PickMarkLook::Pin, View::Light, 0, false)), 0.0, 1e-9, ());
  TEST_LESS(lowest(GetPickMark(PickMarkLook::Pin, View::Light, 1, false)), -5, ());
}

class FakeMeasurer : public cpu_render::TextMeasurer
{
public:
  m2::PointF Measure(std::string const & text, float fontSize) const override
  {
    return {fontSize * 0.5f * text.size(), fontSize};
  }
};

UNIT_TEST(PickPoint_OnTheMap)
{
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  double constexpr kZoom = 17;
  Viewport const viewport{mercator::FromLatLon(53.8983673, 27.560646), kZoom, 416, 496};
  auto const tiles = framework.GetVisibleTiles(viewport);
  for (auto const & tile : tiles)
    framework.RenderTile(tile.m_key);
  auto const frame = WearableFramework::GetFrame(viewport, 48);
  auto const placed = framework.PlaceOverlays(frame, tiles, FakeMeasurer());
  auto const at = [&](m2::PointF const & px) { return framework.FromScreen(frame.m_ground, px); };

  // Right on an object and beside it, within the radius.
  size_t places = 0;
  for (auto const & target : placed.m_targets)
  {
    for (float const shift : {0.0f, 6.0f})
    {
      auto const picked = framework.Pick(frame, placed, at(target.m_anchor + m2::PointF(shift, 0)), kZoom, {});
      TEST(picked.HasTarget(), (target.m_name));
      if (picked.m_kind != Kind::Place || picked.m_featureId != target.m_featureId)
        continue;
      ++places;
      TEST(!picked.m_name.empty(), ("Its type at least"));
      TEST_LESS(framework.ToScreen(frame.m_ground, picked.m_point).Length(target.m_anchor), 0.1, ());
    }
  }
  TEST_GREATER(places, placed.m_targets.size(), ("Most of them twice"));

  // Everywhere: a target is within the radius, else the point is the mark's own.
  float const radius = static_cast<float>(kPickSnapPoints) * 2;
  size_t points = 0, junctions = 0;
  std::optional<PickedPoint> junction;
  for (float x = 60; x < 400; x += 17)
  {
    for (float y = 60; y < 480; y += 17)
    {
      auto const mark = at({x, y});
      auto const picked = framework.Pick(frame, placed, mark, kZoom, {});
      float const distance = framework.ToScreen(frame.m_ground, picked.m_point).Length(m2::PointF(x, y));
      TEST_LESS(distance, radius + 0.5f, (picked.m_kind, picked.m_name));
      if (picked.m_kind == Kind::Point)
      {
        ++points;
        TEST_EQUAL(picked.m_point, mark, ());
        TEST(picked.m_name.empty() && !picked.m_featureId.IsValid(), ());
      }
      else if (picked.m_kind == Kind::Junction)
      {
        ++junctions;
        junction = picked;
      }
    }
  }
  LOG(LINFO, ("Places", places, "junctions", junctions, "points", points));
  TEST_GREATER(points, 10, ());
  TEST(junction, ());

  // Slid to its target the mark stays on it, also zoomed out to where it is not told any more; moved off, it does not.
  auto const held = framework.Pick(frame, {}, junction->m_point, 10 /* zoom */, *junction);
  TEST_EQUAL(held.m_kind, Kind::Junction, ());
  TEST_EQUAL(held.m_name, junction->m_name, ());
  TEST_EQUAL(framework.Pick(frame, {}, junction->m_point, 10 /* zoom */, {}).m_kind, Kind::Point, ());
  auto const px = framework.ToScreen(frame.m_ground, junction->m_point);
  auto const away = framework.Pick(frame, {}, at(px + m2::PointF(0, 2 * radius)), kZoom, *junction);
  TEST(away.m_point != junction->m_point, ());
}
}  // namespace pick_point_tests
