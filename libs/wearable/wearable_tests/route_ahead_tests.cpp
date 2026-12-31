#include "testing/testing.hpp"

#include "wearable/route_ahead.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/wearable_framework.hpp"

#include "coding/string_utf8_multilang.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/logging.hpp"

#include <cstdlib>

namespace route_ahead_tests
{
using namespace wearable;
using namespace wearable::route_ahead;

// A point the meters east and north of a start in Klagenfurt.
m2::PointD At(double east, double north)
{
  return mercator::FromLatLon(46.62 + north / 111320.0, 14.30 + east / (111320.0 * 0.687));
}

// The marks beside the route within the corridor, ordered along it, the stops and the finish; not those beyond it.
UNIT_TEST(RouteAhead_MarksStopsFinish)
{
  WearableFramework framework({});
  std::vector<m2::PointD> const route = {At(0, 0), At(1000, 0), At(1000, 1000)};
  std::vector<AheadMark> const marks = {{At(1050, 600), "Hut"},  // 50 m beside, 1.6 km along
                                        {At(300, 30), "Bench"},  // 30 m beside, 300 m along
                                        {At(500, 200), "Far"}};  // 200 m away
  auto const ahead =
      FindAhead(framework.GetDataSource(), route, marks, {At(1000, 500)}, StringUtf8Multilang::kDefaultCode);
  TEST_EQUAL(ahead.size(), 4, (ahead.size()));
  TEST_EQUAL(ahead[0].m_kind, AheadKind::Mark, ());
  TEST_EQUAL(ahead[0].m_name, "Bench", ());
  TEST_ALMOST_EQUAL_ABS(ahead[0].m_routeMeters, 300.0, 5.0, ());
  TEST_ALMOST_EQUAL_ABS(ahead[0].m_offsetMeters, 30.0, 2.0, ());
  TEST_EQUAL(ahead[1].m_kind, AheadKind::Stop, ());
  TEST_ALMOST_EQUAL_ABS(ahead[1].m_routeMeters, 1500.0, 10.0, ());
  TEST_EQUAL(ahead[2].m_name, "Hut", ());
  TEST_ALMOST_EQUAL_ABS(ahead[2].m_routeMeters, 1600.0, 10.0, ());
  TEST_EQUAL(ahead[3].m_kind, AheadKind::Finish, ());
  TEST_ALMOST_EQUAL_ABS(ahead[3].m_routeMeters, 2000.0, 10.0, ());

  TEST(FindAhead(framework.GetDataSource(), {At(0, 0)}, marks, {}, StringUtf8Multilang::kDefaultCode).empty(), ());
}

UNIT_TEST(RouteAhead_NearPlace)
{
  std::vector<double> const places = {300, 330, 900};
  TEST(!GetNearPlace(places, 0, 199), ());
  TEST_EQUAL(GetNearPlace(places, 0, 200), 0, ());
  // Two near at once: one after the other, the second as soon as the first is told.
  TEST_EQUAL(GetNearPlace(places, 0, 250), 0, ());
  TEST_EQUAL(GetNearPlace(places, 1, 250), 1, ());
  TEST(!GetNearPlace(places, 2, 250), ());
  // Not told in time (a close turn): left out once passed, the next one is still told.
  TEST_EQUAL(GetNearPlace(places, 0, 319), 0, ());
  TEST_EQUAL(GetNearPlace(places, 0, 320), 1, ());
  TEST(!GetNearPlace(places, 0, 360), ());
  // A jump over some of them.
  TEST_EQUAL(GetNearPlace(places, 0, 850), 2, ());
  TEST(!GetNearPlace({}, 0, 0), ());
}

// On the real map: a walk through Klagenfurt's west finds the map's places along it, each within the corridor,
// ordered, the time by the route's.
UNIT_TEST(RouteAhead_RealMap)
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
  // Through the Kreuzbergl, a wooded hill with its paths and lookouts.
  TEST_EQUAL(builder.Build(routing::VehicleType::Pedestrian,
                           {mercator::FromLatLon(46.6257, 14.2900), mercator::FromLatLon(46.6370, 14.2900)}, route),
             routing::RouterResultCode::NoError, ());
  auto const & line = route->GetPoly().GetPoints();
  auto const ahead = FindAhead(framework.GetDataSource(), line, {}, {}, StringUtf8Multilang::GetLangIndex("de"));
  LOG(LINFO, ("Along", route->GetTotalDistanceMeters(), "m:", ahead.size(), "points"));
  TEST_GREATER(ahead.size(), 1, ("Some places of the map besides the finish"));
  double previous = -1;
  for (auto const & point : ahead)
  {
    LOG(LINFO, (point.m_kind, point.m_name, point.m_routeMeters, point.m_offsetMeters,
                GetTimeAt(*route, point.m_routeMeters)));
    TEST_GREATER_OR_EQUAL(point.m_routeMeters, previous, ());
    TEST_LESS_OR_EQUAL(point.m_offsetMeters, kCorridorMeters, ());
    previous = point.m_routeMeters;
  }
  TEST_EQUAL(ahead.back().m_kind, AheadKind::Finish, ());
  // The shelter of the Kreuzbergl bus stop is the stop's, not one on the way.
  for (auto const & point : ahead)
    TEST(point.m_kind != AheadKind::Shelter || point.m_name != "Klagenfurt Kreuzbergl", ());
  TEST_ALMOST_EQUAL_ABS(GetTimeAt(*route, route->GetTotalDistanceMeters()), route->GetTotalTimeSec(), 1.0, ());
}
}  // namespace route_ahead_tests
