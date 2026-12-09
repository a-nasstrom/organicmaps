#include "wearable/power_policy.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <sstream>

namespace wearable
{
namespace
{
// Between positions while guiding: a step or two on foot, under a second on a bike. Without a filter each
// position wakes the app, also standing still.
double constexpr kPreciseFilterMeters = 5;
// When the battery or the heat asks for less.
double constexpr kSavingFilterMeters = 10;
double constexpr kBrowseFilterMeters = 10;
// GpsMode::Saving while moving: a position each few steps of a walk.
double constexpr kSavingModeFilterMeters = 20;
// The map turns with the user only when navigating, by 5 degrees and more (MapModel); the position's arrow
// needs no finer turns.
double constexpr kHeadingFilterDegrees = 5;
// The dimmed screen of Always On is updated about once a second during a workout.
double constexpr kAlwaysOnFrameSeconds = 1;
double constexpr kSavingFrameSeconds = 0.5;
double constexpr kCriticalFrameSeconds = 2;
}  // namespace

PowerPlan GetPowerPlan(PowerState const & state)
{
  bool const isHot = state.m_thermal >= Thermal::Serious;
  bool const saves = state.m_isLowPower || isHot;

  PowerPlan plan;
  if (state.m_isActive)
  {
    plan.m_backgroundLocation = true;
    if (state.m_gpsMode == GpsMode::Maximum)
    {
      // Each position, whatever the rest, the battery or the heat.
      plan.m_location = LocationAccuracy::Precise;
      plan.m_distanceFilterMeters = 0;
    }
    else if (state.m_isStationary)
    {
      // Only to see the user leave: the detector wants them farther than its radius.
      plan.m_location = LocationAccuracy::Coarse;
      plan.m_distanceFilterMeters = StationaryDetector::kStillRadiusMeters;
    }
    else if (state.m_gpsMode == GpsMode::Saving)
    {
      plan.m_location = LocationAccuracy::Browse;
      plan.m_distanceFilterMeters = kSavingModeFilterMeters;
    }
    else
    {
      plan.m_location = LocationAccuracy::Precise;
      plan.m_distanceFilterMeters = saves ? kSavingFilterMeters : kPreciseFilterMeters;
    }
  }
  else if (state.m_isVisible)
  {
    plan.m_location = LocationAccuracy::Browse;
    plan.m_distanceFilterMeters = kBrowseFilterMeters;
  }

  plan.m_compass = state.m_isVisible && state.m_isMapShown && !saves;
  plan.m_headingFilterDegrees = plan.m_compass ? kHeadingFilterDegrees : 0;

  plan.m_drawsMap = state.m_isMapShown && (state.m_isVisible || state.m_isAlwaysOn);
  if (!plan.m_drawsMap)
    return plan;
  plan.m_drawsLabels = state.m_isVisible;
  double interval = 0;
  if (!state.m_isVisible)
    interval = kAlwaysOnFrameSeconds;
  if (saves)
    interval = std::max(interval, kSavingFrameSeconds);
  if (state.m_thermal == Thermal::Critical)
    interval = std::max(interval, kCriticalFrameSeconds);
  plan.m_minFrameIntervalSeconds = interval;
  return plan;
}

void StationaryDetector::OnMotion(bool isStill, double timeSeconds)
{
  if (m_isStill != isStill)
  {
    m_isStill = isStill;
    m_stillSince = timeSeconds;
  }
  if (!isStill)
    m_isStationary = false;
  Update(timeSeconds);
}

void StationaryDetector::OnPosition(m2::PointD const & point, double accuracyMeters, double timeSeconds)
{
  if (m_anchor)
  {
    // Coarse positions jump by their accuracy while the user stays.
    double const radius =
        m_isStationary ? std::max(kLeaveRadiusMeters, accuracyMeters) : std::max(kStillRadiusMeters, accuracyMeters);
    if (mercator::DistanceOnEarth(*m_anchor, point) <= radius)
    {
      Update(timeSeconds);
      return;
    }
  }
  m_anchor = point;
  m_anchorSince = timeSeconds;
  m_isStationary = false;
  Update(timeSeconds);
}

void StationaryDetector::Tick(double timeSeconds)
{
  Update(timeSeconds);
}

void StationaryDetector::Reset()
{
  *this = {};
}

void StationaryDetector::Update(double timeSeconds)
{
  if (m_isStationary)
    return;
  m_isStationary = m_isStill == true && m_anchor && timeSeconds - m_stillSince >= kStillSeconds &&
                   timeSeconds - m_anchorSince >= kStillSeconds;
}

std::string DebugPrint(GpsMode mode)
{
  switch (mode)
  {
  case GpsMode::Auto: return "Auto";
  case GpsMode::Maximum: return "Maximum";
  case GpsMode::Saving: return "Saving";
  }
  return "Unknown";
}

std::string DebugPrint(LocationAccuracy accuracy)
{
  switch (accuracy)
  {
  case LocationAccuracy::Off: return "Off";
  case LocationAccuracy::Coarse: return "Coarse";
  case LocationAccuracy::Browse: return "Browse";
  case LocationAccuracy::Precise: return "Precise";
  }
  return "Unknown";
}

std::string DebugPrint(PowerPlan const & plan)
{
  std::ostringstream out;
  out << "PowerPlan [ location: " << DebugPrint(plan.m_location) << ", filter: " << plan.m_distanceFilterMeters
      << ", background: " << plan.m_backgroundLocation << ", compass: " << plan.m_compass
      << ", heading filter: " << plan.m_headingFilterDegrees << ", draws: " << plan.m_drawsMap
      << ", labels: " << plan.m_drawsLabels << ", frame interval: " << plan.m_minFrameIntervalSeconds << " ]";
  return out.str();
}
}  // namespace wearable
