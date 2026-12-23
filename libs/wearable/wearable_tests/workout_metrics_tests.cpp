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
    for (auto const kind : {WorkoutKind::Walk, WorkoutKind::Ride})
    {
      auto const k = static_cast<int>(kind);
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
      // Walking or riding a route, the time to the sunset at hand.
      TEST_EQUAL(Contains(pages, Metric::TimeToSunset), navigating, (k));
      // No metric twice.
      std::vector<Metric> all;
      for (auto const & page : pages)
        all.insert(all.end(), page.begin(), page.end());
      std::sort(all.begin(), all.end());
      TEST(std::adjacent_find(all.begin(), all.end()) == all.end(), (all));
    }
  }
  // Pace on foot, speed on wheels; a walk is a hike too: the climb and the height on its second page.
  TEST(Contains(GetDefaultPages(WorkoutKind::Walk, false), Metric::CurrentPace), ());
  TEST(Contains(GetDefaultPages(WorkoutKind::Ride, false), Metric::CurrentSpeed), ());
  for (auto const navigating : {false, true})
  {
    auto const walk = GetDefaultPages(WorkoutKind::Walk, navigating);
    TEST(Contains({walk[0]}, Metric::CurrentPace), ());
    TEST(Contains({walk[navigating ? 2 : 1]}, Metric::Ascent), ());
    TEST(Contains({walk[navigating ? 2 : 1]}, Metric::Altitude), ());
  }
}

UNIT_TEST(WorkoutMetrics_Choices)
{
  auto const walk = GetChoices(WorkoutKind::Walk, false);
  TEST(std::find(walk.begin(), walk.end(), Metric::CurrentPace) != walk.end(), ());
  TEST(std::find(walk.begin(), walk.end(), Metric::CurrentSpeed) == walk.end(), ());
  TEST(std::find(walk.begin(), walk.end(), Metric::Arrival) == walk.end(), ());
  auto const ride = GetChoices(WorkoutKind::Ride, true);
  TEST(std::find(ride.begin(), ride.end(), Metric::Steps) == ride.end(), ());
  TEST(std::find(ride.begin(), ride.end(), Metric::Arrival) != ride.end(), ());
}

// The climb left is of the side panel: not offered on the pages, nor taken from kept text.
UNIT_TEST(WorkoutMetrics_RemainingAscentIsOfThePanel)
{
  for (auto const kind : {WorkoutKind::Walk, WorkoutKind::Ride})
  {
    TEST(!IsAvailable(Metric::RemainingAscent, kind, true), ());
    TEST(!FromString(ToString({{Metric::RemainingAscent}}), kind, true), ());
  }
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
  auto const pages = GetDefaultPages(WorkoutKind::Walk, true);
  auto const text = ToString(pages);
  TEST_EQUAL(FromString(text, WorkoutKind::Walk, true), pages, (text));
  // Broken text, a metric out of the catalog or not for the kind, a page too long: none.
  TEST(!FromString("", WorkoutKind::Walk, false), ());
  TEST(!FromString("0,x", WorkoutKind::Walk, false), ());
  TEST(!FromString("0,99", WorkoutKind::Walk, false), ());
  TEST(!FromString(ToString({{Metric::CurrentSpeed}}), WorkoutKind::Walk, false), ());
  TEST(!FromString("0,1,2,3,6", WorkoutKind::Walk, false), ());
  // A navigation's pages are not a recording's, and the other way round.
  TEST(!FromString(text, WorkoutKind::Walk, false), ());
  TEST(!FromString(ToString(GetDefaultPages(WorkoutKind::Walk, false)), WorkoutKind::Walk, true), ());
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
// Run report W9 (watchOS F12): a trail's "↘ 0 m" and a summary's climb and descent 0 under a chart that falls 6 m are
// the 5 m dead band at work, kept on purpose (the phone's ElevationInfo counts so too): drops of 4 and 5 m, and a fall
// of 6 m from a high point that is 2 m above the reference, are noise.
UNIT_TEST(WorkoutMetrics_DeadBandKeepsSmallDrops)
{
  ClimbCounter lendweg;
  for (double const height : {450.0, 446.0, 452.0, 447.0})
    lendweg.Add(height);
  TEST_EQUAL(lendweg.Get()->m_ascent, 0, ());
  TEST_EQUAL(lendweg.Get()->m_descent, 0, ());
  ClimbCounter summary;
  for (double const height : {450.0, 452.0, 446.0})
    summary.Add(height);
  TEST_EQUAL(summary.Get()->m_descent, 0, ());
  // Beyond the band from the reference it counts, all of it.
  summary.Add(444);
  TEST_EQUAL(summary.Get()->m_descent, 6, ());
}

}  // namespace workout_metrics_tests
