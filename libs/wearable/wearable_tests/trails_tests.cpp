#include "testing/testing.hpp"

#include "wearable/route_builder.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

#include <algorithm>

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
  TEST_EQUAL(builder.BuildTrailRoute(routing::VehicleType::Bicycle, start, trails.front().m_relation, route),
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

  // A tile on the trail has stripes in its color only when trails are shown.
  m2::PointD const & point = lines.front()[lines.front().size() / 2].GetPoint();
  Viewport const viewport{point, 15, 512, 512};
  auto const key = framework.GetVisibleTiles(viewport).front().m_key;
  auto const countStripes = [&](cpu_render::DisplayList const & list)
  {
    return std::count_if(list.m_geometry.begin(), list.m_geometry.end(), [&](auto const & primitive)
    {
      auto const * line = std::get_if<cpu_render::LinePrimitive>(&primitive);
      return line && line->m_style.m_color == trails.front().m_color;
    });
  };
  auto const hidden = countStripes(framework.RenderTile(key));
  framework.SetTrailsVisible(true /* hiking */, true /* cycling */);
  auto const shown = countStripes(framework.RenderTile(key));
  TEST_GREATER(shown, hidden, (key));

  // As in drape, not below zoom 12.
  auto const farKey = framework.GetVisibleTiles(Viewport{point, 11, 512, 512}).front().m_key;
  framework.SetTrailsVisible(false /* hiking */, false /* cycling */);
  auto const farHidden = countStripes(framework.RenderTile(farKey));
  framework.SetTrailsVisible(true /* hiking */, true /* cycling */);
  TEST_EQUAL(countStripes(framework.RenderTile(farKey)), farHidden, (farKey));
}
}  // namespace trails_tests
