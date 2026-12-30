#include "testing/testing.hpp"

#include "wearable/power_policy.hpp"

#include "geometry/mercator.hpp"

namespace power_policy_tests
{
using namespace wearable;

UNIT_TEST(PowerPlan_Browsing)
{
  PowerState state;
  auto plan = GetPowerPlan(state);
  TEST_EQUAL(plan.m_location, LocationAccuracy::Browse, ());
  TEST_GREATER(plan.m_distanceFilterMeters, 0, ());
  TEST(!plan.m_backgroundLocation, ());
  TEST(plan.m_compass, ());
  TEST_GREATER(plan.m_headingFilterDegrees, 1, ("Not the default degree"));
  TEST(plan.m_drawsMap, ());
  TEST_EQUAL(plan.m_minFrameIntervalSeconds, 0, ());

  // A list over the map: positions for distances, no compass, no map.
  state.m_isMapShown = false;
  plan = GetPowerPlan(state);
  TEST_EQUAL(plan.m_location, LocationAccuracy::Browse, ());
  TEST(!plan.m_compass, ());
  TEST(!plan.m_drawsMap, ());

  // The wrist down or the app in the background: nothing runs, no map is drawn.
  for (bool const alwaysOn : {true, false})
  {
    PowerState away;
    away.m_isVisible = false;
    away.m_isAlwaysOn = alwaysOn;
    plan = GetPowerPlan(away);
    TEST_EQUAL(plan.m_location, LocationAccuracy::Off, ());
    TEST(!plan.m_compass, ());
    TEST(!plan.m_drawsMap, ());
  }
}

UNIT_TEST(PowerPlan_Navigating)
{
  PowerState state;
  state.m_isActive = true;
  auto plan = GetPowerPlan(state);
  TEST_EQUAL(plan.m_location, LocationAccuracy::Precise, ());
  TEST(plan.m_backgroundLocation, ());
  TEST(plan.m_compass, ());

  // With the wrist down the guidance goes on; the screen shows the next turn and the metrics, no map.
  state.m_isVisible = false;
  state.m_isAlwaysOn = true;
  plan = GetPowerPlan(state);
  TEST_EQUAL(plan.m_location, LocationAccuracy::Precise, ());
  TEST(plan.m_backgroundLocation, ());
  TEST(!plan.m_compass, ());
  TEST(!plan.m_drawsMap, ());

  // The screen off: positions only.
  state.m_isAlwaysOn = false;
  plan = GetPowerPlan(state);
  TEST_EQUAL(plan.m_location, LocationAccuracy::Precise, ());
  TEST(!plan.m_drawsMap, ());

  // On a rest the precise positions pause.
  state.m_isStationary = true;
  plan = GetPowerPlan(state);
  TEST_EQUAL(plan.m_location, LocationAccuracy::Coarse, ());
  TEST(plan.m_backgroundLocation, ());
}

UNIT_TEST(PowerPlan_Saving)
{
  PowerState state;
  state.m_isActive = true;
  auto const normal = GetPowerPlan(state);
  for (auto const saving : {0, 1, 2})
  {
    PowerState s = state;
    if (saving == 0)
      s.m_isLowPower = true;
    else
      s.m_thermal = saving == 1 ? Thermal::Serious : Thermal::Critical;
    auto const plan = GetPowerPlan(s);
    // Guidance keeps its accuracy, with fewer positions, frames and no compass.
    TEST_EQUAL(plan.m_location, LocationAccuracy::Precise, ());
    TEST_GREATER(plan.m_distanceFilterMeters, normal.m_distanceFilterMeters, ());
    TEST(!plan.m_compass, ());
    TEST_GREATER(plan.m_minFrameIntervalSeconds, 0, ());
  }
  state.m_thermal = Thermal::Fair;
  TEST_EQUAL(GetPowerPlan(state), normal, ());
  state.m_thermal = Thermal::Critical;
  TEST_EQUAL(GetPowerPlan(state).m_minFrameIntervalSeconds, 2, ());
}

// The circle of the accuracy follows each fix only where it is seen, and the filter of the others stays.
UNIT_TEST(PowerPlan_FollowsAccuracy)
{
  for (bool const isActive : {false, true})
  {
    PowerState state;
    state.m_isActive = isActive;
    auto const plan = GetPowerPlan(state);
    TEST(plan.m_followsAccuracy, (isActive));
    TEST_GREATER(plan.m_distanceFilterMeters, 0, (isActive));

    // Saving the battery too: the screen costs more.
    state.m_isLowPower = true;
    TEST(GetPowerPlan(state).m_followsAccuracy, (isActive));

    PowerState list = state;
    list.m_isMapShown = false;
    TEST(!GetPowerPlan(list).m_followsAccuracy, (isActive));

    PowerState away = state;
    away.m_isVisible = false;
    for (bool const isAlwaysOn : {false, true})
    {
      away.m_isAlwaysOn = isAlwaysOn;
      TEST(!GetPowerPlan(away).m_followsAccuracy, (isActive, isAlwaysOn));
    }
  }

  PowerState rest;
  rest.m_isActive = true;
  rest.m_isStationary = true;
  TEST(!GetPowerPlan(rest).m_followsAccuracy, ());

  // Each position comes anyway.
  PowerState maximum;
  maximum.m_isActive = true;
  maximum.m_gpsMode = GpsMode::Maximum;
  TEST(!GetPowerPlan(maximum).m_followsAccuracy, ());
}

UNIT_TEST(PowerPlan_CoveredMap)
{
  // Behind a dialog the map rests: no compass and no circle to follow, and all else as without the dialog.
  for (bool const isActive : {false, true})
  {
    PowerState state;
    state.m_isActive = isActive;
    auto expected = GetPowerPlan(state);
    TEST(!expected.m_mapRests && expected.m_compass, (isActive));
    expected.m_mapRests = true;
    expected.m_compass = false;
    expected.m_headingFilterDegrees = 0;
    expected.m_followsAccuracy = false;
    state.m_isMapCovered = true;
    TEST_EQUAL(GetPowerPlan(state), expected, (isActive));

    // Over a list, with the wrist down and away there is no map to rest: the dialog changes nothing.
    for (int const place : {0, 1, 2})
    {
      auto away = state;
      away.m_isMapShown = place != 0;
      away.m_isVisible = place == 0;
      away.m_isAlwaysOn = place == 1;
      auto const plan = GetPowerPlan(away);
      TEST(!plan.m_mapRests && !plan.m_compass, (isActive, place));
      away.m_isMapCovered = false;
      TEST_EQUAL(plan, GetPowerPlan(away), (isActive, place));
    }

    // When saving the compass does not come back after it.
    state.m_isLowPower = true;
    TEST(GetPowerPlan(state).m_mapRests, (isActive));
    state.m_isMapCovered = false;
    TEST(!GetPowerPlan(state).m_compass, (isActive));
  }
}

UNIT_TEST(PowerPlan_GpsMode)
{
  PowerState state;
  state.m_isActive = true;
  auto const automatic = GetPowerPlan(state);

  // Maximum: each precise position, also on a rest and when saving the battery.
  state.m_gpsMode = GpsMode::Maximum;
  auto plan = GetPowerPlan(state);
  TEST_EQUAL(plan.m_location, LocationAccuracy::Precise, ());
  TEST_EQUAL(plan.m_distanceFilterMeters, 0, ());
  for (auto const change : {0, 1, 2})
  {
    PowerState s = state;
    if (change == 0)
      s.m_isStationary = true;
    else if (change == 1)
      s.m_isLowPower = true;
    else
      s.m_thermal = Thermal::Critical;
    plan = GetPowerPlan(s);
    TEST_EQUAL(plan.m_location, LocationAccuracy::Precise, (change));
    TEST_EQUAL(plan.m_distanceFilterMeters, 0, (change));
    TEST(plan.m_backgroundLocation, (change));
  }

  // Saving: less accuracy and fewer positions than Auto while moving, the same pause on a rest.
  state.m_gpsMode = GpsMode::Saving;
  plan = GetPowerPlan(state);
  TEST_EQUAL(plan.m_location, LocationAccuracy::Browse, ());
  TEST_GREATER(plan.m_distanceFilterMeters, automatic.m_distanceFilterMeters, ());
  TEST(plan.m_backgroundLocation, ());
  state.m_isStationary = true;
  TEST_EQUAL(GetPowerPlan(state).m_location, LocationAccuracy::Coarse, ());

  // Only guidance and recording follow the mode: the map looked at is the same.
  for (auto const mode : {GpsMode::Maximum, GpsMode::Saving})
  {
    PowerState browsing;
    browsing.m_gpsMode = mode;
    TEST_EQUAL(GetPowerPlan(browsing), GetPowerPlan(PowerState{}), (mode));
  }
}

UNIT_TEST(StationaryDetector_Rest)
{
  auto const start = mercator::FromLatLon(46.61, 13.85);
  auto const near = mercator::FromLatLon(46.61005, 13.85);  // 5.6 m
  auto const far = mercator::FromLatLon(46.6107, 13.85);    // 78 m

  StationaryDetector detector;
  detector.OnPosition(start, 5, 0);
  detector.OnMotion(true, 0);
  detector.OnPosition(near, 5, 30);
  TEST(!detector.IsStationary(), ());
  // No positions come standing still: the time alone makes the rest.
  detector.Tick(StationaryDetector::kStillSeconds - 1);
  TEST(!detector.IsStationary(), ());
  detector.Tick(StationaryDetector::kStillSeconds);
  TEST(detector.IsStationary(), ());

  // Coarse positions around keep it, as the motion does.
  detector.OnPosition(near, 40, 100);
  TEST(detector.IsStationary(), ());
  // Walking again ends it at once.
  detector.OnMotion(false, 120);
  TEST(!detector.IsStationary(), ());

  // So do positions far away, whatever the motion tells.
  detector.OnMotion(true, 130);
  detector.Tick(130 + StationaryDetector::kStillSeconds);
  TEST(detector.IsStationary(), ());
  detector.OnPosition(far, 20, 200);
  TEST(!detector.IsStationary(), ());
  // Where it left from is the new place to stay at.
  detector.Tick(200 + StationaryDetector::kStillSeconds);
  TEST(detector.IsStationary(), ());
}

UNIT_TEST(StationaryDetector_NeedsMotionAndPositions)
{
  auto const start = mercator::FromLatLon(46.61, 13.85);
  auto const walked = mercator::FromLatLon(46.6103, 13.85);  // 33 m

  // Without the motion coprocessor the user never stops: coarse positions would lose the way after a rest.
  StationaryDetector noMotion;
  noMotion.OnPosition(start, 5, 0);
  noMotion.Tick(1000);
  TEST(!noMotion.IsStationary(), ());

  // Without a position neither.
  StationaryDetector noPosition;
  noPosition.OnMotion(true, 0);
  noPosition.Tick(1000);
  TEST(!noPosition.IsStationary(), ());

  // Positions moving while the motion says still, as on a slow ride: not a rest.
  StationaryDetector moving;
  moving.OnMotion(true, 0);
  moving.OnPosition(start, 5, 0);
  moving.OnPosition(walked, 5, 50);
  moving.Tick(StationaryDetector::kStillSeconds + 10);
  TEST(!moving.IsStationary(), ());
  moving.Tick(50 + StationaryDetector::kStillSeconds);
  TEST(moving.IsStationary(), ());

  moving.Reset();
  moving.Tick(10000);
  TEST(!moving.IsStationary(), ());
}
}  // namespace power_policy_tests
