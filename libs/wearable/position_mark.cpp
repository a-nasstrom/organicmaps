#include "wearable/position_mark.hpp"

#include "platform/location.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>

namespace wearable
{
PositionTracker::PositionTracker(bool bicycle) : m_bicycle(bicycle)
{
  Reset();
}

void PositionTracker::Reset()
{
  auto const vehicle = m_bicycle ? routing::VehicleType::Bicycle : routing::VehicleType::Pedestrian;
  m_route.emplace(vehicle);
  m_route->SetMotion(m_isStill);
  m_quality.emplace(vehicle, m_distanceFilterMeters);
  if (m_isResting)
    m_quality->SetPlan(m_distanceFilterMeters, m_isResting, 0);
  m_quality->SetMotion(m_isStill);
}

void PositionTracker::SetBicycle(bool bicycle)
{
  if (bicycle == m_bicycle)
    return;
  m_bicycle = bicycle;
  Reset();
}

void PositionTracker::SetPlan(double distanceFilterMeters, bool isResting, double seconds)
{
  m_distanceFilterMeters = distanceFilterMeters;
  m_isResting = isResting;
  m_quality->SetPlan(distanceFilterMeters, isResting, seconds);
}

void PositionTracker::SetMotion(std::optional<bool> isStill)
{
  m_isStill = isStill;
  m_route->SetMotion(isStill);
  m_quality->SetMotion(isStill);
}

void PositionTracker::OnFix(double lat, double lon, double seconds, double accuracy, std::optional<double> speed,
                            std::optional<double> speedAccuracy)
{
  Tick(seconds);
  location::GpsInfo info;
  info.m_latitude = lat;
  info.m_longitude = lon;
  info.m_timestamp = seconds;
  info.m_horizontalAccuracy = accuracy;
  m_route->Add(info, false /* paused */, PositionQuality::GetTrustedSpeed(speed, speedAccuracy).value_or(-1));
  m_quality->OnFix(mercator::FromLatLon(lat, lon), seconds, accuracy, speed, speedAccuracy,
                   m_route->GetDistanceMeters());
}

void PositionTracker::Tick(double seconds)
{
  m_quality->Tick(seconds);
}

PositionMark GetPositionMark(View view, bool isMoving, bool isNavigating, double wayCourse, double heading)
{
  auto const normalized = [](double angle) { return angle < 0 ? -1.0 : std::fmod(angle, 360.0); };
  if (isMoving && isNavigating && wayCourse >= 0)
    return {HasPlainMarks(view) ? PositionMark::Kind::PlainArrow : PositionMark::Kind::WayArrow, normalized(wayCourse)};
  return {PositionMark::Kind::Dot, normalized(heading)};
}

std::string DebugPrint(PositionMark::Kind kind)
{
  switch (kind)
  {
  case PositionMark::Kind::Dot: return "Dot";
  case PositionMark::Kind::WayArrow: return "WayArrow";
  case PositionMark::Kind::PlainArrow: return "PlainArrow";
  }
  UNREACHABLE();
}

double GetWayCourse(double course, double routeCourse)
{
  if (course < 0 || routeCourse < 0)
    return course;
  double const difference = std::abs(std::remainder(course - routeCourse, 360.0));
  return difference < 90 ? routeCourse : course;
}
}  // namespace wearable
