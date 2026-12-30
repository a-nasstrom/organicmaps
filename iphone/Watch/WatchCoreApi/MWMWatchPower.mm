#import "MWMWatchPower.h"

#include "wearable/power_policy.hpp"

#include "geometry/mercator.hpp"

@implementation MWMWatchPower
{
  wearable::StationaryDetector _detector;
}

+ (MWMWatchPowerPlan)planForState:(MWMWatchPowerState)state
{
  wearable::PowerState s;
  s.m_isVisible = state.isVisible;
  s.m_isAlwaysOn = state.isAlwaysOn;
  s.m_isMapShown = state.isMapShown;
  s.m_isMapCovered = state.isMapCovered;
  s.m_isActive = state.isActive;
  s.m_isStationary = state.isStationary;
  s.m_isLowPower = state.isLowPower;
  s.m_thermal = static_cast<wearable::Thermal>(state.thermal);
  s.m_gpsMode = static_cast<wearable::GpsMode>(state.gpsMode);
  wearable::PowerPlan const plan = wearable::GetPowerPlan(s);
  return {
      .location = static_cast<MWMWatchLocationAccuracy>(plan.m_location),
      .distanceFilterMeters = plan.m_distanceFilterMeters,
      .backgroundLocation = plan.m_backgroundLocation,
      .compass = plan.m_compass,
      .headingFilterDegrees = plan.m_headingFilterDegrees,
      .drawsMap = plan.m_drawsMap,
      .minFrameIntervalSeconds = plan.m_minFrameIntervalSeconds,
      .followsAccuracy = plan.m_followsAccuracy,
      .mapRests = plan.m_mapRests,
  };
}

- (BOOL)isStationary
{
  return _detector.IsStationary();
}

- (void)motionIsStill:(BOOL)isStill time:(NSTimeInterval)time
{
  _detector.OnMotion(isStill, time);
}

- (void)positionAtLatitude:(double)latitude
                 longitude:(double)longitude
                  accuracy:(double)accuracy
                      time:(NSTimeInterval)time
{
  _detector.OnPosition(mercator::FromLatLon(latitude, longitude), accuracy, time);
}

- (void)tick:(NSTimeInterval)time
{
  _detector.Tick(time);
}

- (void)reset
{
  _detector.Reset();
}

@end
