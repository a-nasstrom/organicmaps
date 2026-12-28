#include "testing/testing.hpp"

#include "wearable/guidance.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace trails_tests
{
using namespace wearable;
using Type = feature::RouteRelationBase::Type;

// Central Minsk on the test map, near its cycle route.
m2::PointD const kCenter = mercator::FromLatLon(53.8983673, 27.560646);

void RegisterTestMap(WearableFramework & framework)
{
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
}

UNIT_TEST(Trails_FindAndBuild)
{
  WearableFramework framework({});
  RegisterTestMap(framework);
  RouteBuilder builder(framework.GetDataSource());

  auto const trails = builder.FindTrails(kCenter, 5000, 10);
  TEST(!trails.empty(), ());
  // Only walking, hiking and cycling routes, the nearest first.
  for (auto const & trail : trails)
  {
    TEST(trail.m_type == Type::Foot || trail.m_type == Type::Hiking || trail.m_type == Type::Bicycle ||
             trail.m_type == Type::MTB,
         (trail.m_name));
    TEST(!trail.m_name.empty(), ());
    TEST_LESS_OR_EQUAL(trail.m_distanceMeters, 5000, ());
    TEST_EQUAL(trail.m_color >> 24, 0xFF, ("Opaque", trail.m_name));
  }
  TEST(std::is_sorted(trails.begin(), trails.end(),
                      [](Trail const & l, Trail const & r) { return l.m_distanceMeters < r.m_distanceMeters; }),
       ());

  auto const lines = builder.BuildTrail(trails.front().m_relation);
  TEST(!lines.empty(), ());
  for (auto const & line : lines)
    TEST_GREATER_OR_EQUAL(line.size(), 2, ());

  // Nothing far from the map.
  TEST(builder.FindTrails(mercator::FromLatLon(0, 0), 5000, 10).empty(), ());
}

UNIT_TEST(Trails_Route)
{
  WearableFramework framework({});
  RegisterTestMap(framework);
  RouteBuilder builder(framework.GetDataSource());
  auto const trails = builder.FindTrails(kCenter, 5000, 1);
  TEST_EQUAL(trails.size(), 1, ());
  auto lines = builder.BuildTrail(trails.front().m_relation);
  auto const & longest =
      *std::max_element(lines.begin(), lines.end(), [](auto const & l, auto const & r) { return l.size() < r.size(); });

  // From the nearer end of the trail to the farther one.
  m2::PointD const start = longest.back().GetPoint() + m2::PointD(0.0001, 0);
  std::shared_ptr<routing::Route> route;
  TEST_EQUAL(builder.BuildTrailRoute(routing::VehicleType::Bicycle, start, trails.front().m_relation, {},
                                     false /* reverse */, route),
             routing::RouterResultCode::NoError, ());
  TEST(route && route->IsTrack(), ());
  TEST(route->GetPoly().Back().EqualDxDy(longest.front().GetPoint(), mercator::kPointEqualityEps), ());
  TEST_GREATER(route->GetTotalDistanceMeters(), 0, ());
}

UNIT_TEST(Trails_Drawn)
{
  WearableFramework framework({});
  RegisterTestMap(framework);
  RouteBuilder builder(framework.GetDataSource());
  auto const trails = builder.FindTrails(kCenter, 5000, 1);
  TEST_EQUAL(trails.size(), 1, ());
  auto const lines = builder.BuildTrail(trails.front().m_relation);
  TEST(!lines.empty() && lines.front().size() > 1, ());

  // The tiles on the trail have its band only when trails are shown.
  m2::PointD const & point = lines.front()[lines.front().size() / 2].GetPoint();
  auto const countBands = [&](int zoom)
  {
    size_t count = 0;
    for (auto const & tile : framework.GetVisibleTiles(Viewport{point, static_cast<double>(zoom), 512, 512}))
      for (auto const & primitive : framework.RenderTile(tile.m_key).m_geometry)
        if (auto const * layer = std::get_if<cpu_render::LineLayerPrimitive>(&primitive))
          count += layer->m_lines.size();
    return count;
  };
  TEST_EQUAL(countBands(15), 0, ());
  framework.SetTrailsVisible(true /* hiking */, true /* cycling */);
  TEST_GREATER(countBands(15), 0, ());
  TEST_GREATER(countBands(12), 0, ());
  // As in drape, not below zoom 12.
  TEST_EQUAL(countBands(11), 0, ());
}

UNIT_TEST(Trails_UnderTap)
{
  WearableFramework framework({});
  RegisterTestMap(framework);
  RouteBuilder builder(framework.GetDataSource());
  auto const trails = builder.FindTrails(kCenter, 5000, 1);
  TEST_EQUAL(trails.size(), 1, ());
  auto const lines = builder.BuildTrail(trails.front().m_relation);
  auto const & line =
      *std::max_element(lines.begin(), lines.end(), [](auto const & l, auto const & r) { return l.size() < r.size(); });

  // A tap between two points of the trail finds it, even when both points are far from the tap.
  size_t longest = 1;
  for (size_t i = 2; i < line.size(); ++i)
  {
    if (mercator::DistanceOnEarth(line[i - 1].GetPoint(), line[i].GetPoint()) >
        mercator::DistanceOnEarth(line[longest - 1].GetPoint(), line[longest].GetPoint()))
    {
      longest = i;
    }
  }
  m2::PointD const a = line[longest - 1].GetPoint(), b = line[longest].GetPoint();
  m2::PointD const tap = (a + b) / 2;
  double constexpr kTapMeters = 15;
  TEST_GREATER(std::min(mercator::DistanceOnEarth(tap, a), mercator::DistanceOnEarth(tap, b)), kTapMeters,
               ("The test needs a segment longer than two taps"));
  auto const found = builder.FindTrails(tap, kTapMeters, 5);
  TEST(std::any_of(found.begin(), found.end(),
                   [&](Trail const & t) { return t.m_relation == trails.front().m_relation; }),
       ());
}
UNIT_TEST(Trails_RouteFromTap)
{
  WearableFramework framework({});
  RegisterTestMap(framework);
  RouteBuilder builder(framework.GetDataSource());
  auto const trails = builder.FindTrails(kCenter, 5000, 1);
  TEST_EQUAL(trails.size(), 1, ());
  auto lines = builder.BuildTrail(trails.front().m_relation);
  auto const & line =
      *std::max_element(lines.begin(), lines.end(), [](auto const & l, auto const & r) { return l.size() < r.size(); });
  // A tap in the middle of the trail: the route goes from there to its end, or to its start reversed.
  m2::PointD const tap = line[line.size() / 2].GetPoint();
  m2::PointD const start = tap + m2::PointD(0.001, 0);
  std::shared_ptr<routing::Route> forward, backward;
  TEST_EQUAL(builder.BuildTrailRoute(routing::VehicleType::Pedestrian, start, trails.front().m_relation, tap,
                                     false /* reverse */, forward),
             routing::RouterResultCode::NoError, ());
  TEST(forward->GetPoly().Back().EqualDxDy(line.back().GetPoint(), mercator::kPointEqualityEps), ());
  TEST_EQUAL(builder.BuildTrailRoute(routing::VehicleType::Pedestrian, start, trails.front().m_relation, tap,
                                     true /* reverse */, backward),
             routing::RouterResultCode::NoError, ());
  TEST(backward->GetPoly().Back().EqualDxDy(line.front().GetPoint(), mercator::kPointEqualityEps), ());
  // Only the part after the tap: shorter than the whole trail.
  double length = 0;
  for (size_t i = 1; i < line.size(); ++i)
    length += mercator::DistanceOnEarth(line[i - 1].GetPoint(), line[i].GetPoint());
  TEST_LESS(forward->GetTotalDistanceMeters() + backward->GetTotalDistanceMeters(), length + 1000, ());
}

UNIT_TEST(Trails_NearestPoint)
{
  // Meters east and north of a point in the Alps.
  auto const at = [](double east, double north)
  { return mercator::GetSmPoint(mercator::FromLatLon(46.62, 14.3), east, north); };
  auto const line = [&](std::vector<std::pair<double, double>> const & points)
  {
    kml::TrackGeometry result;
    for (auto const & [east, north] : points)
      result.emplace_back(at(east, north), geometry::kInvalidAltitude);
    return result;
  };
  auto const check =
      [&](std::vector<kml::TrackGeometry> const & lines, m2::PointD const & user, m2::PointD const & point)
  {
    auto const nearest = GetNearestTrailPoint(lines, user);
    TEST(nearest, ());
    TEST_LESS(mercator::DistanceOnEarth(nearest->m_point, point), 1, ());
    TEST_ALMOST_EQUAL_ABS(nearest->m_meters, mercator::DistanceOnEarth(user, point), 1.0, ());
    return nearest->IsOnTrail();
  };

  // In the middle of a long segment, not at its ends; beyond an end the end itself.
  auto const straight = line({{0, 0}, {2000, 0}});
  TEST(!check({straight}, at(700, 300), at(700, 0)), ());
  TEST(!check({straight}, at(2300, 100), at(2000, 0)), ());

  // Of the pieces the nearest one, not the longest nor the first.
  auto const other = line({{2500, 0}, {2500, 500}});
  TEST(!check({straight, other}, at(2400, 250), at(2500, 250)), ());
  TEST(!check({other, straight}, at(2400, 250), at(2500, 250)), ());

  // A round trail from inside and from its joint, where the line begins and ends.
  auto const round = line({{0, 0}, {1000, 0}, {1000, 1000}, {0, 1000}, {0, 0}});
  TEST(!check({round}, at(300, 500), at(0, 500)), ());
  TEST(!check({round}, at(-100, -100), at(0, 0)), ());

  // On it nearer than 25 m.
  TEST(check({straight}, at(700, 24), at(700, 0)), ());
  TEST(!check({straight}, at(700, 26), at(700, 0)), ());

  // Nothing to go to.
  TEST(!GetNearestTrailPoint({}, at(0, 0)), ());
  TEST(!GetNearestTrailPoint({line({{0, 0}})}, at(0, 0)), ());
}
}  // namespace trails_tests
