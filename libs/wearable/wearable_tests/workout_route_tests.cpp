#include "testing/testing.hpp"

#include "wearable/wearable_tests/gps_simulator.hpp"
#include "wearable/workout_route.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"

#include <cmath>
#include <vector>

namespace workout_route_tests
{
using namespace wearable;
using namespace wearable_tests;
using routing::VehicleType;

m2::PointD const kStart = mercator::FromLatLon(53.9, 27.56);

// A point some meters east of the start.
m2::PointD East(double meters)
{
  return kStart + m2::PointD(mercator::MetersToMercator(meters) / std::cos(53.9 * M_PI / 180), 0);
}

location::GpsInfo Fix(m2::PointD const & point, double time, double accuracy = 5)
{
  location::GpsInfo info;
  ms::LatLon const latLon = mercator::ToLatLon(point);
  info.m_latitude = latLon.m_lat;
  info.m_longitude = latLon.m_lon;
  info.m_timestamp = time;
  info.m_horizontalAccuracy = accuracy;
  return info;
}

UNIT_TEST(WorkoutRoute_SteadyWalk)
{
  WorkoutRouteFilter filter(VehicleType::Pedestrian);
  // 1.4 m/s eastwards for 100 s: each third position is past the 3 m step.
  size_t kept = 0;
  for (int i = 0; i <= 100; ++i)
    kept += filter.Add(Fix(East(1.4 * i), i)) ? 1 : 0;
  TEST_EQUAL(kept, 34, ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 138.6, 0.5, ());
}

UNIT_TEST(WorkoutRoute_InaccurateAndLatePositions)
{
  WorkoutRouteFilter filter(VehicleType::Pedestrian);
  TEST(filter.Add(Fix(East(0), 0)), ());
  // Worse than 30 m, no accuracy at all.
  TEST(!filter.Add(Fix(East(10), 5, 31)), ());
  TEST(!filter.Add(Fix(East(10), 6, -1)), ());
  // Within half of a 30 m accuracy: may be the jitter.
  TEST(!filter.Add(Fix(East(10), 7, 30)), ());
  TEST(filter.Add(Fix(East(20), 8, 30)), ());
  // The same time again, an earlier one.
  TEST(!filter.Add(Fix(East(25), 8)), ());
  TEST(!filter.Add(Fix(East(25), 6)), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 20.0, 0.1, ());
}

UNIT_TEST(WorkoutRoute_OutlierDropped)
{
  WorkoutRouteFilter filter(VehicleType::Pedestrian);
  for (int i = 0; i < 10; ++i)
    TEST(filter.Add(Fix(East(4.2 * i), 3 * i)), ());
  // One position 500 m away, as a fix from a reflection: dropped, the walk goes on.
  TEST(!filter.Add(Fix(East(500), 30)), ());
  for (int i = 11; i < 20; ++i)
    TEST(filter.Add(Fix(East(4.2 * i), 3 * i)), (i));
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 4.2 * 19, 0.5, ());
}

UNIT_TEST(WorkoutRoute_ConfirmedJump)
{
  WorkoutRouteFilter filter(VehicleType::Pedestrian);
  // The first position was off by 400 m (a stale fix at the start); the next ones agree with each other.
  TEST(filter.Add(Fix(East(400), 0)), ());
  TEST(!filter.Add(Fix(East(0), 1)), ());
  TEST(!filter.Add(Fix(East(1.4), 2)), ());
  TEST(filter.Add(Fix(East(2.8), 3)), ());
  // The jump is not counted; the way goes on from its first position.
  TEST_ALMOST_EQUAL_ABS(filter.GetLastAddedMeters(), 2.8, 0.05, ());
  TEST(filter.GetConfirmedJump() && filter.GetConfirmedJump()->m_time == 1, ());
  TEST(!filter.StartsStretch(), ());
  TEST(filter.Add(Fix(East(6.0), 5)), ());
  TEST(!filter.GetConfirmedJump(), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 6.0, 0.05, ());
}

