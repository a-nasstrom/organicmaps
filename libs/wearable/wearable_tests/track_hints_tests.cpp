#include "testing/testing.hpp"

#include "wearable/pick_point.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/track_hints.hpp"
#include "wearable/wearable_framework.hpp"

#include "routing/route.hpp"

#include "indexer/data_source.hpp"
#include "indexer/scales.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

#include <memory>
#include <utility>
#include <vector>

namespace track_hints_tests
{
using namespace wearable;
using Line = std::vector<m2::PointD>;

// Meters to the east and to the north.
m2::PointD At(double x, double y)
{
  auto const start = mercator::FromLatLon(46.5, 14.25);
  double const meter = mercator::RectByCenterXYAndSizeInMeters(start, 1).SizeX() / 2;
  return start + m2::PointD(x, y) * meter;
}

Line ToLine(std::vector<std::pair<double, double>> const & points)
{
  Line line;
  for (auto const & [x, y] : points)
    line.push_back(At(x, y));
  return line;
}

std::vector<PickWay> ToWays(std::vector<std::vector<std::pair<double, double>>> const & lines)
{
  std::vector<PickWay> ways;
  for (auto const & line : lines)
    ways.push_back({ToLine(line), {}});
  return ways;
}

// North, then to the east.
std::vector<std::pair<double, double>> const kCorner = {{0, 0}, {0, 100}, {100, 100}};
size_t constexpr kBend = 1;

UNIT_TEST(TrackHints_Serpentine)
{
  std::vector<std::pair<double, double>> const legs = {{0, 0},  {200, 20},  {205, 30},  {200, 40},  {0, 60}, {-5, 70},
                                                       {0, 80}, {200, 100}, {205, 110}, {200, 120}, {0, 140}};
  auto const line = ToLine(legs);
  for (size_t i = 1; i + 1 < line.size(); ++i)
    TEST(IsPlainBend(ToWays({legs}), line, i), (i));

  // A path leaves at one of its bends, the others are as they were.
  auto const ways = ToWays({legs, {{-5, 70}, {-60, 75}}});
  for (size_t i = 1; i + 1 < line.size(); ++i)
    TEST_EQUAL(IsPlainBend(ways, line, i), i < 4 || i > 6, (i));

  // Straight down over its next leg.
  auto const across = ToLine({{0, 0}, {200, 20}, {200, 120}});
  TEST(!IsPlainBend(ToWays({legs}), across, 1), ());
}

UNIT_TEST(TrackHints_Forks)
{
  auto const corner = ToLine(kCorner);
  TEST(IsPlainBend(ToWays({kCorner}), corner, kBend), ());
  // A T: straight on another way.
  TEST(!IsPlainBend(ToWays({kCorner, {{0, 100}, {0, 200}}}), corner, kBend), ());
  // Near the bend, not at it; farther it has nothing to do with it.
  TEST(!IsPlainBend(ToWays({{{0, 0}, {0, 100}, {15, 100}, {100, 100}}, {{15, 100}, {15, 200}}}), corner, kBend), ());
  TEST(IsPlainBend(ToWays({{{0, 0}, {0, 100}, {25, 100}, {100, 100}}, {{25, 100}, {25, 200}}}), corner, kBend), ());
  // A Y, the line goes by the lesser way.
  auto const aside = ToLine({{0, 0}, {0, 100}, {80, 160}});
  TEST(!IsPlainBend(ToWays({{{0, 0}, {0, 100}, {-20, 200}}, {{0, 100}, {80, 160}}}), aside, kBend), ());
  // Two ways that meet at the bend, no other one.
  TEST(IsPlainBend(ToWays({{{0, 0}, {0, 100}}, {{100, 100}, {0, 100}}}), corner, kBend), ());
}

UNIT_TEST(TrackHints_Bridge)
{
  // Over the bend goes another way, with no point in common.
  std::vector<std::pair<double, double>> const over = {{-100, 95}, {100, 105}};
  TEST(IsPlainBend(ToWays({kCorner, over}), ToLine(kCorner), kBend), ());
  // From one to the other at the bridge there is no way.
  TEST(!IsPlainBend(ToWays({{{0, 0}, {0, 100}, {0, 200}}, over}), ToLine(kCorner), kBend), ());
}

UNIT_TEST(TrackHints_Border)
{
  // The way is in both maps, whole or up to the border.
  TEST(IsPlainBend(ToWays({kCorner, kCorner}), ToLine(kCorner), kBend), ());
  TEST(IsPlainBend(ToWays({{{0, 0}, {0, 100}}, kCorner}), ToLine(kCorner), kBend), ());
}

UNIT_TEST(TrackHints_BesideTheWay)
{
  auto const ways = ToWays({kCorner});
  for (double const d : {-10.0, 10.0})
    TEST(IsPlainBend(ways, ToLine({{d, 0}, {d, 100 - d}, {100, 100 - d}}), kBend), (d));
  // Too far to be told from the ground.
  TEST(!IsPlainBend(ways, ToLine({{-30, 0}, {-30, 130}, {100, 130}}), kBend), ());
}

UNIT_TEST(TrackHints_LeavesTheWays)
{
  auto const straight = ToWays({{{0, 0}, {0, 200}}});
  for (double const x : {50.0, 100.0})
  {
    auto const off = ToLine({{0, 0}, {0, 100}, {x, 150}});
    TEST(!IsPlainBend(straight, off, kBend), (x));
    TEST(!IsPlainBend(straight, Line(off.rbegin(), off.rend()), kBend), ("Joins", x));
  }
  // The way bends to the other side.
  TEST(!IsPlainBend(ToWays({{{0, 0}, {0, 100}, {-100, 100}}}), ToLine(kCorner), kBend), ());
  // The way ends, the track goes on.
  TEST(!IsPlainBend(ToWays({{{0, 0}, {0, 100}}}), ToLine(kCorner), kBend), ());
  // No way, or no map.
  TEST(!IsPlainBend({}, ToLine(kCorner), kBend), ());
}

UNIT_TEST(TrackHints_TurnsBack)
{
  auto const there = ToLine({{0, 0}, {0, 100}, {0, 0}});
  TEST(!IsPlainBend(ToWays({{{0, 0}, {0, 200}}}), there, kBend), ("The way goes on"));
  TEST(!IsPlainBend(ToWays({{{0, 0}, {0, 100}}}), there, kBend), ("At its end"));
  TEST(!IsPlainBend(ToWays({{{0, 0}, {0, 200}}}), ToLine({{4, 0}, {4, 100}, {-4, 100}, {-4, 0}}), kBend),
       ("Recorded there and back"));
}

UNIT_TEST(TrackHints_ShortTrack)
{
  // Clipped by its ends.
  TEST(IsPlainBend(ToWays({kCorner}), ToLine({{0, 90}, {0, 100}, {10, 100}}), kBend), ());
}

UNIT_TEST(TrackHints_ForkByALesserAngle)
{
  using Points = std::vector<std::pair<double, double>>;
  // Aside by 30 degrees to the right, another path goes on straight.
  Points const line = {{0, 0}, {0, 100}, {50, 187}};
  Points const straight = {{0, 100}, {0, 200}};
  auto const angle = GetForkAngle(ToWays({line, straight}), ToLine(line), 1);
  TEST(angle, ());
  TEST_ALMOST_EQUAL_ABS(*angle, 30.0, 1.0, ("To the right"));
  auto const left =
      GetForkAngle(ToWays({{{0, 0}, {0, 100}, {-50, 187}}, straight}), ToLine({{0, 0}, {0, 100}, {-50, 187}}), 1);
  TEST(left, ());
  TEST_ALMOST_EQUAL_ABS(*left, -30.0, 1.0, ());

  // Nothing else there; the other way turns off as much or more; the line goes straight on itself.
  TEST(!GetForkAngle(ToWays({line}), ToLine(line), 1), ());
  TEST(!GetForkAngle(ToWays({line, {{0, 100}, {-50, 187}}}), ToLine(line), 1), ());
  TEST(!GetForkAngle(ToWays({line, {{0, 100}, {-100, 100}}}), ToLine(line), 1), ());
  TEST(!GetForkAngle(ToWays({{{0, 0}, {0, 100}, {15, 200}}, straight}), ToLine({{0, 0}, {0, 100}, {15, 200}}), 1), ());
  // A bridge over it.
  TEST(!GetForkAngle(ToWays({line, {{-5, 0}, {5, 200}}}), ToLine(line), 1), ());
  // Beside the ways: a recorded track.
  TEST(!GetForkAngle(ToWays({line, straight}), ToLine({{8, 0}, {8, 98}, {57, 183}}), 1), ());

  // A lesser way off the road the line goes on by; the line leaves the road by it.
  auto ways = ToWays({line, straight});
  ways[0].m_rank = 2;
  ways[1].m_rank = 1;
  TEST(!GetForkAngle(ways, ToLine(line), 1), ());
  ways = ToWays({{{0, 0}, {0, 100}, {0, 200}}, {{0, 100}, {50, 187}}});
  ways[0].m_rank = 2;
  ways[1].m_rank = 1;
  TEST(GetForkAngle(ways, ToLine(line), 1), ());
}

UNIT_TEST(TrackHints_OnTheMap)
{
  WearableFramework withMap({});
  TEST(withMap.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  WearableFramework withoutMap({});
  auto & dataSource = withMap.GetDataSource();
  RouteBuilder onMap(dataSource);
  RouteBuilder offMap(withoutMap.GetDataSource());

  auto const center = mercator::FromLatLon(53.8983673, 27.560646);
  size_t gone = 0, left = 0, added = 0;
  for (auto const & way :
       ReadWays(dataSource, mercator::RectByCenterXYAndSizeInMeters(center, 3000), scales::GetUpperScale(), {}))
  {
    kml::TrackGeometry track;
    for (auto const & p : way.m_points)
      track.emplace_back(p, geometry::kDefaultAltitudeMeters);
    for (auto const type : {routing::VehicleType::Pedestrian, routing::VehicleType::Bicycle})
    {
      std::shared_ptr<routing::Route> route, all;
      TEST_EQUAL(onMap.BuildTrack(type, way.m_points.front(), track, route), routing::RouterResultCode::NoError, ());
      TEST_EQUAL(offMap.BuildTrack(type, way.m_points.front(), track, all), routing::RouterResultCode::NoError, ());
      auto const & segments = route->GetRouteSegments();
      TEST_EQUAL(segments.size(), all->GetRouteSegments().size(), ());
      TEST_EQUAL(route->GetTotalDistanceMeters(), all->GetTotalDistanceMeters(), ());
      for (size_t i = 0; i < segments.size(); ++i)
      {
        auto const & turn = segments[i].GetTurn();
        auto const & before = all->GetRouteSegments()[i].GetTurn();
        if (turn == before)
        {
          if (i + 1 < segments.size() && (turn.m_turn != routing::turns::CarDirection::None ||
                                          turn.m_pedestrianTurn != routing::turns::PedestrianDirection::None))
            ++left;
          continue;
        }
        if (before.m_turn == routing::turns::CarDirection::None &&
            before.m_pedestrianTurn == routing::turns::PedestrianDirection::None)
        {
          ++added;
          auto const & here = segments[i];
          auto const & same = all->GetRouteSegments()[i];
          TEST(type == routing::VehicleType::Pedestrian
                   ? turn.m_pedestrianTurn == routing::turns::PedestrianDirection::TurnLeft ||
                         turn.m_pedestrianTurn == routing::turns::PedestrianDirection::TurnRight
                   : turn.m_turn != routing::turns::CarDirection::None,
               (turn));
          TEST_EQUAL(here.GetDistFromBeginningMeters(), same.GetDistFromBeginningMeters(), ());
          TEST_EQUAL(here.GetTimeFromBeginningSec(), same.GetTimeFromBeginningSec(), ());
          continue;
        }
        ++gone;
        TEST_EQUAL(turn.m_turn, routing::turns::CarDirection::None, ());
        TEST_EQUAL(turn.m_pedestrianTurn, routing::turns::PedestrianDirection::None, ());
        auto const bend = segments[i].GetJunction().GetPoint();
        auto const near = mercator::RectByCenterXYAndSizeInMeters(bend, 19);
        auto const around = ReadWays(dataSource, near, scales::GetUpperScale(), {});
        TEST(!GetNearestJunction(around, bend, near.SizeX() / 2), (mercator::ToLatLon(bend)));
      }
    }
  }
  TEST_GREATER(gone, 50, ());
  TEST_GREATER(left, 50, ());
  TEST_GREATER(added, 5, ());
  TEST_LESS(added, left / 2, ("No tap at each driveway"));
}
}  // namespace track_hints_tests
