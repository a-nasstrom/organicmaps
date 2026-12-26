#include "wearable/position_mark.hpp"

#include "platform/location.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>

namespace wearable
{
namespace
{
double constexpr kDotRadius = 6;
double constexpr kArrowSize = 9;
// The tip is the same arrow, smaller: about half the dot.
double constexpr kTipSize = 4;
// Between the edges of the dot and of the tip.
double constexpr kTipGap = 1;
// Below the arrow's middle, of its size.
double constexpr kArrowFoot = 0.8;

double constexpr kGrowSeconds = 0.35;
double constexpr kTurnSeconds = 0.12;
double constexpr kTurnedDegrees = 0.5;

// The arrow has the circle from the first until the second again, not to blink between them (the owner's choice, some
// 20 m, 2026-12-26).
double constexpr kPoorAccuracyMeters = 20;
double constexpr kGoodAccuracyMeters = 16;
// Smaller changes of the accuracy are not seen: a fix each second would redraw the map for them.
double constexpr kAccuracyChange = 0.1;
// Of the screen's shorter side.
double constexpr kMaxAccuracyRadius = 0.42;
}  // namespace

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

double GetAccuracyRadius(double radius, double width, double height)
{
  return std::min(radius, std::min(width, height) * kMaxAccuracyRadius);
}

void PositionMarker::Aim(bool isOuting, double wayCourse, double heading, double lastWay, bool isMapTurned)
{
  auto const normalized = [](double angle) { return angle < 0 ? -1.0 : std::fmod(angle, 360.0); };
  if (!isOuting)
    m_outingCourse = -1;
  else if (wayCourse >= 0)
    m_outingCourse = normalized(wayCourse);
  m_isOuting = isOuting;
  bool const isByCompass = m_outingCourse < 0 || (isMapTurned && wayCourse < 0 && heading >= 0);
  m_target = isByCompass ? normalized(heading) : m_outingCourse;
  if (m_isOuting && m_target < 0)
    m_target = normalized(lastWay);
  // The first direction does not turn from anywhere.
  if (m_angle < 0)
    m_angle = m_target;
}

void PositionMarker::Step(double seconds)
{
  double const growth = seconds / kGrowSeconds;
  m_growth = IsArrow() ? std::min(m_growth + growth, 1.0) : std::max(m_growth - growth, 0.0);
  if (m_target < 0)
  {
    // The arrow shrinks where it pointed, then the dot is alone.
    if (m_growth == 0)
      m_angle = -1;
    return;
  }
  double const left = std::remainder(m_target - m_angle, 360.0);
  double const turned = m_angle + left * (1 - std::exp(-seconds / kTurnSeconds));
  m_angle = std::abs(left) <= kTurnedDegrees ? m_target : std::fmod(turned + 360.0, 360.0);
}

bool PositionMarker::SetAccuracy(double meters, double seconds)
{
  if (seconds < m_accuracySeconds)
    return false;
  m_accuracySeconds = seconds;
  meters = std::max(meters, 0.0);
  bool const isPoor = meters > (m_isAccuracyPoor ? kGoodAccuracyMeters : kPoorAccuracyMeters);
  if (isPoor == m_isAccuracyPoor && std::abs(meters - m_accuracyMeters) <= m_accuracyMeters * kAccuracyChange)
    return false;
  m_isAccuracyPoor = isPoor;
  m_accuracyMeters = meters;
  return true;
}

bool PositionMarker::IsSettled() const
{
  return m_angle == m_target && m_growth == (IsArrow() ? 1.0 : 0.0);
}

PositionMark PositionMarker::Get(View view) const
{
  // White reads on the light map by nothing thinner; the dark edges are hairlines, as the neon views' reference.
  double const edge = view == View::Light ? 1.5 : 0.5;
  // Slow at both ends.
  double const share = m_growth * m_growth * (3 - 2 * m_growth);
  PositionMark mark;
  mark.m_edge = edge;
  mark.m_dotRadius = kDotRadius * (1 - share);
  mark.m_hasAccuracy = m_growth == 0 || m_isAccuracyPoor;
  if (m_angle < 0)
    return mark;
  mark.m_angle = m_angle;
  mark.m_arrowSize = std::lerp(kTipSize, kArrowSize, share);
  mark.m_arrowOffset = (kDotRadius + 2 * edge + kTipGap + kTipSize * kArrowFoot) * (1 - share);
  return mark;
}
}  // namespace wearable
