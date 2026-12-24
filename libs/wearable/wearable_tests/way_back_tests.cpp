#include "testing/testing.hpp"

#include "wearable/wearable_tests/gps_simulator.hpp"

#include "wearable/guidance.hpp"
#include "wearable/personal_pace.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/way_back.hpp"
#include "wearable/wearable_framework.hpp"
#include "wearable/workout_session.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "platform/platform.hpp"

#include "base/file_name_utils.hpp"
#include "base/logging.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace way_back_tests
{
using namespace wearable;
using routing::RouterResultCode;
using routing::VehicleType;
using Notice = RouteFollower::Notice;

double constexpr kMono = 5000;
int64_t constexpr kWall = 1'766'000'000'000;
m2::PointD const kBase = mercator::FromLatLon(46.62, 14.30);

m2::PointD At(double east, double north)
{
  double const perMeter = mercator::MetersToMercator(1) / std::cos(46.62 * M_PI / 180);
  return kBase + m2::PointD(east * perMeter, north * perMeter);
}

ms::LatLon LatLonAt(double east, double north)
{
  return mercator::ToLatLon(At(east, north));
}

std::vector<m2::PointD> ToPoints(std::vector<ms::LatLon> const & line)
{
  std::vector<m2::PointD> points;
  for (auto const & latLon : line)
    points.push_back(mercator::FromLatLon(latLon));
  return points;
}

double Length(std::vector<m2::PointD> const & line)
{
  double length = 0;
  for (size_t i = 1; i < line.size(); ++i)
    length += mercator::DistanceOnEarth(line[i - 1], line[i]);
  return length;
}

double DistanceTo(std::vector<m2::PointD> const & line, m2::PointD const & point)
{
  double nearest = std::numeric_limits<double>::max();
  for (size_t i = 1; i < line.size(); ++i)
  {
    nearest =
        std::min(nearest, mercator::DistanceOnEarth(
                              point, m2::ParametrizedSegment<m2::PointD>(line[i - 1], line[i]).ClosestPointTo(point)));
  }
  return nearest;
}

// An outing on foot, a position each second with an error wandering within 2 m.
class Outing
{
public:
  explicit Outing(m2::PointD const & start = At(0, 0), VehicleType vehicle = VehicleType::Pedestrian) : m_place(start)
  {
    WorkoutSession::Config config;
    config.m_kind = workout_session::GetKind(vehicle);
    config.m_vehicle = vehicle;
    config.m_autoPause = true;
    config.m_isFree = true;
    config.m_distanceFilterMeters = 5;
    m_session = std::make_unique<WorkoutSession>(config, "", kMono, kWall);
    Fix();
  }

  Outing & Go(m2::PointD const & to, double speed = 1.4)
  {
    m2::PointD const from = m_place;
    double const seconds = mercator::DistanceOnEarth(from, to) / speed;
    for (double t = 1; t < seconds; ++t)
    {
      ++m_seconds;
      m_place = from + (to - from) * (t / seconds);
      Fix(speed);
    }
    ++m_seconds;
    m_place = to;
    Fix(speed);
    return *this;
  }
  Outing & GoAlong(std::vector<m2::PointD> const & line)
  {
    for (auto const & point : line)
      Go(point);
    return *this;
  }
  // No position until there.
  Outing & Lose(m2::PointD const & to, double seconds)
  {
    for (double t = 1; t < seconds; ++t)
      m_session->Tick(kMono + m_seconds + t, kWall + std::llround((m_seconds + t) * 1000));
    m_seconds += seconds;
    m_place = to;
    Fix();
    return *this;
  }
  Outing & Stand(double seconds)
  {
    for (double t = 0; t < seconds; ++t)
    {
      ++m_seconds;
      Fix();
    }
    return *this;
  }
  Outing & SetPaused(bool paused)
  {
    m_session->SetPaused(kMono + m_seconds, paused);
    return *this;
  }
  // The motion coprocessor says moving: the way across a gap of the GPS is counted, straight.
  Outing & SetMoving()
  {
    m_session->OnMotion(kMono + m_seconds, false /* isStill */);
    return *this;
  }
  // The GPS tells this much east and north of the place from the next position on.
  Outing & Shift(double east, double north)
  {
    m_shift = At(east, north) - At(0, 0);
    return *this;
  }
  Outing & Mark()
  {
    TEST(m_session->DropMark(kMono + m_seconds, mercator::ToLatLon(m_place)), ());
    return *this;
  }

  bool Arrive(std::optional<int> backMark) { return m_session->OnArrival(kMono + m_seconds, backMark); }

  WorkoutSession const & Get() const { return *m_session; }
  m2::PointD const & GetPlace() const { return m_place; }

private:
  void Fix(double speed = 0)
  {
    double const perMeter = mercator::MetersToMercator(1) / std::cos(46.62 * M_PI / 180);
    auto const latLon = mercator::ToLatLon(
        m_place + m_shift +
        m2::PointD(2 * std::sin(m_seconds * 0.1) * perMeter, 2 * std::cos(m_seconds * 0.07) * perMeter));
    activity_journal::Fix fix;
    fix.m_lat = latLon.m_lat;
    fix.m_lon = latLon.m_lon;
    fix.m_horizontalAccuracy = 5;
    fix.m_speed = speed;
    fix.m_speedAccuracy = 0.3;
    m_session->OnFix(kMono + m_seconds, fix);
    m_session->Tick(kMono + m_seconds, kWall + std::llround(m_seconds * 1000));
  }

  std::unique_ptr<WorkoutSession> m_session;
  m2::PointD m_place;
  m2::PointD m_shift = {0, 0};
  double m_seconds = 0;
};

struct Built
{
  std::shared_ptr<routing::Route> m_route;
  std::vector<RouteBreak> m_breaks;
};

// Without a map: the breaks are straight.
Built Build(WayBack const & back, m2::PointD const & user, VehicleType vehicle = VehicleType::Pedestrian)
{
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  Built built;
  TEST_EQUAL(builder.BuildWayBack(vehicle, user, ToPoints(back.m_line), back.m_breaks, built.m_route, built.m_breaks),
             RouterResultCode::NoError, ());
  return built;
}

struct Told
{
  size_t m_offRoute = 0;
  size_t m_backOnRoute = 0;
  size_t m_turnAround = 0;
  size_t m_offRoutePositions = 0;
  size_t m_offRouteShown = 0;
  size_t m_rebuilds = 0;
  size_t m_inBreak = 0;
  bool m_finished = false;
  // Of the way walked, when it finished.
  double m_finishedAtShare = 0;
};

Told Walk(Built const & built, std::vector<m2::PointD> const & way, double noise = 5,
          VehicleType vehicle = VehicleType::Pedestrian)
{
  Guidance guidance(built.m_route, vehicle);
  guidance.SetBreaks(built.m_breaks);
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 5;
  simulation.m_noiseMeters = noise;
  auto const fixes = wearable_tests::Simulate(way, vehicle == VehicleType::Bicycle ? 5 : 1.4, simulation);
  Told told;
  for (size_t i = 0; i < fixes.size() && !told.m_finished; ++i)
  {
    auto const state = guidance.Update(fixes[i]);
    TEST(!state.m_onApproach && !state.m_routeStarted, ());
    told.m_offRoute += state.m_notice == Notice::OffRoute ? 1 : 0;
    told.m_backOnRoute += state.m_notice == Notice::BackOnRoute ? 1 : 0;
    told.m_turnAround += state.m_notice == Notice::TurnAround ? 1 : 0;
    told.m_offRoutePositions += state.m_offRoute ? 1 : 0;
    told.m_offRouteShown += state.m_isOffRouteShown ? 1 : 0;
    TEST(!state.m_isOffRouteShown || !state.m_isInBreak, (i));
    TEST(!state.m_metersToRouteShown || !state.m_isInBreak, (i));
    TEST(!state.m_isOffRouteShown || state.m_metersToRouteShown == state.m_rejoinDistanceMeters, (i));
    told.m_rebuilds += state.m_rebuilds ? 1 : 0;
    told.m_inBreak += state.m_isInBreak ? 1 : 0;
    told.m_finished = state.m_finished;
    told.m_finishedAtShare = static_cast<double>(i + 1) / fixes.size();
  }
  return told;
}

// The route walked to its end: nothing told off it, the end not before the end.
void TestWalkedToItsEnd(WayBack const & back, m2::PointD const & user, std::string const & name)
{
  auto const built = Build(back, user);
  auto const told = Walk(built, built.m_route->GetPoly().GetPoints());
  TEST_EQUAL(told.m_offRoute, 0, (name));
  TEST_EQUAL(told.m_backOnRoute, 0, (name));
  TEST_EQUAL(told.m_turnAround, 0, (name));
  TEST_EQUAL(told.m_offRoutePositions, 0, (name));
  TEST(told.m_finished, (name));
  TEST_GREATER(told.m_finishedAtShare, 0.9, (name));
}

WayBack Back(Outing const & outing, int mark = 0)
{
  auto back = GetWayBack(outing.Get(), {mark, BackMode::Track});
  TEST(back, ());
  return *back;
}

bool IsAt(ms::LatLon const & point, m2::PointD const & place, double meters = 8)
{
  return ms::DistanceOnEarth(point, mercator::ToLatLon(place)) <= meters;
}

UNIT_TEST(WayBack_PlainLine)
{
  std::vector<m2::PointD> const way = {At(0, 0), At(0, 600), At(500, 600), At(500, 900)};
  Outing outing;
  outing.GoAlong(way);
  auto const back = Back(outing);
  TEST(back.m_breaks.empty(), (back.m_breaks));
  TEST(IsAt(back.m_line.front(), At(500, 900)), ());
  TEST(IsAt(back.m_line.back(), At(0, 0)), ());
  TEST(IsAt(back.m_target, At(0, 0)), ());
  // Some points at the bends rather than 280 positions, and still the way walked.
  TEST_LESS(back.m_line.size(), 15, ());
  TEST_GREATER(outing.Get().GetTrack().size(), 250, ());
  auto const line = ToPoints(back.m_line);
  TEST_ALMOST_EQUAL_ABS(Length(line), 1400.0, 20.0, ());
  for (auto const & p : outing.Get().GetTrack())
    TEST_LESS(DistanceTo(line, mercator::FromLatLon(p.m_lat, p.m_lon)), kWayBackToleranceMeters + 0.1, ());
  TestWalkedToItsEnd(back, outing.GetPlace(), "plain");

  // The shortest: the target alone, for the router.
  auto const shortest = GetWayBack(outing.Get(), {0, BackMode::Shortest});
  TEST(shortest && shortest->m_line.empty(), ());
  TEST(IsAt(shortest->m_target, At(0, 0)), ());
}

// Entered at the current end however near the walked track passes on its way: a loop is kept as walked, a stretch
// walked there and back is not walked again.
UNIT_TEST(WayBack_LoopAndThereAndBack)
{
  Outing loop;
  loop.GoAlong({At(0, 400), At(600, 400), At(600, 1000), At(0, 1000), At(0, 420)});
  auto back = Back(loop);
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), 2780.0, 40.0, ());
  TestWalkedToItsEnd(back, loop.GetPlace(), "loop");

  // To a hut 500 m off the way and back, then on.
  Outing spur;
  spur.GoAlong({At(0, 600), At(500, 600), At(0, 600), At(0, 1100)});
  back = Back(spur);
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), 1100.0, 40.0, ());
  TestWalkedToItsEnd(back, spur.GetPlace(), "spur");

  // On the way home already.
  Outing thereAndBack;
  thereAndBack.GoAlong({At(0, 900), At(0, 300)});
  back = Back(thereAndBack);
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), 300.0, 20.0, ());
  TestWalkedToItsEnd(back, thereAndBack.GetPlace(), "there and back");
}

