#include "testing/testing.hpp"

#include "wearable/workout_metrics.hpp"

#include <algorithm>

namespace workout_metrics_tests
{
using namespace wearable;
using namespace wearable::workout_metrics;

bool Contains(MetricPages const & pages, Metric metric)
{
  return std::any_of(pages.begin(), pages.end(), [&](MetricPage const & page)
  { return std::find(page.begin(), page.end(), metric) != page.end(); });
}

UNIT_TEST(WorkoutMetrics_DefaultPages)
{
  for (auto const navigating : {false, true})
  {
    for (uint8_t k = 0; k < static_cast<uint8_t>(WorkoutKind::Count); ++k)
    {
      auto const kind = static_cast<WorkoutKind>(k);
      auto const pages = GetDefaultPages(kind, navigating);
      TEST(!pages.empty(), ());
      // The time first, as the Workout app; every field available and no page over four.
      TEST_EQUAL(pages[0][0], Metric::ElapsedTime, ());
      for (auto const & page : pages)
      {
        TEST(!page.empty() && page.size() <= kFieldsPerPage, (page));
        for (auto const metric : page)
          TEST(IsAvailable(metric, kind, navigating), (metric, k, navigating));
      }
      // Navigating, the way ahead on the first page: the distance left and the arrival; the time left after.
      TEST_EQUAL(Contains(pages, Metric::RemainingDistance), navigating, ());
      if (navigating)
      {
        TEST_EQUAL(pages[0][1], Metric::RemainingDistance, ());
        TEST_EQUAL(pages[0][2], Metric::Arrival, ());
        TEST(Contains({pages[1]}, Metric::RemainingTime), ());
      }
      // Hiking and riding a route, the time to the sunset at hand.
      bool const outdoors = kind == WorkoutKind::Hike || kind == WorkoutKind::Ride;
      TEST_EQUAL(Contains(pages, Metric::TimeToSunset), navigating && outdoors, (k));
      // No metric twice.
      std::vector<Metric> all;
      for (auto const & page : pages)
        all.insert(all.end(), page.begin(), page.end());
      std::sort(all.begin(), all.end());
      TEST(std::adjacent_find(all.begin(), all.end()) == all.end(), (all));
    }
  }
  // Pace on foot, speed on wheels; a hike shows the climbing first.
  TEST(Contains(GetDefaultPages(WorkoutKind::Walk, false), Metric::CurrentPace), ());
  TEST(Contains(GetDefaultPages(WorkoutKind::Ride, false), Metric::CurrentSpeed), ());
  TEST_EQUAL(GetDefaultPages(WorkoutKind::Hike, false)[0][2], Metric::Ascent, ());
}

UNIT_TEST(WorkoutMetrics_Choices)
{
  auto const walk = GetChoices(WorkoutKind::Walk, false);
  TEST(std::find(walk.begin(), walk.end(), Metric::CurrentPace) != walk.end(), ());
  TEST(std::find(walk.begin(), walk.end(), Metric::CurrentSpeed) == walk.end(), ());
  TEST(std::find(walk.begin(), walk.end(), Metric::Arrival) == walk.end(), ());
  auto const drive = GetChoices(WorkoutKind::Drive, true);
  TEST(std::find(drive.begin(), drive.end(), Metric::Steps) == drive.end(), ());
  TEST(std::find(drive.begin(), drive.end(), Metric::Arrival) != drive.end(), ());
}

UNIT_TEST(WorkoutMetrics_LargeType)
{
  MetricPages const pages = {{Metric::ElapsedTime, Metric::Distance, Metric::CurrentPace, Metric::HeartRate},
                             {Metric::Ascent, Metric::Energy, Metric::Steps}};
  auto const large = ToLargeType(pages);
  TEST_EQUAL(large.size(), 4, ());
  TEST_EQUAL(large[0], MetricPage({Metric::ElapsedTime, Metric::Distance}), ());
  TEST_EQUAL(large[3], MetricPage({Metric::Steps}), ());
}

UNIT_TEST(WorkoutMetrics_KeptPages)
{
  auto const pages = GetDefaultPages(WorkoutKind::Hike, true);
  auto const text = ToString(pages);
  TEST_EQUAL(FromString(text, WorkoutKind::Hike, true), pages, (text));
  // Broken text, a metric out of the catalog or not for the kind, a page too long: none.
  TEST(!FromString("", WorkoutKind::Walk, false), ());
  TEST(!FromString("0,x", WorkoutKind::Walk, false), ());
  TEST(!FromString("0,99", WorkoutKind::Walk, false), ());
  TEST(!FromString(ToString({{Metric::CurrentSpeed}}), WorkoutKind::Walk, false), ());
  TEST(!FromString("0,1,2,3,6", WorkoutKind::Walk, false), ());
  // A navigation's pages are not a recording's, and the other way round.
  TEST(!FromString(text, WorkoutKind::Hike, false), ());
  TEST(!FromString(ToString(GetDefaultPages(WorkoutKind::Hike, false)), WorkoutKind::Hike, true), ());
}

UNIT_TEST(WorkoutMetrics_CurrentSpeed)
{
  std::vector<WorkoutPoint> points;
  TEST(!GetCurrentSpeed(points), ());
  // 1.5 m/s for a minute, then 3 m/s: the current speed follows the last half minute.
  for (int t = 0; t <= 60; t += 5)
    points.push_back({static_cast<double>(t), 1.5 * t, {}, {}});
  TEST_ALMOST_EQUAL_ABS(*GetCurrentSpeed(points), 1.5, 1e-9, ());
  for (int t = 65; t <= 90; t += 5)
    points.push_back({static_cast<double>(t), 90 + 3.0 * (t - 60), {}, {}});
  TEST_ALMOST_EQUAL_ABS(*GetCurrentSpeed(points), 3.0, 1e-9, ());
  // Under the window from the start: not yet.
  TEST(!GetCurrentSpeed({{0, 0, {}, {}}, {20, 30, {}, {}}}), ());
}

UNIT_TEST(WorkoutMetrics_Zone)
{
  TEST(!GetZone(80, 200), ("Below 50 %"));
  TEST_EQUAL(GetZone(100, 200), 1, ());
  TEST_EQUAL(GetZone(139, 200), 2, ());
  TEST_EQUAL(GetZone(170, 200), 4, ());
  TEST_EQUAL(GetZone(210, 200), 5, ("Above the maximum is the last"));
  TEST(!GetZone(150, 0), ());
}

UNIT_TEST(WorkoutMetrics_Climbs)
{
  TEST(!GetClimbs({}), ());
  TEST(!GetClimbs({{0, 0, 400, {}}}), ());
  // Noise under 5 m is not climbing; 400 → 420 → 410 → 430.
  std::vector<WorkoutPoint> const points = {{0, 0, 400, {}},   {5, 10, 403, {}}, {10, 20, 420, {}}, {15, 30, 417, {}},
                                            {20, 40, 410, {}}, {25, 50, {}, {}}, {30, 60, 430, {}}};
  auto const climbs = GetClimbs(points);
  TEST(climbs, ());
  TEST_ALMOST_EQUAL_ABS(climbs->m_ascent, 40.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(climbs->m_descent, 10.0, 1e-9, ());
}
}  // namespace workout_metrics_tests
