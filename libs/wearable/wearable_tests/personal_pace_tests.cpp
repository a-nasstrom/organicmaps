#include "testing/testing.hpp"

#include "wearable/elevation_profile.hpp"
#include "wearable/guidance.hpp"
#include "wearable/personal_pace.hpp"
#include "wearable/route_ahead.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/wearable_framework.hpp"

#include "routing/route.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

#include <cstdlib>

#include <cmath>
#include <vector>

namespace personal_pace_tests
{
using namespace wearable;

// A route of stretches, each its length and grade, sampled every 10 m from 500 m high, the router going at
// `speed` on the flat and at half of it uphill (> 3%).
struct Route
{
  std::vector<double> m_distances{0};
  std::vector<double> m_altitudes{500};
  std::vector<double> m_seconds{0};

  Route & Add(double length, double grade, double speed = 1.4)
  {
    double const routeSpeed = grade > 0.03 ? speed / 2 : speed;
    for (double done = 10; done <= length + 1e-9; done += 10)
    {
      m_distances.push_back(m_distances.back() + 10);
      m_altitudes.push_back(m_altitudes.back() + 10 * grade);
      m_seconds.push_back(m_seconds.back() + 10 / routeSpeed);
    }
    return *this;
  }
  PersonalPace Pace() const
  {
    PersonalPace pace;
    pace.SetRoute(m_distances, m_altitudes, m_seconds);
    return pace;
  }
};

// A walker going along the route at `factor` times the router's time there, each second.
void Walk(PersonalPace & pace, Route const & route, double from, double to, double factor, double & clock)
{
  for (double meters = from; meters <= to;)
  {
    pace.Update(meters, clock, true);
    clock += 1;
    // The router's speed on the stretch here.
    size_t i = 1;
    while (i + 1 < route.m_distances.size() && route.m_distances[i] <= meters)
      ++i;
    double const speed =
        (route.m_distances[i] - route.m_distances[i - 1]) / (route.m_seconds[i] - route.m_seconds[i - 1]);
    meters += speed / factor;
  }
}

UNIT_TEST(PersonalPace_Bands)
{
  TEST_EQUAL(PersonalPace::GetBand(-0.3), 0, ());
  TEST_EQUAL(PersonalPace::GetBand(-0.1), 1, ());
  TEST_EQUAL(PersonalPace::GetBand(-0.05), 2, ());
  TEST_EQUAL(PersonalPace::GetBand(0), 3, ());
  TEST_EQUAL(PersonalPace::GetBand(0.05), 4, ());
  TEST_EQUAL(PersonalPace::GetBand(0.1), 5, ());
  TEST_EQUAL(PersonalPace::GetBand(0.3), 6, ());
}

// Without a history the time is the router's.
UNIT_TEST(PersonalPace_RouterTimeFirst)
{
  Route route;
  route.Add(2000, 0).Add(1000, 0.08).Add(1000, -0.05);
  auto const pace = route.Pace();
  TEST_ALMOST_EQUAL_ABS(pace.GetSeconds(0, route.m_distances.back()), route.m_seconds.back(), 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(pace.GetSeconds(500, 1500), 1000 / 1.4, 1e-6, ());
  TEST_EQUAL(pace.GetSeconds(1500, 500), 0, ());
}

// A walker slower than the router: after some way the time ahead is the walker's.
UNIT_TEST(PersonalPace_LearnsSlowerWalker)
{
  Route route;
  route.Add(6000, 0);
  auto pace = route.Pace();
  double clock = 0;
  Walk(pace, route, 0, 3000, 1.25, clock);
  double const left = pace.GetSeconds(3000, 6000);
  double const router = 3000 / 1.4;
  // Drawn to 1 by the prior of 10 min against some 36 min walked: near 1.25.
  TEST_GREATER(left, router * 1.18, ());
  TEST_LESS(left, router * 1.25 + 1, ());
}

// Uphill slower than the router, on the flat as it: the uphill band learns, the flat stays.
UNIT_TEST(PersonalPace_LearnsByGrade)
{
  Route route;
  route.Add(2000, 0).Add(2000, 0.1).Add(2000, 0).Add(1000, 0.1);
  auto pace = route.Pace();
  double clock = 0;
  Walk(pace, route, 0, 2000, 1.0, clock);
  // Uphill 1.5 times the router's time.
  Walk(pace, route, 2000, 4000, 1.5, clock);
  size_t const up = PersonalPace::GetBand(0.1);
  size_t const flat = PersonalPace::GetBand(0);
  TEST_GREATER(pace.GetFactor(up), 1.3, ());
  TEST_LESS(pace.GetFactor(flat), 1.15, ());
  // The climb ahead takes longer than the router says, the flat about as long.
  TEST_GREATER(pace.GetSeconds(6000, 7000), 1000 / 0.7 * 1.3, ());
  TEST_LESS(pace.GetSeconds(4000, 6000), 2000 / 1.4 * 1.15, ());
}

// Standing, gaps and jumps do not count.
UNIT_TEST(PersonalPace_StopsAndJumps)
{
  Route route;
  route.Add(6000, 0);
  auto pace = route.Pace();
  double clock = 0;
  Walk(pace, route, 0, 1000, 1.0, clock);
  auto const before = pace.GetBands();
  // Standing 20 min at 1000 m.
  for (int i = 0; i < 1200; ++i)
    pace.Update(1000, clock++, false);
  // A gap of 5 min, then a jump of 2 km in a second.
  clock += 300;
  pace.Update(1000, clock++, true);
  pace.Update(3000, clock++, true);
  auto const & after = pace.GetBands();
  for (size_t band = 0; band < PersonalPace::kBandCount; ++band)
  {
    TEST_ALMOST_EQUAL_ABS(after[band].m_seconds, before[band].m_seconds, 1e-9, ());
    TEST_ALMOST_EQUAL_ABS(after[band].m_routeSeconds, before[band].m_routeSeconds, 1e-9, ());
  }
  TEST_ALMOST_EQUAL_ABS(pace.GetFactor(PersonalPace::GetBand(0)), 1.0, 0.02, ());
}

// The bands are kept between routes, and only the last 4 h of the router's time count.
UNIT_TEST(PersonalPace_KeptAndCapped)
{
  PersonalPace::Bands bands;
  bands[3] = {3600, 4500};
  auto const text = PersonalPace::ToString(bands);
  auto const read = PersonalPace::FromString(text);
  TEST(read, (text));
  TEST_ALMOST_EQUAL_ABS((*read)[3].m_seconds, 4500.0, 0.1, ());
  TEST(!PersonalPace::FromString("1,2;3"), ());
  TEST(!PersonalPace::FromString(""), ());
  TEST(!PersonalPace::FromString("1,2;1,2;1,2;1,2;1,2;1,2;-1,2"), ());

  Route route;
  route.Add(50000, 0);
  auto pace = route.Pace();
  pace.SetBands(*read);
  TEST_ALMOST_EQUAL_ABS(pace.GetFactor(3), (4500 + 300 * pace.GetFactor(3)) / 3900, 0.05, ());
  double clock = 0;
  Walk(pace, route, 0, 50000, 1.0, clock);
  double total = 0;
  for (auto const & band : pace.GetBands())
    total += band.m_routeSeconds;
  TEST_LESS_OR_EQUAL(total, PersonalPace::kMaxSeconds + 1, ());
  // The old slow history faded: about the router's now.
  TEST_ALMOST_EQUAL_ABS(pace.GetFactor(3), 1.0, 0.06, ());
}
// On the real map: a walk over the Kreuzbergl; without a history the user's time is the router's, along the
// whole route and between places.
UNIT_TEST(PersonalPace_RealMap)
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
  std::vector<double> seconds;
  for (double const distance : profile.m_distancesMeters)
    seconds.push_back(route_ahead::GetTimeAt(*route, distance));
  PersonalPace pace;
  pace.SetRoute(profile.m_distancesMeters, altitudes, seconds);
  double const total = route->GetTotalDistanceMeters();
  TEST_ALMOST_EQUAL_ABS(pace.GetSeconds(0, total), route->GetTotalTimeSec(), route->GetTotalTimeSec() * 0.01, ());

  Guidance guidance(route, routing::VehicleType::Pedestrian);
  guidance.SetPace(std::move(pace));
  TEST_ALMOST_EQUAL_ABS(guidance.GetSeconds(500, 1500),
                        route_ahead::GetTimeAt(*route, 1500) - route_ahead::GetTimeAt(*route, 500), 5.0, ());
}
}  // namespace personal_pace_tests