UNIT_TEST(WorkoutRoute_SpeedByWayOfTravel)
{
  // 20 m/s: a descent by bike, not a walk.
  WorkoutRouteFilter walk(VehicleType::Pedestrian);
  WorkoutRouteFilter ride(VehicleType::Bicycle);
  for (auto * filter : {&walk, &ride})
    TEST(filter->Add(Fix(East(0), 0)), ());
  TEST(!walk.Add(Fix(East(20), 1)), ());
  TEST(ride.Add(Fix(East(20), 1)), ());
}

UNIT_TEST(WorkoutRoute_Dropout)
{
  WorkoutRouteFilter filter(VehicleType::Pedestrian);
  TEST(filter.Add(Fix(East(0), 0)), ());
  // No positions for two minutes in a tunnel, 300 m on: walkable in that time.
  TEST(filter.Add(Fix(East(300), 120)), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 300.0, 0.5, ());
}

// Across a gap of the GPS (10 s or more) the straight line is the way, unless faster than the workout goes: a subway, a
// bus, a train, whose way is no part of it (review 6 follow-up). The bound is the session's (kGapSpeedShare of the
// user's speed before the gap, review 7 P1-1); without one, the way of travel's upper bound.
UNIT_TEST(WorkoutRoute_GapFasterThanTheWorkoutIsNotCounted)
{
  WorkoutRouteFilter walk(VehicleType::Pedestrian);
  // A walker's: 1.5 x 1.4 m/s, kept at the lower bound.
  walk.SetGapSpeed(GetGapSpeedBounds(VehicleType::Pedestrian).m_min);
  TEST(walk.Add(Fix(East(0), 0)), ());
  // 300 m in 2 min through a tunnel: counted.
  TEST(walk.Add(Fix(East(300), 120)), ());
  TEST_ALMOST_EQUAL_ABS(walk.GetDistanceMeters(), 300.0, 0.5, ());
  // A city bus, 600 m in 2 min (5 m/s): not counted, the way goes on from there.
  TEST(walk.Add(Fix(East(900), 240)), ());
  TEST_ALMOST_EQUAL_ABS(walk.GetDistanceMeters(), 300.0, 0.5, ());
  // Without the session's bound, 6 m/s on foot: a run of 5 m/s across the gap is counted.
  WorkoutRouteFilter run(VehicleType::Pedestrian);
  TEST(run.Add(Fix(East(0), 0)), ());
  TEST(run.Add(Fix(East(600), 120)), ());
  TEST_ALMOST_EQUAL_ABS(run.GetDistanceMeters(), 600.0, 2.0, ());
  WorkoutRouteFilter ride(VehicleType::Bicycle);
  ride.SetGapSpeed(GetGapSpeedBounds(VehicleType::Bicycle).m_min);
  TEST(ride.Add(Fix(East(0), 0)), ());
  TEST(ride.Add(Fix(East(1500), 120)), ());
  TEST_ALMOST_EQUAL_ABS(ride.GetDistanceMeters(), 1500.0, 5.0, ());
  TEST(ride.Add(Fix(East(4500), 240)), ());
  TEST_ALMOST_EQUAL_ABS(ride.GetDistanceMeters(), 1500.0, 5.0, ());
}

// A sprint at 7 m/s with a position each second: faster than the gap's bound, every step counted (review 6: 14 % was
// lost when the bound held for every step).
UNIT_TEST(WorkoutRoute_SprintIsCountedWhole)
{
  WorkoutRouteFilter run(VehicleType::Pedestrian);
  for (int t = 0; t <= 20; ++t)
    TEST(run.Add(Fix(East(7.0 * t), t)), (t));
  TEST_ALMOST_EQUAL_ABS(run.GetDistanceMeters(), 140.0, 0.5, ());
}

UNIT_TEST(WorkoutRoute_SimulatedWalk)
{
  // 1 km with the saving GPS's drift of up to 6 m and a fifth of the positions lost: the distance within 3%.
  std::vector<m2::PointD> const line = {kStart, East(1000)};
  GpsSimulation simulation;
  simulation.m_noiseMeters = 6;
  simulation.m_dropoutShare = 0.2;
  simulation.m_stepMeters = 5;
  WorkoutRouteFilter filter(VehicleType::Pedestrian);
  size_t kept = 0;
  auto const fixes = Simulate(line, 1.4, simulation);
  for (auto const & fix : fixes)
    kept += filter.Add(fix) ? 1 : 0;
  TEST_GREATER(kept, fixes.size() * 9 / 10, ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 1000.0, 30.0, ());
}

