#include "testing/testing.hpp"

#include "wearable/pick_point.hpp"
#include "wearable/place_info.hpp"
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

UNIT_TEST(PickPoint_StopsToRemove)
{
  TEST(MayRemoveStop(true /* isRoutePlanned */, false, false /* isAlongTrack */), ());
  TEST(MayRemoveStop(false, true /* isRouteFollowed */, false), ("To skip it"));
  TEST(!MayRemoveStop(true, false, true), ());
  TEST(!MayRemoveStop(false, true, true), ());
  TEST(!MayRemoveStop(false, false, false), ("No route"));

  m2::PointD const point(27.5, 64.2);
  std::vector<PickStop> const stops = {{point + m2::PointD(0.0008, 0), "Far"}, {point + m2::PointD(0, 0.0005), "Near"}};
  TEST(!GetNearestStop({}, point, kRadius), ());
  TEST_EQUAL(GetNearestStop(stops, point, kRadius)->m_name, "Near", ());
  TEST(!GetNearestStop(stops, point, 0.0004), ());
}

UNIT_TEST(PickPoint_StopGoesWhereTheWayGrowsLeast)
{
  auto const at = [](double x, double y) { return m2::PointD(27.5 + x * 0.01, 64.2 + y * 0.01); };
  m2::PointD const start = at(0, 0), finish = at(3, 0);
  TEST_EQUAL(GetStopIndex(start, {}, finish, at(5, 5)), 0, ());
  std::vector<m2::PointD> const stops = {at(1, 0), at(2, 0)};
  TEST_EQUAL(GetStopIndex(start, stops, finish, at(0.5, 0.2)), 0, ());
  TEST_EQUAL(GetStopIndex(start, stops, finish, at(1.5, 0.2)), 1, ());
  TEST_EQUAL(GetStopIndex(start, stops, finish, at(2.5, -0.2)), 2, ());
  TEST_EQUAL(GetStopIndex(start, stops, finish, at(4, 0)), 2, ("Beyond the finish"));
  // A round trip: by its sides, not by the nearest point.
  TEST_EQUAL(GetStopIndex(start, {at(2, 0), at(2, 2), at(0, 2)}, start, at(-0.2, 1)), 3, ());
}

UNIT_TEST(PickPoint_StopLetter)
{
  // From the user the first stop is the first point marked.
  TEST_EQUAL(GetStopLetter(0, false /* isStartMarked */), "A", ());
  TEST_EQUAL(GetStopLetter(2, false), "C", ());
  TEST_EQUAL(GetStopLetter(25, false), "Z", ());
  TEST_EQUAL(GetStopLetter(26, false), "27", ());
  // After the start's A.
  TEST_EQUAL(GetStopLetter(0, true), "B", ());
  TEST_EQUAL(GetStopLetter(24, true), "Z", ());
  TEST_EQUAL(GetStopLetter(25, true), "27", ());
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

UNIT_TEST(PickPoint_Mark)
{
  for (auto const view : {View::Light, View::Dark, View::NeonBlue, View::Roadster})
  {
    auto const still = GetPickMark(view, false /* hasTarget */);
    auto const caught = GetPickMark(view, true /* hasTarget */);
    TEST_EQUAL(still.size(), 4, ());
    TEST_EQUAL(caught.size(), 4, ());
    for (size_t i = 0; i < still.size(); ++i)
    {
      // Each line and dot lies over its edge; only it tells a target.
      bool const isEdge = i % 2 == 0;
      TEST_EQUAL(still[i].m_color == caught[i].m_color, isEdge, (view, i));
      TEST_EQUAL(caught[i].m_color == GetLook(view).m_accent, !isEdge, (view, i));
      TEST_EQUAL(still[i].m_width > 0, i < 2, (view, i));
      // The point is in the middle, clear of the plate and the buttons.
      m2::PointD sum;
      for (auto const & p : still[i].m_line)
      {
        TEST_LESS(p.Length() + still[i].m_width / 2, 16, (view, i));
        sum += p;
      }
      TEST_LESS(sum.Length(), 1e-9, (view, i));
    }
    TEST_NOT_EQUAL(still[0].m_color, still[1].m_color, (view));
  }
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
      auto const info = GetPlaceInfo(framework.GetDataSource(), picked.m_featureId, "en");
      TEST_EQUAL(picked.m_name, info->m_title, ("As on its card", target.m_name));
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

  // A stop goes before what it stands on, held or not, within the radius only.
  std::vector<PickStop> const stops = {{junction->m_point, "Mill"}};
  auto const pickStop = [&](float shift, PickedPoint const & last)
  { return framework.Pick(frame, placed, at(px + m2::PointF(0, shift)), kZoom, last, stops); };
  for (auto const & last : {PickedPoint(), *junction})
  {
    auto const stop = pickStop(radius - 1, last);
    TEST_EQUAL(stop.m_kind, Kind::Stop, ());
    TEST_EQUAL(stop.m_name, "Mill", ());
    TEST_EQUAL(stop.m_point, junction->m_point, ());
  }
  TEST_EQUAL(pickStop(0, *junction).m_kind, Kind::Stop, ());
  TEST(pickStop(radius + 1, {}).m_kind != Kind::Stop, ());
  // Passed or taken out meanwhile it is not told any more.
  TEST_EQUAL(framework.Pick(frame, placed, junction->m_point, kZoom, pickStop(0, {})).m_kind, Kind::Junction, ());

  // So does the mark of a direction; cleared meanwhile it is not told any more.
  PointDirection::Target const target{mercator::ToLatLon(junction->m_point), "Hut"};
  auto const pickDirection = [&](float shift, PickedPoint const & last)
  { return framework.Pick(frame, placed, at(px + m2::PointF(0, shift)), kZoom, last, {}, target); };
  for (auto const & last : {PickedPoint(), *junction})
  {
    auto const direction = pickDirection(radius - 1, last);
    TEST_EQUAL(direction.m_kind, Kind::Direction, ());
    TEST(direction.HasTarget(), ("The map slides to it"));
    TEST_EQUAL(direction.m_name, "Hut", ());
    TEST_ALMOST_EQUAL_ABS(direction.m_point, junction->m_point, 1e-9, ());
  }
  TEST(pickDirection(radius + 1, {}).m_kind != Kind::Direction, ());
  TEST_EQUAL(framework.Pick(frame, placed, junction->m_point, kZoom, pickDirection(0, {})).m_kind, Kind::Junction, ());
}
}  // namespace pick_point_tests