// On the way home already Back leads on home, not out again to where the user turned: once, after more turns, and
// from 40 m after the turn.
UNIT_TEST(WayBack_Again)
{
  struct Case
  {
    std::vector<double> m_norths;
    double m_meters;
  };
  for (auto const & c : std::vector<Case>{{{900, 300}, 300}, {{900, 300, 700, 200}, 200}, {{900, 860}, 860}})
  {
    Outing outing;
    for (double const north : c.m_norths)
      outing.Go(At(0, north));
    auto const back = Back(outing);
    TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), c.m_meters, 20.0, (c.m_norths));
    TEST(IsAt(back.m_line.back(), At(0, 0)), (c.m_norths));
    TestWalkedToItsEnd(back, outing.GetPlace(), "again");
  }

  // Around by another way, then home along the way out: the round is left out.
  Outing lollipop;
  lollipop.GoAlong({At(0, 400), At(600, 400), At(600, 1000), At(0, 1000), At(0, 200)});
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(Back(lollipop).m_line)), 200.0, 20.0, ());
}

// The GPS jumped and came back, on the way out or home, near the press or not: home by the same 1.1 km, never out again
// to the turn at 1.7 km nor to where it jumped.
UNIT_TEST(WayBack_Jumps)
{
  for (bool const isOnTheWayOut : {false, true})
  {
    for (auto const & [east, north] :
         std::vector<std::pair<double, double>>{{60, 0}, {300, 600}, {1500, 0}, {0, 180}, {0, -180}})
    {
      for (double const jumped : {7, 40, 120})
      {
        // From the end of the jump to the press.
        for (double const after : {5, 20, 60})
        {
          m2::PointD const lower = At(0, 1100 + after), upper = At(0, 1100 + after + jumped);
          Outing outing;
          if (isOnTheWayOut)
            outing.Go(lower).Shift(east, north).Go(upper).Shift(0, 0).Go(At(0, 1700));
          else
            outing.Go(At(0, 1700)).Go(upper).Shift(east, north).Go(lower).Shift(0, 0);
          outing.Go(At(0, 1100));
          auto const back = Back(outing);
          TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), 1100.0, 20.0,
                                (isOnTheWayOut, east, north, jumped, after));
          TEST(back.m_breaks.empty(), (isOnTheWayOut, east, north, jumped, after));
        }
      }
    }
  }

  // Not back: 20 m walked since, from the place shown.
  for (double const north : {180, -180})
  {
    Outing outing;
    outing.GoAlong({At(0, 1700), At(0, 1120)}).Shift(0, north).Go(At(0, 1100));
    TEST_ALMOST_EQUAL_ABS(Length(ToPoints(Back(outing).m_line)), 1100.0 + north, 50.0, (north));
  }
}