// Standing 10 min with the GPS wandering 3 m at an accuracy of 10 m: under 10 m of way (V-10).
UNIT_TEST(WorkoutRoute_StandingJitter)
{
  WorkoutRouteFilter filter(VehicleType::Pedestrian);
  for (int i = 0; i < 600; ++i)
    filter.Add(
        Fix(East(3 * std::sin(i * 0.7)) + m2::PointD(0, mercator::MetersToMercator(3 * std::cos(i * 1.3))), i, 10));
  TEST_LESS(filter.GetDistanceMeters(), 10.0, ());
}

UNIT_TEST(WorkoutRoute_PausedResumeRestart)
{
  WorkoutRouteFilter filter(VehicleType::Pedestrian);
  TEST(filter.Add(Fix(East(0), 0)), ());
  TEST(filter.Add(Fix(East(10), 7)), ());
  // Paused: nothing kept, nothing added.
  TEST(!filter.Add(Fix(East(30), 20), true /* paused */), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 10.0, 0.05, ());
  // An auto-resume 25 m from the stop: the way from the last kept position added (as the track draws it, run report
  // W3), the next step from the resume.
  TEST(filter.Resume(Fix(East(35), 30), 25), ());
  TEST(!filter.StartsStretch(), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 35.0, 0.1, ());
  TEST(filter.Add(Fix(East(40), 34)), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 40.0, 0.1, ());
  // After the user's pause, 200 m on: a gap in the way, no meters.
  filter.Restart();
  TEST(filter.Add(Fix(East(240), 300)), ());
  TEST(filter.Add(Fix(East(245), 304)), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 45.0, 0.1, ());
  // Resumed at a coarse position: not kept, so not drawn and not counted (run report W3), the next starts anew.
  TEST(!filter.Resume(Fix(East(300), 400, 80), 50), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 45.0, 0.1, ());
  TEST(filter.Add(Fix(East(310), 404)), ());
  TEST(filter.StartsStretch(), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 45.0, 0.1, ());
}
// Review 2 P1-6: a recovered navigation goes on forward from the journal's progress, never at a loop's finish near its
// start nor on an out-and-back's way back.
UNIT_TEST(WorkoutRoute_ResumeIndex)
{
  double constexpr kLat = 46.62;
  double constexpr kLon = 14.30;
  auto const at = [&](double east, double north)
  { return ms::LatLon(kLat + north / 111'320.0, kLon + east / (111'320.0 * std::cos(kLat * M_PI / 180))); };
  // A square loop of 4 km, a point each 100 m.
  std::vector<ms::LatLon> loop;
  for (int i = 0; i <= 40; ++i)
  {
    int const side = i / 10;
    double const d = (i % 10) * 100.0;
    if (side == 0)
      loop.push_back(at(d, 0));
    else if (side == 1)
      loop.push_back(at(1000, d));
    else if (side == 2)
      loop.push_back(at(1000 - d, 1000));
    else
      loop.push_back(at(0, 1000 - d));
  }
  // Killed 100 m in, the user still at the start: there, not at the finish 4 km on.
  TEST_EQUAL(GetResumeIndex(loop, 100, at(5, 0)), 1, ());
  // Killed 3.9 km in, at the start again: the finish's point before it.
  TEST_EQUAL(GetResumeIndex(loop, 3900, at(0, 5)), 39, ());

  // Out 1 km and back by the same street: 300 m out, the user there, is on the way out, not 1.7 km in.
  std::vector<ms::LatLon> outAndBack;
  for (int i = 0; i <= 10; ++i)
    outAndBack.push_back(at(i * 100.0, 0));
  for (int i = 9; i >= 0; --i)
    outAndBack.push_back(at(i * 100.0, 0));
  TEST_EQUAL(GetResumeIndex(outAndBack, 300, at(300, 2)), 3, ());
  // Walked on while the app was gone to 800 m: on the same street both ways, the way out first (it comes first).
  TEST_EQUAL(GetResumeIndex(outAndBack, 300, at(800, 2)), 8, ());
  // Turned back already, journaled 1.1 km in: on the way back.
  TEST_EQUAL(GetResumeIndex(outAndBack, 1100, at(800, 2)), 12, ());
  // Without progress journaled (an older journal), from the start forward.
  TEST_EQUAL(GetResumeIndex(outAndBack, 0, at(200, 2)), 2, ());
  // A line of one point is none.
  TEST_EQUAL(GetResumeIndex({at(0, 0), at(100, 0)}, 0, at(500, 0)), 0, ());

  // A short out-and-back by two paths 4 m apart, killed 150 m out, the GPS 1 m from the way back: still on the way out,
  // the first point ahead within 25 m, not the nearest of the window (review 2 R3-10).
  std::vector<ms::LatLon> twoPaths;
  for (int i = 0; i <= 8; ++i)
    twoPaths.push_back(at(i * 50.0, 0));
  for (int i = 7; i >= 0; --i)
    twoPaths.push_back(at(i * 50.0, 4));
  TEST_EQUAL(GetResumeIndex(twoPaths, 150, at(150, 3)), 3, ());
  // Turned back already: the way back.
  TEST_EQUAL(GetResumeIndex(twoPaths, 500, at(150, 3)), 13, ());
}

