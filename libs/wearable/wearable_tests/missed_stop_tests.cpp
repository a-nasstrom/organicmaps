#include "testing/testing.hpp"

#include "wearable/wearable_tests/gps_simulator.hpp"

#include "wearable/guidance.hpp"
#include "wearable/missed_stop.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_rebuild.hpp"
#include "wearable/wearable_framework.hpp"

#include "base/file_name_utils.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace missed_stop_tests
{
using namespace routing;
using namespace wearable;
using namespace wearable_tests;

ms::LatLon const kStop(46.62, 14.30);

ms::LatLon At(double east, double north)
{
  double constexpr kMetersInDegree = 111'195;
  return {kStop.m_lat + north / kMetersInDegree,
          kStop.m_lon + east / (kMetersInDegree * std::cos(kStop.m_lat * M_PI / 180))};
}

MissedStop::Position Here(double east, double north, double metersToStop, bool offRoute,
                          ms::LatLon const & stop = kStop)
{
  return {At(east, north), 5 /* accuracy */, stop, metersToStop, offRoute};
}

// Along the way to the stop from the west, then past it `aside` meters to the north, off the route's line to the stop.
// Where to the east of the stop the question comes, none if it does not up to `to`.
std::optional<double> PassBy(MissedStop & missed, double aside, double to)
{
  for (double east = -500; east < -aside; east += 10)
    TEST(!missed.OnPosition(Here(east, 0, -east, false)), (east));
  std::optional<double> asked;
  for (double east = -aside; east <= to; east += 10)
  {
    if (!missed.OnPosition(Here(east, aside, 2 * aside, true)))
      continue;
    TEST(!asked, ("Asked twice", *asked, east));
    asked = east;
  }
  return asked;
}

UNIT_TEST(MissedStop_AskedOncePastTheStop)
{
  for (double const aside : {30, 50, 100})
  {
    MissedStop missed;
    auto const asked = PassBy(missed, aside, 2000);
    TEST(asked, (aside));
    TEST(missed.IsAsked(), ());
    // Not on the way to it yet, and before the user is far.
    TEST_GREATER(*asked, aside, ());
    TEST_LESS(*asked, 60 + 1.5 * aside, (aside));
  }
}

// Left the way 600 m before the stop: also asked, but only by a share of that distance farther.
UNIT_TEST(MissedStop_LeftTheWayFarBefore)
{
  MissedStop missed;
  TEST(!missed.OnPosition(Here(-600, 0, 700, false)), ());
  double asked = 0;
  for (double away = 0; away < 1000 && asked == 0; away += 10)
    if (missed.OnPosition(Here(-600 - away, 0, 700, true)))
      asked = away;
  TEST_ALMOST_EQUAL_ABS(asked, 600 * MissedStop::kAwayShare, 40.0, ());
}

// The trail leads away from the stop for half a kilometer and back to it.
UNIT_TEST(MissedStop_NotOnAWindingTrail)
{
  MissedStop missed;
  double along = 1200;
  for (double east = -60; east > -600; east -= 10, along -= 10)
    TEST(!missed.OnPosition(Here(east, 40, along, false)), (along));
  // A hairpin the matching first cuts, by 90 m, then walked.
  TEST(!missed.OnPosition(Here(-600, 40, along - 90, false)), ());
  for (int i = 0; i < 5; ++i)
    TEST(!missed.OnPosition(Here(-610 - 10 * i, 40, along - 45, false)), (i));
  for (; along > 30; along -= 10)
    TEST(!missed.OnPosition(Here(-along, 0, along, false)), (along));
  TEST(!missed.IsAsked(), ());
}

// Along the route, but against it.
UNIT_TEST(MissedStop_GoneBackAlongTheRoute)
{
  MissedStop missed;
  for (double meters = 300; meters > 60; meters -= 10)
    TEST(!missed.OnPosition(Here(-meters, 0, meters, false)), ());
  double asked = 0;
  for (double meters = 60; meters < 400 && asked == 0; meters += 10)
    if (missed.OnPosition(Here(-meters, 0, meters, false)))
      asked = meters;
  TEST_GREATER(asked, 60 + MissedStop::kLongerMeters, ());
  TEST_LESS(asked, 160, ());
}

UNIT_TEST(MissedStop_NotByAJumpOfTheGps)
{
  MissedStop missed;
  TEST(!missed.OnPosition(Here(-50, 0, 50, false)), ());
  for (int i = 0; i < 5; ++i)
  {
    for (int j = 1; j < MissedStop::kPositions; ++j)
      TEST(!missed.OnPosition(Here(-200, 0, 60, true)), ());
    TEST(!missed.OnPosition(Here(-50, 0, 60, true)), ());
  }
  // The less certain the positions, the farther.
  auto uncertain = Here(-140, 0, 60, true);
  uncertain.m_accuracyMeters = 50;
  for (int i = 0; i < 5; ++i)
    TEST(!missed.OnPosition(uncertain), ());
  // Too uncertain to tell anything, however far.
  uncertain = Here(-2000, 0, 60, true);
  for (double const accuracy : {51, -1})
  {
    uncertain.m_accuracyMeters = accuracy;
    for (int i = 0; i < 5; ++i)
      TEST(!missed.OnPosition(uncertain), ());
  }
}

// A stop which may not be taken out, the finish or the approach's end is never given, or its way is not known.
UNIT_TEST(MissedStop_NotWithoutAStop)
{
  MissedStop missed;
  auto none = Here(0, 0, 100, true);
  none.m_stop.reset();
  auto noWay = Here(0, 0, 100, true);
  noWay.m_metersToStop.reset();
  for (double east = 0; east < 1000; east += 10)
  {
    none.m_latLon = noWay.m_latLon = At(east, 0);
    TEST(!missed.OnPosition(none), ());
    TEST(!missed.OnPosition(noWay), ());
  }
}

// The new route leads back: the question stays, comes no second time, and goes once the user turns to the stop.
UNIT_TEST(MissedStop_KeptOverARebuild)
{
  MissedStop missed;
  auto const asked = PassBy(missed, 50, 300);
  TEST(asked, ());
  // Built anew, on from there: on it, its way growing as the user goes away.
  double east = 300;
  for (; east < 600; east += 10)
  {
    TEST(!missed.OnPosition(Here(east, 50, east + 150, false)), (east));
    TEST(missed.IsAsked(), (east));
  }
  // Goes on away, round by a way ahead: shorter along the route, not nearer.
  for (double along = 750; along > 600; along -= 10, east += 10)
  {
    TEST(!missed.OnPosition(Here(east, 50, along, false)), (along));
    TEST(missed.IsAsked(), (along));
  }
  // Turned to it: gone by itself, and only once.
  double const turned = east;
  std::optional<double> gone;
  for (double along = 600; east > 30; east -= 10, along -= 10)
  {
    TEST(!missed.OnPosition(Here(east, 0, along, false)), (along));
    if (!missed.IsAsked() && !gone)
      gone = turned - east;
    TEST(!gone || !missed.IsAsked(), (along));
  }
  TEST(gone, ());
  TEST_LESS(*gone, 50 + turned * MissedStop::kReturnedShare, ());
}

// Built anew before the question: the nearest the user came is not forgotten.
UNIT_TEST(MissedStop_AskedAfterARebuild)
{
  MissedStop missed;
  TEST(!PassBy(missed, 50, 40), ());
  bool asked = false;
  for (double east = 50; east < 200; east += 10)
    asked |= missed.OnPosition(Here(east, 50, east + 150, false));
  TEST(asked, ());
}

UNIT_TEST(MissedStop_ClosedByTheUser)
{
  MissedStop missed;
  TEST(PassBy(missed, 50, 300), ());
  missed.Close();
  TEST(!missed.IsAsked(), ());
  // Neither farther, nor by a new route, nor past the stop again.
  for (double east = 300; east < 600; east += 10)
    TEST(!missed.OnPosition(Here(east, 50, east + 150, false)), (east));
  TEST(!PassBy(missed, 50, 1000), ());

  // The next stop is asked about.
  auto const next = At(3000, 0);
  TEST(!missed.OnPosition(Here(2900, 0, 100, false, next)), ());
  bool asked = false;
  for (double east = 2900; east > 2700; east -= 10)
    asked |= missed.OnPosition(Here(east, 0, 100, true, next));
  TEST(asked, ());
}

UNIT_TEST(MissedStop_GoneWithTheStop)
{
  // Reached or taken out, the next one is another.
  {
    MissedStop missed;
    TEST(PassBy(missed, 50, 300), ());
    TEST(!missed.OnPosition(Here(300, 0, 500, false, At(800, 0))), ());
    TEST(!missed.IsAsked(), ());
  }
  // The last one.
  {
    MissedStop missed;
    TEST(PassBy(missed, 50, 300), ());
    auto none = Here(300, 0, 0, false);
    none.m_stop.reset();
    TEST(!missed.OnPosition(none), ());
    TEST(!missed.IsAsked(), ());
  }
  // Another route by the user: asked anew even if closed before.
  {
    MissedStop missed;
    TEST(PassBy(missed, 50, 300), ());
    missed.Close();
    missed.Reset();
    TEST(PassBy(missed, 50, 300), ());
  }
}

UNIT_TEST(MissedStop_MutesTheWayBack)
{
  using Notice = RouteFollower::Notice;
  MissedStop missed;
  TEST(!missed.Mutes(Notice::TurnAround), ());
  TEST(!missed.Mutes(Notice::OffRoute), ());
  TEST(PassBy(missed, 50, 300), ());
  TEST(missed.Mutes(Notice::TurnAround), ());
  TEST(missed.Mutes(Notice::OffRoute), ());
  TEST(!missed.Mutes(Notice::Turn), ());
  TEST(!missed.Mutes(Notice::Approaching), ());
  TEST(missed.Mutes(Notice::BackOnRoute), ());
  missed.Close();
  TEST(!missed.Mutes(Notice::TurnAround), ());
  TEST(!missed.Mutes(Notice::BackOnRoute), ());

  // "Off the route" not told, so "back on the route" is not either, the question closed meanwhile; the next ones are.
  missed.Reset();
  TEST(PassBy(missed, 50, 300), ());
  TEST(missed.Mutes(Notice::OffRoute), ());
  missed.Close();
  TEST(missed.Mutes(Notice::BackOnRoute), ());
  TEST(!missed.Mutes(Notice::OffRoute), ());
  TEST(!missed.Mutes(Notice::BackOnRoute), ());
  // Told again after the question, off the route all the while: back on it is told.
  missed.Reset();
  TEST(PassBy(missed, 50, 300), ());
  TEST(missed.Mutes(Notice::OffRoute), ());
  missed.Close();
  TEST(!missed.Mutes(Notice::OffRoute), ());
  TEST(!missed.Mutes(Notice::BackOnRoute), ());
}

struct RealWalk
{
  size_t m_asked = 0;
  // Past the nearest to the stop.
  double m_askedMeters = 0;
  // By itself, before the stop is reached.
  bool m_isGone = false;
  size_t m_rebuilds = 0;
  bool m_reached = false;
};

// Along the line with a noisy GPS, on a route through the stop built anew off it, as the watches do; from `turnBackAt`
// meters after the question by the route of then.
RealWalk Walk(RouteBuilder & builder, m2::PointD const & stop, m2::PointD const & finish,
              std::vector<m2::PointD> const & line, std::optional<double> turnBackAt = {})
{
  auto const build = [&](m2::PointD const & from, std::optional<double> course)
  {
    std::shared_ptr<Route> route;
    TEST_EQUAL(builder.Build(VehicleType::Pedestrian, {from, stop, finish}, route, 30, course),
               RouterResultCode::NoError, ());
    return std::make_unique<Guidance>(route, VehicleType::Pedestrian);
  };
  auto guidance = build(line.front(), {});
  RouteRebuild rebuild;
  MissedStop missed;
  RealWalk walk;
  GpsSimulation simulation;
  simulation.m_noiseMeters = 5;
  double constexpr kSpeed = 1.3;
  auto fixes = Simulate(line, kSpeed, simulation);
  double nearest = 1e9;
  double nearestAt = 0;
  double askedAt = 0;
  double meters = 0;
  double time = 0;
  for (size_t i = 0; i < fixes.size() && !walk.m_reached; ++i)
  {
    double const passed = i == 0 ? 0 : fixes[i].m_timestamp - fixes[i - 1].m_timestamp;
    time += passed;
    meters += passed * kSpeed;
    auto fix = fixes[i];
    fix.m_timestamp = fixes.front().m_timestamp + time;
    auto const point = mercator::FromLatLon(fix.m_latitude, fix.m_longitude);
    if (double const distance = mercator::DistanceOnEarth(point, stop); distance < nearest)
    {
      nearest = distance;
      nearestAt = meters;
    }
    auto const state = guidance->Update(fix);
    walk.m_reached = state.m_stopReached;
    std::optional<ms::LatLon> next;
    if (!walk.m_reached)
      next = mercator::ToLatLon(stop);
    if (missed.OnPosition(
            {mercator::ToLatLon(point), fix.m_horizontalAccuracy, next, state.m_metersToStop, state.m_offRoute}))
    {
      ++walk.m_asked;
      askedAt = meters;
      walk.m_askedMeters = meters - nearestAt;
    }
    walk.m_isGone |= walk.m_asked > 0 && !walk.m_reached && !missed.IsAsked();
    if (!walk.m_reached &&
        rebuild.OnPosition(time, mercator::ToLatLon(point), state.m_rebuilds) == RouteRebuild::Action::Build)
    {
      guidance = build(point, guidance->GetOffRouteCourse());
      rebuild.OnBuilt(time, true);
      ++walk.m_rebuilds;
    }
    if (turnBackAt && missed.IsAsked() && meters > askedAt + *turnBackAt)
    {
      turnBackAt.reset();
      guidance = build(point, {});
      fixes = Simulate(guidance->GetRoute(), simulation);
      i = 0;
    }
  }
  return walk;
}

// On the map of Carinthia given by OMIM_ROUTE_MAP: of the walks the numbers are chosen by.
UNIT_TEST(MissedStop_RealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});
  auto const line = [&](std::vector<m2::PointD> const & points)
  {
    std::shared_ptr<Route> route;
    TEST_EQUAL(builder.Build(VehicleType::Pedestrian, points, route), RouterResultCode::NoError, ());
    auto const & poly = route->GetPoly().GetPoints();
    return std::vector<m2::PointD>(poly.begin(), poly.end());
  };

  // Trails which lead half a kilometer away from the stop, having come nearer, and then to it.
  for (auto const & [start, stop, finish] :
       {std::array{mercator::FromLatLon(46.60440, 14.14409), mercator::FromLatLon(46.61803, 14.15450),
                   mercator::FromLatLon(46.59971, 14.12051)},
        std::array{mercator::FromLatLon(46.65219, 14.30279), mercator::FromLatLon(46.64984, 14.28298),
                   mercator::FromLatLon(46.61830, 14.25606)}})
  {
    auto const walk = Walk(builder, stop, finish, line({start, stop, finish}));
    TEST(walk.m_reached, ());
    TEST_EQUAL(walk.m_asked, 0, ());
  }

  // Past a stop 57 m aside and on, over rebuilds; 100 m after the question turned back to it.
  auto const start = mercator::FromLatLon(46.61723, 14.16274);
  auto const stop = mercator::FromLatLon(46.61379, 14.16375);
  auto const finish = mercator::FromLatLon(46.60513, 14.14006);
  auto const walk = Walk(builder, stop, finish, line({start, finish}), 100);
  TEST_GREATER(walk.m_rebuilds, 1, ());
  TEST_EQUAL(walk.m_asked, 1, ());
  TEST_LESS(walk.m_askedMeters, 250, ());
  TEST(walk.m_reached, ());
  TEST(walk.m_isGone, ());
}
}  // namespace missed_stop_tests