// Two jumps in turn, to one side or to both, after a stand or with one there, and Back from a second after the return
// on, before the next positions confirm it.
UNIT_TEST(WayBack_JumpsInTurn)
{
  double constexpr kSpeed = 1.4;
  double constexpr kPress = 400;
  for (double const second : {60, -60})
  {
    for (double const jumped : {4, 20})
    {
      for (double const between : {3, 20})
      {
        for (auto const & [standBefore, standThere] :
             std::vector<std::pair<double, double>>{{0, 0}, {15, 0}, {0, 15}, {15, 15}})
        {
          for (double const after : {1, 4, 7, 50})
          {
            double north = kPress + (2 * jumped + between + after) * kSpeed;
            Outing outing;
            outing.Go(At(0, 900), 3).Go(At(0, north)).Stand(standBefore);
            outing.Shift(60, 0).Go(At(0, north -= jumped * kSpeed)).Stand(standThere);
            outing.Shift(0, 0).Go(At(0, north -= between * kSpeed)).Stand(standBefore);
            outing.Shift(second, 0).Go(At(0, north -= jumped * kSpeed)).Stand(standThere);
            outing.Shift(0, 0).Go(At(0, kPress));
            auto const back = Back(outing);
            TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), kPress, 20.0,
                                  (second, jumped, between, standBefore, standThere, after));
            TEST(back.m_breaks.empty(), (second, jumped, between, standBefore, standThere, after));
          }
        }
      }
    }
  }
}

// A loop that begins with a long step, a few positions lost, and ends with a jump the other way, not back from there:
// no way there and back.
UNIT_TEST(WayBack_LoopBeforeAJump)
{
  Outing outing;
  outing.Go(At(0, 400)).Lose(At(50, 400), 25).GoAlong({At(600, 400), At(600, 1000), At(60, 1000), At(60, 430)});
  outing.Shift(-60, 0).Go(At(60, 440));
  auto const line = ToPoints(Back(outing).m_line);
  TEST_GREATER(Length(line), 2600, ());
  TEST_LESS(DistanceTo(line, At(600, 700)), 10, ());
}

// As recorded on a watch (run report watchos-recheck-2, 9): positions without a speed, two jumps 60 m east on the way
// home, the second one after a stop, so that it ends an auto-pause. Back at each position on the line leads straight
// home.
UNIT_TEST(WayBack_JumpsRecorded)
{
  WorkoutSession::Config config;
  config.m_autoPause = true;
  config.m_isFree = true;
  config.m_distanceFilterMeters = 5;
  WorkoutSession session(config, "", kMono, kWall);
  double seconds = 0;
  auto const go = [&](double east, double from, double to, double interval, bool isBackHome)
  {
    double const step = from < to ? 6 : -6;
    for (double north = from; (to - north) * step >= 0; north += step)
    {
      auto const latLon = LatLonAt(east, north);
      activity_journal::Fix fix;
      fix.m_lat = latLon.m_lat;
      fix.m_lon = latLon.m_lon;
      fix.m_horizontalAccuracy = 5;
      session.OnFix(kMono + seconds, fix);
      if (isBackHome)
      {
        auto const back = GetWayBack(session, {0, BackMode::Track});
        TEST(back, ());
        TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back->m_line)), north, 1.0, (seconds));
        TEST(back->m_breaks.empty(), (seconds));
      }
      seconds += interval;
    }
  };
  go(0, 0, 330, 2, false);
  go(0, 324, 216, 2, false);
  go(60, 210, 192, 2, false);
  go(0, 186, 132, 4, true);
  seconds += 8;
  go(0, 150, 132, 3, false);
  go(60, 126, 114, 3, false);
  go(0, 110, 86, 3, true);
}

// A gap of the GPS over 60 m where the way out is known is no way out again either; where it is not known, the way back
// has a break.
UNIT_TEST(WayBack_GapsThereAndBack)
{
  Outing home;
  home.GoAlong({At(0, 1700), At(0, 1300)}).Lose(At(0, 1120), 130).Go(At(0, 1100));
  auto back = Back(home);
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), 1100.0, 20.0, ());
  TEST(back.m_breaks.empty(), ());

  Outing out;
  out.Go(At(0, 900)).Lose(At(0, 1300), 290).GoAlong({At(0, 1700), At(0, 1100)});
  back = Back(out);
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), 1100.0, 20.0, ());
  TEST_EQUAL(back.m_breaks, (std::vector<size_t>{1}), ());
  TestWalkedToItsEnd(back, out.GetPlace(), "gap on the way out");
}

