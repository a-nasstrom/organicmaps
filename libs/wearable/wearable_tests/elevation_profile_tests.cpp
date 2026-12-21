#include "testing/testing.hpp"

#include "wearable/elevation_profile.hpp"

#include "routing/route.hpp"
#include "routing/routing_helpers.hpp"

#include "geometry/mercator.hpp"

#include <vector>

namespace elevation_profile_tests
{
using namespace wearable;
using geometry::PointWithAltitude;

std::vector<PointWithAltitude> MakeLine(std::vector<geometry::Altitude> const & altitudes)
{
  std::vector<PointWithAltitude> line;
  for (size_t i = 0; i < altitudes.size(); ++i)
    line.emplace_back(mercator::FromLatLon(46.6, 14.3 + 0.001 * static_cast<double>(i)), altitudes[i]);
  return line;
}

// A route over a valley on a bridge: the terrain under the bridge is 40 m lower than its ends.
UNIT_TEST(ElevationProfile_BridgeGoesStraight)
{
  std::vector<geometry::Altitude> const altitudes = {100, 60, 100, 100};
  auto const line = MakeLine({100, 100, 60, 100, 100});
  std::vector<routing::RouteSegment> segments;
  for (size_t i = 0; i < altitudes.size(); ++i)
  {
    segments.emplace_back(routing::Segment(0, 0, static_cast<uint32_t>(i), true),
                          routing::turns::TurnItem(static_cast<uint32_t>(i + 1), routing::turns::CarDirection::None),
                          line[i + 1], routing::RouteSegment::RoadNameInfo());
  }
  routing::FillSegmentInfo({0, 10, 20, 30}, segments);
  routing::Route route;
  route.SetGeometry(line.begin(), line.end());
  route.SetRouteSegments(std::move(segments));

  // Without knowing the bridge, the terrain's dip is a descent and a climb.
  auto const terrain = MakeElevationProfile(route, 10);
  TEST_EQUAL(terrain.m_descentMeters, 40, ());
  TEST_EQUAL(terrain.m_ascentMeters, 40, ());
  TEST_EQUAL(terrain.m_minAltitude, 60, ());

  // The second and third segments are the bridge: its ends stay, the way goes straight between them.
  auto const bridge = MakeElevationProfile(route, 10, {false, true, true, false});
  TEST_EQUAL(bridge.m_descentMeters, 0, ());
  TEST_EQUAL(bridge.m_ascentMeters, 0, ());
  TEST_EQUAL(bridge.m_minAltitude, 100, ());
  TEST_EQUAL(bridge.m_altitudes.size(), 3, ());
}

// The climb along the profile, one value everywhere (watchos F11: 5, 6 and 12 m at once): filtered once at full
// resolution as the total, cumulated at the chart's points; between two places the difference, left the rest.
UNIT_TEST(ElevationProfile_CumulativeAscent)
{
  // 100 m between points: up 20 with a 2 m dip, down 30, up 3 (noise), up 30.
  auto const profile = MakeElevationProfile(MakeLine({100, 103, 110, 108, 120, 90, 93, 123}), 100);
  TEST_EQUAL(profile.m_cumAscentMeters.size(), profile.m_distancesMeters.size(), ());
  TEST_EQUAL(profile.m_cumAscentMeters.front(), 0, ());
  TEST_ALMOST_EQUAL_ABS(profile.m_cumAscentMeters.back(), static_cast<double>(profile.m_ascentMeters), 1e-9, ());
  TEST_EQUAL(profile.m_ascentMeters, 53, ());
  auto const & d = profile.m_distancesMeters;
  auto const & cum = profile.m_cumAscentMeters;
  double const length = d.back();
  // Ahead to the finish from the start, left at the start and the total agree.
  TEST_ALMOST_EQUAL_ABS(GetAscentBetween(d, cum, 0, length), 53.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetAscentLeft(d, cum, 0), 53.0, 1e-9, ());
  // Halfway: what was climbed and what is left add up to the total, whatever the place.
  for (double passed = 0; passed <= length; passed += 37)
  {
    TEST_ALMOST_EQUAL_ABS(GetAscentBetween(d, cum, 0, passed) + GetAscentLeft(d, cum, passed), 53.0, 1e-9, (passed));
    TEST_ALMOST_EQUAL_ABS(GetAscentBetween(d, cum, passed, length), GetAscentLeft(d, cum, passed), 1e-9, (passed));
  }
  // Monotonic, never a descent counted.
  for (size_t i = 1; i < cum.size(); ++i)
    TEST_GREATER_OR_EQUAL(cum[i], cum[i - 1], (i));
  TEST_EQUAL(GetAscentBetween(d, cum, 300, 100), 0, ());
  TEST_EQUAL(GetAscentBetween({}, {}, 0, 100), 0, ());
  TEST_EQUAL(GetAscentLeft({}, {}, 0), 0, ());
}

UNIT_TEST(ElevationProfile_Totals)
{
  // Changes within 5 m are noise: 100 -> 110 -> 120 climbs 20 m, the 2 m dip is ignored.
  auto const profile = MakeElevationProfile(MakeLine({100, 103, 110, 108, 120, 90}), 100);
  TEST(!profile.IsEmpty(), ());
  TEST_EQUAL(profile.m_ascentMeters, 20, ());
  TEST_EQUAL(profile.m_descentMeters, 30, ());
  TEST_EQUAL(profile.m_minAltitude, 90, ());
  TEST_EQUAL(profile.m_maxAltitude, 120, ());
  TEST_EQUAL(profile.m_altitudes.size(), 6, ());
  TEST_EQUAL(profile.m_altitudes.front(), 100, ());
  TEST_EQUAL(profile.m_altitudes.back(), 90, ());
  TEST_EQUAL(profile.m_distancesMeters.front(), 0, ());
  TEST_ALMOST_EQUAL_ABS(
      profile.m_distancesMeters.back(),
      mercator::DistanceOnEarth(MakeLine({0}).front().GetPoint(), MakeLine({0, 0, 0, 0, 0, 0}).back().GetPoint()), 1.0,
      ());
}

UNIT_TEST(ElevationProfile_FlatLineTakesRawTotals)
{
  auto const profile = MakeElevationProfile(MakeLine({100, 102, 104, 103}), 100);
  TEST_EQUAL(profile.m_ascentMeters, 4, ());
  TEST_EQUAL(profile.m_descentMeters, 1, ());
}

UNIT_TEST(ElevationProfile_Chart)
{
  std::vector<geometry::Altitude> altitudes;
  for (int i = 0; i <= 100; ++i)
    altitudes.push_back(static_cast<geometry::Altitude>(200 + i));
  auto const profile = MakeElevationProfile(MakeLine(altitudes), 11);
  TEST_EQUAL(profile.m_altitudes.size(), 11, ());
  TEST_EQUAL(profile.m_distancesMeters.size(), 11, ());
  // Even steps along a steady climb.
  for (size_t i = 0; i < profile.m_altitudes.size(); ++i)
    TEST_EQUAL(profile.m_altitudes[i], 200 + 10 * static_cast<int>(i), (i));
  // Counted by steps over 5 m: the last 4 m are not.
  TEST_EQUAL(profile.m_ascentMeters, 96, ());
}

UNIT_TEST(ElevationProfile_NoHeights)
{
  TEST(MakeElevationProfile(MakeLine({}), 10).IsEmpty(), ());
  TEST(MakeElevationProfile(MakeLine({120}), 10).IsEmpty(), ());
  // Maps without heights give the default height, and points may have none.
  TEST(MakeElevationProfile(MakeLine({0, 0, 0}), 10).IsEmpty(), ());
  TEST(MakeElevationProfile(MakeLine({geometry::kInvalidAltitude, geometry::kInvalidAltitude}), 10).IsEmpty(), ());
}

UNIT_TEST(ElevationProfile_DistanceAlong)
{
  auto const line = MakeLine({100, 110, 120});
  double const step = mercator::DistanceOnEarth(line[0].GetPoint(), line[1].GetPoint());
  TEST_ALMOST_EQUAL_ABS(GetDistanceAlong(line, line[0].GetPoint()), 0.0, 1e-6, ());
  // A point beside the middle of the second segment.
  m2::PointD const beside = (line[1].GetPoint() + line[2].GetPoint()) / 2 + m2::PointD(0, 0.0001);
  TEST_ALMOST_EQUAL_ABS(GetDistanceAlong(line, beside), step * 1.5, 1.0, ());
  // Beyond the end.
  TEST_ALMOST_EQUAL_ABS(GetDistanceAlong(line, line[2].GetPoint() + m2::PointD(0.01, 0)), step * 2, 1.0, ());
}
UNIT_TEST(ElevationProfile_HikingGrade)
{
  // NPS Shenandoah: sqrt(2 * gain ft * miles). 9.6 km and 211 m: 692 ft, 5.97 mi, about 91, moderate.
  TEST_ALMOST_EQUAL_ABS(GetHikingDifficultyRating(9600, 211), 90.9, 0.1, ());
  TEST_EQUAL(GetHikingGrade(9600, 211), 2, ());
  // A level walk is the easiest whatever its length; 37 km and 1170 m (about 422) is very strenuous.
  TEST_EQUAL(GetHikingGrade(20000, 0), 1, ());
  TEST_EQUAL(GetHikingGrade(3000, 100), 1, ());
  TEST_EQUAL(GetHikingGrade(37300, 1170), 5, ());
  // 12.3 km and 300 m, about 123: moderately strenuous.
  TEST_EQUAL(GetHikingGrade(12300, 300), 3, ());
}

UNIT_TEST(ElevationProfile_SlopeGrade)
{
  // Tobler: level and gentle slopes are easy; steep climbs and steep descents are hard on foot.
  TEST_EQUAL(GetHikingSlopeGrade(0), 1, ());
  TEST_EQUAL(GetHikingSlopeGrade(-0.1), 1, ());
  TEST_EQUAL(GetHikingSlopeGrade(0.1), 2, ());
  TEST_EQUAL(GetHikingSlopeGrade(0.2), 3, ());
  TEST_EQUAL(GetHikingSlopeGrade(0.3), 4, ());
  TEST_EQUAL(GetHikingSlopeGrade(0.45), 5, ());
  TEST_EQUAL(GetHikingSlopeGrade(-0.3), 3, ());
  TEST_EQUAL(GetHikingSlopeGrade(-0.45), 4, ());
  TEST_EQUAL(GetHikingSlopeGrade(-0.6), 5, ());

  // Cycling climb bands: 3, 6, 9 and 12%; down is easy.
  TEST_EQUAL(GetCyclingSlopeGrade(0.02), 1, ());
  TEST_EQUAL(GetCyclingSlopeGrade(0.05), 2, ());
  TEST_EQUAL(GetCyclingSlopeGrade(0.07), 3, ());
  TEST_EQUAL(GetCyclingSlopeGrade(0.1), 4, ());
  TEST_EQUAL(GetCyclingSlopeGrade(0.15), 5, ());
  TEST_EQUAL(GetCyclingSlopeGrade(-0.15), 1, ());
}

UNIT_TEST(ElevationProfile_CyclingGrade)
{
  // British Cycling Grading: km * climb km, as its chart has 160 km with 1 km of climb at 160.
  TEST_ALMOST_EQUAL_ABS(GetCyclingDifficultyScore(160000, 1000), 160.0, 1e-9, ());
  TEST_EQUAL(GetCyclingGrade(160000, 1000), 2, ());
  // The trail very strenuous on foot is an easy ride: 37.3 km with 1.17 km of climb scores 44.
  TEST_EQUAL(GetCyclingGrade(37300, 1170), 1, ());
  TEST_EQUAL(GetCyclingGrade(100000, 2500), 3, ());
  TEST_EQUAL(GetCyclingGrade(100000, 3500), 4, ());
  TEST_EQUAL(GetCyclingGrade(200000, 2500), 5, ());
}

UNIT_TEST(ElevationProfile_GradeDistance)
{
  // 10 km with 240 m: an NPS rating just under 100, at the top of the class of grade 2.
  double const rating = GetHikingDifficultyRating(10000, 240);
  TEST(rating > 95 && rating < 100, (rating));
  TEST_EQUAL(GetHikingGradeDistance(10000, 240, 2), 0.0, ());
  TEST_ALMOST_EQUAL_ABS(GetHikingGradeDistance(10000, 240, 3), (100 - rating) / 50, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(GetHikingGradeDistance(10000, 240, 1), (rating - 50) / 50, 1e-9, ());
  // The hardest class has no upper bound.
  TEST_EQUAL(GetHikingGradeDistance(30000, 3000, 5), 0.0, ());

  // 30 km: more climb is nearer to a harder band even in the same grade.
  TEST_EQUAL(GetCyclingGrade(30000, 154), GetCyclingGrade(30000, 528), ());
  TEST_LESS(GetCyclingGradeDistance(30000, 528, 3), GetCyclingGradeDistance(30000, 154, 3), ());
  TEST_EQUAL(GetCyclingGradeDistance(100000, 1500, 2), 0.0, ());
}
}  // namespace elevation_profile_tests
