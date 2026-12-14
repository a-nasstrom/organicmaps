#include "testing/testing.hpp"

#include "wearable/elevation_profile.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_climbs.hpp"
#include "wearable/wearable_framework.hpp"

#include "routing/route.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/logging.hpp"

#include <cstdlib>

#include <cmath>
#include <utility>
#include <vector>

namespace route_climbs_tests
{
using namespace wearable;
using namespace wearable::route_climbs;

// A profile of stretches, each its length and grade, sampled every 10 m from 500 m high.
struct Profile
{
  std::vector<double> m_distances{0};
  std::vector<double> m_altitudes{500};

  Profile & Add(double length, double grade)
  {
    for (double done = 10; done <= length + 1e-9; done += 10)
    {
      m_distances.push_back(m_distances.back() + 10);
      m_altitudes.push_back(m_altitudes.back() + 10 * grade);
    }
    return *this;
  }
  std::vector<Climb> Climbs(Activity activity = Activity::Foot) const
  {
    return GetClimbs(m_distances, m_altitudes, activity);
  }
};

UNIT_TEST(RouteClimbs_MinLength)
{
  TEST_ALMOST_EQUAL_ABS(GetMinLength(Activity::Foot, 0.03), 400.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetMinLength(Activity::Foot, 0.05), 325.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetMinLength(Activity::Foot, 0.07), 250.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetMinLength(Activity::Foot, 0.20), 250.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetMinLength(Activity::Bicycle, 0.20), 500.0, 1e-9, ());
}

UNIT_TEST(RouteClimbs_OneClimb)
{
  auto const climbs = Profile().Add(1000, 0).Add(1000, 0.08).Add(1000, 0).Climbs();
  TEST_EQUAL(climbs.size(), 1, ());
  // Within the smoothing's window; the top exact, by the true heights.
  TEST_ALMOST_EQUAL_ABS(climbs[0].m_startMeters, 1000.0, kSmoothMeters / 2, ());
  TEST_ALMOST_EQUAL_ABS(climbs[0].m_endMeters, 2000.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(climbs[0].GetHeight(), 80.0, 4.0, ());
  TEST_ALMOST_EQUAL_ABS(climbs[0].GetGrade(), 0.08, 0.01, ());
  // The same by bicycle.
  TEST_EQUAL(Profile().Add(1000, 0).Add(1000, 0.08).Climbs(Activity::Bicycle).size(), 1, ());
}

UNIT_TEST(RouteClimbs_NoneDownOrFlat)
{
  TEST(Profile().Add(3000, -0.06).Climbs().empty(), ());
  TEST(Profile().Add(3000, 0).Climbs().empty(), ());
  // Too gentle: 2 km at 2%.
  TEST(Profile().Add(2000, 0.02).Climbs().empty(), ());
}

// Bumps of 10 m up and down every 200 m are rolling hills, not climbs.
UNIT_TEST(RouteClimbs_RollingHills)
{
  Profile profile;
  for (int i = 0; i < 10; ++i)
    profile.Add(100, 0.1).Add(100, -0.1);
  TEST(profile.Climbs().empty(), ());
  TEST(profile.Climbs(Activity::Bicycle).empty(), ());
}

// Short and steep: a climb on foot, not by bicycle (ClimbPro's 500 m).
UNIT_TEST(RouteClimbs_ShortSteep)
{
  Profile profile;
  profile.Add(500, 0).Add(300, 0.08).Add(500, 0);
  TEST_EQUAL(profile.Climbs().size(), 1, ());
  TEST(profile.Climbs(Activity::Bicycle).empty(), ());
  // Too short even on foot: 200 m at 10%.
  TEST(Profile().Add(500, 0).Add(200, 0.1).Add(500, 0).Climbs().empty(), ());
}

// A small dip keeps one climb; a deep one makes two.
UNIT_TEST(RouteClimbs_Dips)
{
  auto const one = Profile().Add(600, 0.08).Add(100, -0.08).Add(600, 0.08).Climbs();
  TEST_EQUAL(one.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(one[0].GetLength(), 1300.0, kSmoothMeters / 2, ());
  TEST_ALMOST_EQUAL_ABS(one[0].GetHeight(), 88.0, 4.0, ());

  auto const two = Profile().Add(600, 0.08).Add(300, -0.1).Add(600, 0.08).Climbs();
  TEST_EQUAL(two.size(), 2, ());
  TEST_LESS(two[0].m_endMeters, two[1].m_startMeters, ());
}

// A long gentle approach does not hide the steep climb after it, nor makes it start too early.
UNIT_TEST(RouteClimbs_GentleStart)
{
  auto const climbs = Profile().Add(2000, 0.005).Add(400, 0.1).Add(500, 0).Climbs();
  TEST_EQUAL(climbs.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(climbs[0].m_startMeters, 2000.0, kSmoothMeters / 2, ());
  TEST_GREATER(climbs[0].GetGrade(), 0.085, ());
}

// Heights wobbling by 3 m, as the terrain's, do not break a climb nor make others.
UNIT_TEST(RouteClimbs_Noise)
{
  Profile profile;
  profile.Add(1000, 0).Add(2000, 0.06).Add(1000, 0);
  for (size_t i = 0; i < profile.m_altitudes.size(); ++i)
    profile.m_altitudes[i] += 3 * std::sin(static_cast<double>(i) * 1.7);
  auto const climbs = profile.Climbs();
  TEST_EQUAL(climbs.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(climbs[0].GetHeight(), 120.0, 8.0, ());
  TEST_ALMOST_EQUAL_ABS(climbs[0].m_startMeters, 1000.0, 100.0, ());
}

UNIT_TEST(RouteClimbs_At)
{
  auto const climbs = Profile().Add(500, 0).Add(500, 0.08).Add(1000, -0.05).Add(500, 0.08).Climbs();
  TEST_EQUAL(climbs.size(), 2, ());
  TEST(!GetClimbAt(climbs, 100), ());
  TEST_EQUAL(GetClimbAt(climbs, 700), 0, ());
  TEST(!GetClimbAt(climbs, 1500), ());
  TEST_EQUAL(GetClimbAt(climbs, climbs[1].m_startMeters + 10), 1, ());
}
// On the real map: a walk over the Kreuzbergl, a wooded hill of Klagenfurt some 80 m above the town, has its
// climb, within the route, by the profile the watch shows.
UNIT_TEST(RouteClimbs_RealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  RouteBuilder builder(framework.GetDataSource());
  builder.SetCountries({name});
  std::shared_ptr<routing::Route> route;
  TEST_EQUAL(builder.Build(routing::VehicleType::Pedestrian,
                           {mercator::FromLatLon(46.6257, 14.2900), mercator::FromLatLon(46.6370, 14.2900)}, route),
             routing::RouterResultCode::NoError, ());
  auto const profile = MakeElevationProfile(*route, 1000, builder.GetBridgesAndTunnels(*route));
  std::vector<double> const altitudes(profile.m_altitudes.begin(), profile.m_altitudes.end());
  auto const climbs = GetClimbs(profile.m_distancesMeters, altitudes, Activity::Foot);
  LOG(LINFO,
      ("Along", route->GetTotalDistanceMeters(), "m, ascent", profile.m_ascentMeters, "m:", climbs.size(), "climbs"));
  TEST_GREATER_OR_EQUAL(climbs.size(), 1, ());
  double previous = -1;
  for (auto const & climb : climbs)
  {
    LOG(LINFO, (climb.m_startMeters, climb.m_endMeters, climb.GetHeight(), climb.GetGrade()));
    TEST_GREATER(climb.m_startMeters, previous, ());
    TEST_GREATER_OR_EQUAL(climb.GetGrade(), kMinGrade, ());
    TEST_LESS_OR_EQUAL(climb.m_endMeters, route->GetTotalDistanceMeters() + 1, ());
    previous = climb.m_endMeters;
  }
}
// A long gentle drag with steep parts: the parts are the climbs.
UNIT_TEST(RouteClimbs_SteepPartsOfDrag)
{
  auto const climbs = Profile().Add(500, 0).Add(900, 0.035).Add(1000, 0.005).Add(900, 0.04).Add(500, 0).Climbs();
  TEST_EQUAL(climbs.size(), 2, ());
  TEST_ALMOST_EQUAL_ABS(climbs[0].m_startMeters, 500.0, kSmoothMeters / 2, ());
  TEST_ALMOST_EQUAL_ABS(climbs[1].m_endMeters, 3300.0, kSmoothMeters / 2, ());
  for (auto const & climb : climbs)
    TEST_GREATER_OR_EQUAL(climb.GetGrade(), kMinGrade, ());
  // A steady gentle drag stays none.
  TEST(Profile().Add(3000, 0.02).Climbs().empty(), ());
}

}  // namespace route_climbs_tests