// Walked once, a round is kept whole, also with a jump or a gap on it and where it crosses itself.
UNIT_TEST(WayBack_LoopsAreKept)
{
  std::vector<m2::PointD> const loop = {At(0, 400), At(600, 400), At(600, 1000), At(0, 1000), At(0, 420)};
  // Crosses itself at 400 m east, 400 m north.
  std::vector<m2::PointD> const eight = {At(0, 400), At(800, 400), At(800, 800), At(400, 800),
                                         At(400, 0), At(800, 0),   At(800, 300)};
  for (auto const & way : {loop, eight})
  {
    double const meters = mercator::DistanceOnEarth(At(0, 0), way.front()) + Length(way);
    for (int const what : {0, 1, 2, 3})
    {
      Outing outing;
      outing.GoAlong({way.begin(), way.begin() + 3});
      m2::PointD const from = outing.GetPlace(), to = way[3];
      auto const between = [&](double share) { return from + (to - from) * share; };
      outing.Go(between(0.3));
      if (what == 1)
        outing.Shift(60, 0).Go(between(0.5)).Shift(0, 0);
      else if (what == 2)
        outing.Shift(0, 180).Go(between(0.5)).Shift(0, 0);
      else if (what == 3)
        outing.Lose(between(0.6), 150);
      outing.GoAlong({way.begin() + 3, way.end()});
      auto const back = Back(outing);
      TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), meters, 50.0, (what, way.size()));
      TEST_EQUAL(back.m_breaks.size(), what == 0 ? 0 : 1, (what, way.size()));
      TestWalkedToItsEnd(back, outing.GetPlace(), "loop " + std::to_string(what));
    }
  }
}

// A round back to the start, then out another way: home by that way, finished at the start's first pass.
UNIT_TEST(WayBack_PastTheStart)
{
  Outing outing;
  outing.GoAlong({At(0, 1250), At(1250, 1250), At(1250, 0), At(0, 0), At(-2500, 0)});
  auto const back = Back(outing);
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), 2500.0, 40.0, ());
  TEST(IsAt(back.m_line.back(), At(0, 0)), ());
  TestWalkedToItsEnd(back, outing.GetPlace(), "past the start");
}

// Home past the last mark: to it by the shortest part of the track, not out to the turn first.
UNIT_TEST(WayBack_PastTheMark)
{
  Outing outing;
  outing.Go(At(0, 600)).Mark().GoAlong({At(0, 900), At(0, 200)});
  auto const back = Back(outing, 1);
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), 400.0, 20.0, ());
  TEST(IsAt(back.m_line.back(), At(0, 600), 1), ());
  TestWalkedToItsEnd(back, outing.GetPlace(), "past the mark");
}

// The legs of a path's hairpins are near each other and walked against each other, yet each once: none is left out, the
// line does not go straight down the slope.
UNIT_TEST(WayBack_Hairpins)
{
  Outing outing;
  std::vector<m2::PointD> way = {At(0, 200)};
  for (int leg = 0; leg < 6; ++leg)
  {
    way.push_back(At(leg % 2 == 0 ? 80 : 0, 200 + 15 * leg));
    way.push_back(way.back() + (At(0, 15) - At(0, 0)));
  }
  way.push_back(way.back() + (At(0, 200) - At(0, 0)));
  outing.GoAlong(way);
  auto const back = Back(outing);
  way.insert(way.begin(), At(0, 0));
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), Length(way), 30.0, ());
}

// The start 3 km away and the middle of the track near the user: still from the track's end.
UNIT_TEST(WayBack_EnteredAtItsEnd)
{
  Outing outing;
  outing.GoAlong({At(3000, 0), At(3000, 500), At(2900, 500), At(2900, 60)});
  // Off by 100 m from the track's end, and 40 m from its middle.
  auto const back = Back(outing);
  auto const built = Build(back, At(2850, -40));
  TEST_EQUAL(built.m_breaks.size(), 1, ());
  TEST_EQUAL(built.m_breaks[0].m_fromMeters, 0, ());
  TEST_ALMOST_EQUAL_ABS(built.m_breaks[0].m_toMeters, 111.8, 8.0, ());
  TEST_ALMOST_EQUAL_ABS(built.m_route->GetTotalDistanceMeters(), 112.0 + 4040.0, 60.0, ());
}

// Where the way is not known the line breaks: a gap of the GPS, counted or not, a vehicle, a pause by hand while
// moving.
UNIT_TEST(WayBack_Breaks)
{
  struct Case
  {
    std::string m_name;
    std::function<void(Outing &)> m_across;
    // Of the break.
    double m_meters;
  };
  std::vector<Case> const cases = {
      {"gps gap", [](Outing & o) { o.Lose(At(300, 800), 60); }, 424},
      {"counted gps gap", [](Outing & o) { o.SetMoving().Lose(At(300, 800), 300); }, 424},
      {"vehicle", [](Outing & o) { o.Go(At(3000, 500), 15); }, 3000},
      {"pause by hand", [](Outing & o) { o.SetPaused(true).Go(At(400, 500)).SetPaused(false); }, 400},
  };
  for (auto const & c : cases)
  {
    Outing outing;
    outing.Go(At(0, 500));
    c.m_across(outing);
    m2::PointD const after = outing.GetPlace();
    outing.Go(after + (At(0, 500) - At(0, 0)));
    auto const & track = outing.Get().GetTrack();
    auto const stretches = std::count_if(track.begin(), track.end(), [](auto const & p) { return p.m_startsStretch; });
    TEST_EQUAL(stretches, c.m_name == "counted gps gap" ? 1 : 2, (c.m_name));
    auto const back = Back(outing);
    TEST_EQUAL(back.m_breaks.size(), 1, (c.m_name));
    size_t const at = back.m_breaks[0];
    TEST(at > 0 && at < back.m_line.size(), (c.m_name, at));
    TEST_ALMOST_EQUAL_ABS(ms::DistanceOnEarth(back.m_line[at - 1], back.m_line[at]), c.m_meters, 60.0, (c.m_name));

    auto const built = Build(back, outing.GetPlace());
    TEST_EQUAL(built.m_breaks.size(), 1, (c.m_name));
    TEST_ALMOST_EQUAL_ABS(built.m_breaks[0].m_fromMeters, 500.0, 60.0, (c.m_name));
    TEST_ALMOST_EQUAL_ABS(built.m_breaks[0].m_toMeters - built.m_breaks[0].m_fromMeters, c.m_meters, 60.0, (c.m_name));
    TestWalkedToItsEnd(back, outing.GetPlace(), c.m_name);
  }
}