// The rest of the line begins at the user's point on it, the next vertex still ahead: its turn stays a turn.
UNIT_TEST(WorkoutRoute_ResumeLine)
{
  ms::LatLon const a(46.62, 14.30), b(46.63, 14.30), c(46.63, 14.32);
  // Halfway along the first leg, 5 m beside it: from there to the corner and on.
  ms::LatLon const user(46.625, 14.30005);
  auto const rest = GetResumeLine({a, b, c}, 500, user);
  TEST_EQUAL(rest.size(), 3, ());
  TEST_LESS(ms::DistanceOnEarth(rest[0], ms::LatLon(46.625, 14.30)), 1.0, ());
  TEST_EQUAL(rest[1], b, ());
  TEST_EQUAL(rest[2], c, ());
  // At the corner itself: the corner once.
  auto const atCorner = GetResumeLine({a, b, c}, 1100, b);
  TEST_EQUAL(atCorner.size(), 2, ());
  TEST_EQUAL(atCorner[1], c, ());
  // Past the end: the last leg's end, two points still.
  TEST_EQUAL(GetResumeLine({a, b}, 2000, ms::LatLon(46.64, 14.30)).size(), 2, ());
}

// How a recovered navigation goes on, the one decision both watches build from (review 5, core first).
UNIT_TEST(WorkoutRoute_ResumeCourse)
{
  ms::LatLon const a(46.62, 14.30), b(46.63, 14.30), c(46.63, 14.32);
  ms::LatLon const user(46.625, 14.30005);
  // By the roads: built again from the user, as a reroute; killed on the approach, through the route's start.
  auto course = GetResumeCourse({a, b, c}, true /* byRoads */, false /* isOnApproach */, 500, user);
  TEST(course.m_byRoads, ());
  TEST(!course.m_start, ());
  TEST(course.m_line.empty(), ());
  course = GetResumeCourse({a, b, c}, true, true, 0, user);
  TEST(course.m_byRoads, ());
  TEST_EQUAL(course.m_start, a, ());
  // A track: on from the user's point, no approach; killed on the approach, the whole line with the approach again.
  course = GetResumeCourse({a, b, c}, false, false, 500, user);
  TEST(!course.m_byRoads, ());
  TEST(!course.m_hasApproach, ());
  TEST_EQUAL(course.m_line, GetResumeLine({a, b, c}, 500, user), ());
  course = GetResumeCourse({a, b, c}, false, true, 0, user);
  TEST(course.m_hasApproach, ());
  TEST_EQUAL(course.m_line, std::vector<ms::LatLon>({a, b, c}), ());
  // Killed on the approach the nearest point of the line is not where it is entered: neither of a track nor of a
  // phone's route under way, whose line begins where the user comes back to it.
  course = GetResumeCourse({a, b, c}, false, true, 0, c);
  TEST(course.m_hasApproach, ());
  TEST_EQUAL(course.m_line.front(), a, ());
}
}  // namespace workout_route_tests
