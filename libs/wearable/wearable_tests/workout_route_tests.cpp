#include "testing/testing.hpp"

#include "wearable/wearable_tests/gps_simulator.hpp"
#include "wearable/workout_route.hpp"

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
  // The jump is not counted; the way goes on from there.
  TEST_EQUAL(filter.GetLastAddedMeters(), 0, ());
  TEST(filter.Add(Fix(East(6.0), 5)), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 3.2, 0.05, ());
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
  // An auto-resume 25 m from the stop: the way from it added, the next step from the resume.
  TEST(filter.Resume(Fix(East(35), 30), 25), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 35.0, 0.05, ());
  TEST(filter.Add(Fix(East(40), 34)), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 40.0, 0.05, ());
  // After the user's pause, 200 m on: a gap in the way, no meters.
  filter.Restart();
  TEST(filter.Add(Fix(East(240), 300)), ());
  TEST(filter.Add(Fix(East(245), 304)), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 45.0, 0.05, ());
  // Resumed at a coarse position: its way counted, the position not kept, the next starts anew.
  TEST(!filter.Resume(Fix(East(300), 400, 80), 50), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 95.0, 0.05, ());
  TEST(filter.Add(Fix(East(310), 404)), ());
  TEST_ALMOST_EQUAL_ABS(filter.GetDistanceMeters(), 95.0, 0.05, ());
}
}  // namespace workout_route_tests