// Killed on the way back: the rest of it with the breaks still ahead, the way over each to be found again.
UNIT_TEST(WayBack_Resumed)
{
  // The route kept: a break found by the roads from 300 to 700 m, another from 1000 m to the end.
  std::vector<ms::LatLon> line;
  for (double const north : {0, 150, 300, 400, 550, 700, 850, 1000, 1100, 1200})
    line.push_back(mercator::ToLatLon(At(0, north)));
  auto const meters = [&](size_t i) { return ms::DistanceOnEarth(line.front(), line[i]); };
  std::vector<RouteBreak> const breaks = {{meters(2), meters(5)}, {meters(7), meters(9)}};
  auto const resume = [&](double passed)
  { return GetResumeWayBack(line, breaks, passed, mercator::ToLatLon(At(0, passed))); };

  auto back = resume(100);
  TEST(IsAt(back.m_line.front(), At(0, 100), 1), ());
  TEST_EQUAL(std::vector(back.m_line.begin() + 1, back.m_line.end()),
             (std::vector<ms::LatLon>{line[1], line[2], line[5], line[6], line[7], line[9]}), ());
  TEST_EQUAL(back.m_breaks, (std::vector<size_t>{3, 6}), ());
  TEST_EQUAL(back.m_target, line.back(), ());

  // In the first break: from the user to its end, wherever the old way over it went.
  back = resume(450);
  TEST_EQUAL(back.m_line, (std::vector<ms::LatLon>{line[5], line[6], line[7], line[9]}), ());
  TEST_EQUAL(back.m_breaks, (std::vector<size_t>{3}), ());
  auto built = Build(back, At(0, 450));
  TEST_EQUAL(built.m_breaks.size(), 2, ());
  TEST_EQUAL(built.m_breaks[0].m_fromMeters, 0, ());
  TEST_ALMOST_EQUAL_ABS(built.m_breaks[0].m_toMeters, 250.0, 1.0, ());
  // 200 m beside the old way over it.
  back = GetResumeWayBack(line, breaks, 450, mercator::ToLatLon(At(200, 500)));
  built = Build(back, At(200, 500));
  TEST_EQUAL(built.m_breaks.size(), 2, ());
  TEST_ALMOST_EQUAL_ABS(built.m_breaks[0].m_toMeters, 282.8, 2.0, ());
  TEST_ALMOST_EQUAL_ABS(built.m_route->GetTotalDistanceMeters(), 282.8 + 500, 3.0, ());

  // Past it; in the last one; without any.
  back = resume(800);
  TEST_EQUAL(back.m_breaks, (std::vector<size_t>{3}), ());
  back = resume(1050);
  TEST_EQUAL(back.m_line, (std::vector<ms::LatLon>{line[9]}), ());
  TEST(back.m_breaks.empty(), ());
  built = Build(back, At(0, 1050));
  TEST_EQUAL(built.m_breaks.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(built.m_route->GetTotalDistanceMeters(), 150.0, 2.0, ());
  // Near its end no way over it is left to find.
  built = Build(back, At(0, 1170));
  TEST(built.m_breaks.empty(), ());
  TEST_ALMOST_EQUAL_ABS(built.m_route->GetTotalDistanceMeters(), 30.0, 1.0, ());
  back = GetResumeWayBack(line, {}, 100, mercator::ToLatLon(At(0, 100)));
  TEST(back.m_breaks.empty(), ());
  TEST_EQUAL(back.m_line, GetResumeLine(line, 100, mercator::ToLatLon(At(0, 100))), ());
}

// Killed twice on a way back of 2 km: each time the rest of the line is followed anew, and the way done goes on from
// what it was, not from zero. Another line afterwards begins at zero.
UNIT_TEST(WayBack_ProgressAfterAKill)
{
  auto const path = GetPlatform().TmpPathForFile("way_back_progress.journal");
  auto session = std::make_unique<WorkoutSession>(WorkoutSession::Config{}, path, kMono, kWall);
  std::vector<ms::LatLon> line = {LatLonAt(0, 2000), LatLonAt(0, 1000), LatLonAt(0, 0)};
  std::vector<RouteBreak> breaks;
  double mono = kMono;
  int64_t wall = kWall;
  // As the watches: followed from `from` on, the progress of the new line zero, then told along it to `to`; the
  // completions first and last.
  auto const follow = [&](double from, double to)
  {
    auto const built = Build({LatLonAt(0, 0), line, {}}, At(0, from));
    Guidance guidance(built.m_route, VehicleType::Pedestrian);
    session->OnProgress(mono, 0);
    std::vector<double> told;
    wearable_tests::GpsSimulation simulation;
    simulation.m_stepMeters = 5;
    for (auto const & fix : wearable_tests::Simulate({At(0, from), At(0, to)}, 1.4, simulation))
    {
      guidance.SetDoneMeters(RestRatio::GetOuting(*session, ++mono).m_doneMeters);
      auto const state = guidance.Update(fix);
      session->OnProgress(mono, built.m_route->GetTotalDistanceMeters() - state.m_distanceToEndMeters);
      told.push_back(state.m_completion);
    }
    return std::make_pair(told.front(), told.back());
  };
  auto const kill = [&](double at)
  {
    session.reset();
    session = WorkoutSession::Recover(path, mono += 60, wall += 3'600'000);
    TEST(session, ());
    line = GetResumeWayBack(line, breaks, session->GetPassedMeters().value_or(0), LatLonAt(0, at)).m_line;
  };

  auto [first, last] = follow(2000, 1100);
  TEST_LESS(first, 0.02, ());
  TEST_ALMOST_EQUAL_ABS(last, 0.45, 0.02, ());
  kill(1100);
  std::tie(first, last) = follow(1100, 500);
  TEST_ALMOST_EQUAL_ABS(first, 0.45, 0.02, ());
  TEST_ALMOST_EQUAL_ABS(last, 0.75, 0.02, ());
  // Relaunched twice before the route is there again.
  kill(500);
  session.reset();
  session = WorkoutSession::Recover(path, mono += 60, wall += 60'000);
  std::tie(first, last) = follow(500, 200);
  TEST_ALMOST_EQUAL_ABS(first, 0.75, 0.02, ());
  TEST_ALMOST_EQUAL_ABS(last, 0.9, 0.02, ());

  line = {LatLonAt(0, 200), LatLonAt(0, 0)};
  std::tie(first, last) = follow(200, 100);
  TEST_LESS(first, 0.1, ());
  TEST_ALMOST_EQUAL_ABS(last, 0.5, 0.1, ());
  TEST_EQUAL(session->GetDoneBeforeMeters(), 0, ());
  session.reset();
  std::filesystem::remove(path);
}

// Back at a mark the outing goes on, without the route: its way counts on, and from there Back leads to the start,
// where it ends.
UNIT_TEST(WayBack_ArrivedAtAMark)
{
  for (auto const vehicle : {VehicleType::Pedestrian, VehicleType::Bicycle})
  {
    double const speed = vehicle == VehicleType::Bicycle ? 5 : 1.4;
    Outing outing(At(0, 0), vehicle);
    outing.Go(At(0, 600), speed).Mark().Go(At(0, 1200), speed);
    auto const arrive = [&](int mark)
    {
      auto const built = Build(Back(outing, mark), outing.GetPlace(), vehicle);
      auto const way = built.m_route->GetPoly().GetPoints();
      TEST(Walk(built, way, 5, vehicle).m_finished, (vehicle, mark));
      for (auto const & point : way)
        outing.Go(point, speed);
      return outing.Arrive(mark);
    };

    TEST(!arrive(1), (vehicle));
    TEST_EQUAL(outing.Get().GetState(), WorkoutSession::State::Running, (vehicle));
    double const meters = outing.Get().GetSummary().m_meters;
    outing.Go(At(300, 600), speed);
    TEST_ALMOST_EQUAL_ABS(outing.Get().GetSummary().m_meters, meters + 300, 20.0, (vehicle));
    outing.Go(At(0, 600), speed);
    TEST_EQUAL(GetBackChoices(outing.Get(), BackSetting::Track), (std::vector<BackChoice>{{0, BackMode::Track}}), ());
    TEST(arrive(0), (vehicle));

    // A place, a trail or a track, not a way back.
    TEST(outing.Arrive({}), (vehicle));
  }
}

// Killed after a way back to a mark ended: the outing is no navigation without its route, but a recording; until the
// next route.
UNIT_TEST(WayBack_KilledAfterAMark)
{
  auto const path = GetPlatform().TmpPathForFile("way_back_arrived.journal");
  auto session = std::make_unique<WorkoutSession>(WorkoutSession::Config{}, path, kMono, kWall);
  double mono = kMono;
  auto const kill = [&]
  {
    session.reset();
    session = WorkoutSession::Recover(path, mono += 60, kWall + 60'000);
    TEST(session, ());
  };
  session->OnProgress(++mono, 0);
  session->OnProgress(++mono, 400);
  kill();
  TEST(session->IsNavigation(), ());
  TEST_ALMOST_EQUAL_ABS(session->GetPassedMeters().value_or(0), 400.0, 0.1, ());

  TEST(!session->OnArrival(++mono, 1), ());
  TEST(!session->IsNavigation(), ());
  kill();
  TEST(!session->IsNavigation(), ());
  TEST(!session->GetPassedMeters(), ());

  // Another route from there begins anew.
  session->OnProgress(++mono, 0);
  TEST(session->IsNavigation(), ());
  TEST_EQUAL(session->GetDoneBeforeMeters(), 0, ());
  kill();
  TEST(session->IsNavigation(), ());
  TEST(session->OnArrival(++mono, 0), ());
  TEST(session->IsNavigation(), ());
  session.reset();
  std::filesystem::remove(path);

  WorkoutSession::Config config;
  config.m_isFree = true;
  WorkoutSession recording(config, "", kMono, kWall);
  recording.OnProgress(kMono + 1, 0);
  TEST(!recording.IsNavigation(), ());
}

// A pause at one place and a gap of a few meters break nothing: the line goes on straight.
UNIT_TEST(WayBack_ShortGapsAreNoBreaks)
{
  Outing outing;
  outing.Go(At(0, 500)).SetPaused(true).Go(At(30, 500)).SetPaused(false).Go(At(30, 900)).Lose(At(30, 940), 120);
  outing.Go(At(30, 1200));
  auto const back = Back(outing);
  TEST(back.m_breaks.empty(), (back.m_breaks));
  TestWalkedToItsEnd(back, outing.GetPlace(), "short gaps");
}

// Two marks: to the last one the way ends there, to the start it passes by both.
UNIT_TEST(WayBack_Marks)
{
  Outing outing;
  outing.Go(At(0, 400)).Mark().GoAlong({At(0, 800), At(400, 800)}).Mark().Go(At(400, 1300));
  auto const & marks = outing.Get().GetMarks();
  TEST_EQUAL(marks.size(), 2, ());

  auto const toMark = Back(outing, 2);
  TEST_EQUAL(toMark.m_target, marks[1].m_position, ());
  TEST(IsAt(toMark.m_line.back(), At(400, 800), 1), ());
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(toMark.m_line)), 500.0, 15.0, ());
  TestWalkedToItsEnd(toMark, outing.GetPlace(), "to the mark");
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(Back(outing, 1).m_line)), 1300.0, 25.0, ());

  auto const toStart = Back(outing);
  for (auto const & mark : marks)
    TEST_LESS(DistanceTo(ToPoints(toStart.m_line), mercator::FromLatLon(mark.m_position)), 10, ());
  TestWalkedToItsEnd(toStart, outing.GetPlace(), "past the marks");

  TEST(!GetWayBack(outing.Get(), {3, BackMode::Track}), ());
}

// The track passes the mark's place twice: the way back ends at the first pass on it, at the mark.
UNIT_TEST(WayBack_MarkPassedTwice)
{
  Outing outing;
  outing.Go(At(0, 300)).Mark().GoAlong({At(0, 800), At(400, 800), At(400, 300), At(0, 300), At(-400, 300)});
  auto const back = Back(outing, 1);
  TEST_ALMOST_EQUAL_ABS(Length(ToPoints(back.m_line)), 400.0, 20.0, ());
  TEST(IsAt(back.m_line.back(), At(0, 300), 1), ());
  TestWalkedToItsEnd(back, outing.GetPlace(), "passed twice");
}

// Dropped in a pause while moving, off the track: led to all the same, over breaks.
UNIT_TEST(WayBack_MarkInAPause)
{
  Outing outing;
  outing.Go(At(0, 500)).SetPaused(true).Go(At(200, 500)).Mark().Go(At(400, 500)).SetPaused(false).Go(At(400, 900));
  auto const back = Back(outing, 1);
  TEST_EQUAL(back.m_breaks.size(), 1, ());
  TEST(IsAt(back.m_line.back(), At(200, 500), 1), ());
  TestWalkedToItsEnd(back, outing.GetPlace(), "mark in a pause");
}

UNIT_TEST(WayBack_Choices)
{
  auto const choices = [](Outing const & outing, BackSetting setting) { return GetBackChoices(outing.Get(), setting); };
  using Choices = std::vector<BackChoice>;
  BackChoice const startByTrack{0, BackMode::Track}, startShortest{0, BackMode::Shortest};

  // Under 50 m from the start and no marks: no Back at all.
  Outing outing;
  outing.Go(At(0, 40));
  for (auto const setting : {BackSetting::Track, BackSetting::Shortest, BackSetting::Ask})
    TEST_EQUAL(choices(outing, setting), Choices(), ());
  // The way there is still whole: the line is not asked for its length.
  TEST(!Back(outing).m_line.empty(), ());

  outing.Go(At(0, 400));
  TEST_EQUAL(choices(outing, BackSetting::Track), Choices({startByTrack}), ());
  TEST_EQUAL(choices(outing, BackSetting::Shortest), Choices({startShortest}), ());
  TEST_EQUAL(choices(outing, BackSetting::Ask), Choices({startByTrack, startShortest}), ());

  // Standing at the mark just dropped, back is to the start alone.
  outing.Mark();
  TEST_EQUAL(choices(outing, BackSetting::Track), Choices({startByTrack}), ());

  outing.Go(At(0, 800));
  BackChoice const markByTrack{1, BackMode::Track}, markShortest{1, BackMode::Shortest};
  TEST_EQUAL(choices(outing, BackSetting::Track), Choices({markByTrack, startByTrack}), ());
  TEST_EQUAL(choices(outing, BackSetting::Shortest), Choices({markShortest, startShortest}), ());
  TEST_EQUAL(choices(outing, BackSetting::Ask), Choices({markByTrack, startByTrack, markShortest, startShortest}), ());

  // Back at the start, the mark far: to the mark alone.
  outing.Go(At(0, 10));
  TEST_EQUAL(choices(outing, BackSetting::Track), Choices({markByTrack}), ());
}

UNIT_TEST(WayBack_NoPositionYet)
{
  WorkoutSession const session({}, "", kMono, kWall);
  TEST(GetBackChoices(session, BackSetting::Ask).empty(), ());
  TEST(!GetWayBack(session, {}), ());
}

// Over a break the user goes another way, 150 m beside the straight line: nothing is told, a new way is asked for, and
// on the walked track again the guidance goes on to the end. On the track itself a detour is told as before.
UNIT_TEST(WayBack_AnotherWayOverABreak)
{
  Outing outing;
  outing.GoAlong({At(0, 500)}).Lose(At(800, 500), 700).Go(At(800, 1000));
  auto const back = Back(outing);
  TEST_EQUAL(back.m_breaks.size(), 1, ());
  auto const built = Build(back, outing.GetPlace());

  auto const across = Walk(built, {At(800, 1000), At(800, 500), At(800, 350), At(150, 350), At(0, 450), At(0, 0)});
  TEST_EQUAL(across.m_offRoute, 0, ());
  TEST_GREATER(across.m_offRoutePositions, 10, ());
  TEST_EQUAL(across.m_offRouteShown, 0, ());
  TEST_EQUAL(across.m_backOnRoute, 0, ());
  TEST_GREATER(across.m_rebuilds, 10, ());
  TEST_GREATER(across.m_inBreak, 10, ());
  TEST(across.m_finished, ());

  auto const detour = Walk(built, {At(800, 1000), At(800, 900), At(950, 900), At(950, 600), At(800, 600), At(800, 500),
                                   At(0, 500), At(0, 0)});
  TEST_GREATER(detour.m_offRoute, 0, ());
  TEST_GREATER(detour.m_offRouteShown, 10, ());
  TEST_EQUAL(detour.m_offRouteShown, detour.m_offRoutePositions, ());
  TEST_EQUAL(detour.m_backOnRoute, 1, ());
  TEST_EQUAL(detour.m_rebuilds, 0, ());
  TEST(detour.m_finished, ());
}

// Three breaks and a router that finds nothing in time: all within one limit, the breaks left go straight.
UNIT_TEST(WayBack_BuiltInOneLimit)
{
  std::vector<m2::PointD> const line = {At(0, 1400), At(0, 1200), At(0, 1000), At(0, 800),
                                        At(0, 600),  At(0, 400),  At(0, 200),  At(0, 0)};
  std::vector<size_t> const breaks = {2, 4, 6};
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  // Seconds a break takes; how many are asked for, the last within what is left.
  struct Case
  {
    double m_seconds;
    std::vector<uint32_t> m_limits;
  };
  for (auto const & c : std::vector<Case>{{30, {30}}, {20, {30, 10}}, {1, {30, 29, 28}}})
  {
    double now = 100;
    std::vector<uint32_t> limits;
    RouteBuilder::WayFinder const finder{
        [&](m2::PointD const &, m2::PointD const &, uint32_t seconds, std::shared_ptr<routing::Route> &)
    {
      limits.push_back(seconds);
      now += std::min<double>(seconds, c.m_seconds);
      return RouterResultCode::RouteNotFound;
    }, [&now] { return now; }};
    Built built;
    TEST_EQUAL(builder.BuildWayBack(VehicleType::Pedestrian, line.front(), line, breaks, finder, built.m_route,
                                    built.m_breaks),
               RouterResultCode::NoError, ());
    TEST_EQUAL(limits, c.m_limits, ());
    TEST_LESS_OR_EQUAL(now, 100 + RouteBuilder::kBuildTimeoutSeconds, ());
    TEST_EQUAL(built.m_breaks.size(), 3, ());
    for (auto const & b : built.m_breaks)
      TEST_ALMOST_EQUAL_ABS(b.m_toMeters - b.m_fromMeters, 200.0, 2.0, ());
    TEST_ALMOST_EQUAL_ABS(built.m_route->GetTotalDistanceMeters(), 1400.0, 5.0, ());
  }
}

// Rebuilt over the break: from the user to its end, the rest as it was, its later breaks too.
UNIT_TEST(WayBack_Rebuild)
{
  Outing outing;
  outing.GoAlong({At(0, 500)}).Lose(At(400, 500), 350).Go(At(400, 1000)).Lose(At(800, 1000), 350).Go(At(800, 1300));
  auto const back = Back(outing);
  TEST_EQUAL(back.m_breaks.size(), 2, ());
  auto const built = Build(back, outing.GetPlace());
  Guidance guidance(built.m_route, VehicleType::Pedestrian);
  guidance.SetBreaks(built.m_breaks);

  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<routing::Route> route;
  std::vector<RouteBreak> breaks;
  // On the walked track there is nothing to rebuild.
  TEST_NOT_EQUAL(builder.RebuildWayBack(VehicleType::Pedestrian, outing.GetPlace(), guidance, route, breaks),
                 RouterResultCode::NoError, ());

  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 5;
  auto const fixes = wearable_tests::Simulate({At(800, 1300), At(800, 1000), At(460, 960)}, 1.4, simulation);
  for (auto const & fix : fixes)
    guidance.Update(fix);
  TEST_EQUAL(guidance.GetCurrentBreak(), std::optional<size_t>(0), ());
  // No map here and the break's end 72 m away: none found, the last route stays.
  TEST_NOT_EQUAL(builder.RebuildWayBack(VehicleType::Pedestrian, At(460, 960), guidance, route, breaks),
                 RouterResultCode::NoError, ());
  TEST(!route, ());
  // Within 60 m, straight.
  TEST_EQUAL(builder.RebuildWayBack(VehicleType::Pedestrian, At(430, 970), guidance, route, breaks),
             RouterResultCode::NoError, ());
  TEST_ALMOST_EQUAL_ABS(route->GetTotalDistanceMeters(), 42.0 + 500 + 400 + 500, 30.0, ());
  TEST_EQUAL(breaks.size(), 2, ());
  TEST_EQUAL(breaks[0].m_fromMeters, 0, ());
  TEST_ALMOST_EQUAL_ABS(breaks[0].m_toMeters, 42.0, 10.0, ());
  TEST_ALMOST_EQUAL_ABS(breaks[1].m_fromMeters, 542.0, 20.0, ());
  TEST_ALMOST_EQUAL_ABS(breaks[1].m_toMeters, 942.0, 30.0, ());
  auto const told = Walk({route, breaks}, route->GetPoly().GetPoints());
  TEST_EQUAL(told.m_offRoute, 0, ());
  TEST(told.m_finished, ());
}

// On the real map (OMIM_ROUTE_MAP, Carinthia): a break goes by its roads and paths, and is built anew from beside them.
UNIT_TEST(WayBack_BreakByTheMap)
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

  std::shared_ptr<routing::Route> walked;
  TEST_EQUAL(builder.Build(VehicleType::Pedestrian, mercator::FromLatLon(46.6215, 14.2878),
                           mercator::FromLatLon(46.6307, 14.2586), walked),
             RouterResultCode::NoError, ());
  auto const & points = walked->GetPoly().GetPoints();
  // The GPS lost over the middle third.
  size_t const third = points.size() / 3;
  Outing outing(points.front());
  outing.GoAlong({points.begin(), points.begin() + third});
  double const lost = Length({points.begin() + third - 1, points.begin() + 2 * third + 1});
  outing.Lose(points[2 * third], lost / 1.3).GoAlong({points.begin() + 2 * third, points.end()});
  auto const back = Back(outing);
  TEST_EQUAL(back.m_breaks.size(), 1, ());
  Built built;
  TEST_EQUAL(builder.BuildWayBack(VehicleType::Pedestrian, outing.GetPlace(), ToPoints(back.m_line), back.m_breaks,
                                  built.m_route, built.m_breaks),
             RouterResultCode::NoError, ());
  TEST_EQUAL(built.m_breaks.size(), 1, ());
  // The router's way over it, as long as the one walked, not the straight line.
  double const straight = ms::DistanceOnEarth(back.m_line[back.m_breaks[0] - 1], back.m_line[back.m_breaks[0]]);
  double const byMap = built.m_breaks[0].m_toMeters - built.m_breaks[0].m_fromMeters;
  LOG(LINFO, ("Over the break:", byMap, "m, straight", straight, "walked", lost, "points", back.m_line.size(), "of",
              outing.Get().GetTrack().size()));
  TEST_GREATER(byMap, straight * 1.02, ());
  TEST_ALMOST_EQUAL_ABS(byMap, lost, 0.15 * lost, ());
  auto const told = Walk(built, built.m_route->GetPoly().GetPoints());
  TEST_EQUAL(told.m_offRoute, 0, ());
  TEST_EQUAL(told.m_offRoutePositions, 0, ());
  TEST_EQUAL(told.m_turnAround, 0, ());
  TEST(told.m_finished, ());

  // Off it in the middle of the break: a new way to its end, then the rest as walked.
  Guidance guidance(built.m_route, VehicleType::Pedestrian);
  guidance.SetBreaks(built.m_breaks);
  std::vector<m2::PointD> half;
  auto const & line = built.m_route->GetPoly().GetPoints();
  for (size_t i = 0; i < line.size() && (half.size() < 2 || Length(half) < built.m_breaks[0].m_fromMeters + byMap / 3);
       ++i)
    half.push_back(line[i]);
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 5;
  for (auto const & fix : wearable_tests::Simulate(half, 1.4, simulation))
    guidance.Update(fix);
  double const perMeter = mercator::MetersToMercator(1) / std::cos(46.62 * M_PI / 180);
  m2::PointD const user = half.back() + m2::PointD(0, 200 * perMeter);
  std::shared_ptr<routing::Route> route;
  std::vector<RouteBreak> breaks;
  TEST_EQUAL(builder.RebuildWayBack(VehicleType::Pedestrian, user, guidance, route, breaks), RouterResultCode::NoError,
             ());
  TEST_EQUAL(breaks.size(), 1, ());
  TEST_GREATER(breaks[0].m_toMeters, 60, ());
  TEST_ALMOST_EQUAL_ABS(route->GetTotalDistanceMeters() - breaks[0].m_toMeters,
                        built.m_route->GetTotalDistanceMeters() - built.m_breaks[0].m_toMeters, 1.0, ());
  auto const rebuilt = Walk({route, breaks}, route->GetPoly().GetPoints());
  TEST_EQUAL(rebuilt.m_offRoute, 0, ());
  TEST_EQUAL(rebuilt.m_turnAround, 0, ());
  TEST(rebuilt.m_finished, ());
}
}  // namespace way_back_tests
