#include "wearable/scale_ring.hpp"

#include "platform/distance.hpp"
#include "platform/locale.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"

#include "base/assert.hpp"
#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace wearable
{
namespace
{
using platform::Distance;

// Of the screen's smaller side, the ring's diameter.
double constexpr kMaxShare = 0.8;
// Below it the shown ring gives way to a larger one. That is up to 2.5 times larger (2.6 from feet to miles), so it
// comes well under kMaxShare, where it would give way back.
double constexpr kMinShare = 0.28;

double constexpr kHoldSeconds = 1.5;
double constexpr kFadeSeconds = 0.4;

double constexpr kMetersInKilometer = 1000;
// From 0.5 miles on in miles.
double constexpr kMaxFeet = 2000;
double constexpr kMinMiles = 0.5;
// Kilometers or miles: more than any screen shows.
double constexpr kMaxHighUnits = 2000;

struct Radius
{
  double m_value;
  Distance::Units m_units;

  double GetMeters() const { return Distance(m_value, m_units).To(Distance::Units::Meters).GetDistance(); }
};

Radius GetFirst(measurement_utils::Units units)
{
  return {1, units == measurement_utils::Units::Metric ? Distance::Units::Meters : Distance::Units::Feet};
}

// 1, 2, 5, 10…: after 2, 20 or 200 2.5 times larger, after the others twice.
Radius GetNext(Radius const & radius)
{
  if (radius.m_units == Distance::Units::Feet && radius.m_value == kMaxFeet)
    return {kMinMiles, Distance::Units::Miles};
  double leading = radius.m_value;
  while (leading >= 10)
    leading /= 10;
  double const value = radius.m_value * (leading == 2 ? 2.5 : 2);
  if (radius.m_units == Distance::Units::Meters && value == kMetersInKilometer)
    return {1, Distance::Units::Kilometers};
  return {value, radius.m_units};
}

bool IsLast(Radius const & radius)
{
  return Distance(radius.m_value, radius.m_units).IsHighUnits() && radius.m_value == kMaxHighUnits;
}

// Not Distance's own text: it writes "1.0 km".
std::string GetText(Radius const & radius)
{
  return measurement_utils::ToStringPrecision(radius.m_value, radius.m_value < 1 ? 1 : 0) +
         platform::kNarrowNonBreakingSpace + Distance(radius.m_value, radius.m_units).GetUnitsString();
}
}  // namespace

double GetMetersPerPixel(double lat, double zoom, double tileSizePx)
{
  double const maxLat = mercator::YToLat(mercator::Bounds::kMaxY);
  double const parallel =
      2 * std::numbers::pi * ms::kEarthRadiusMeters * std::cos(math::DegToRad(std::clamp(lat, -maxLat, maxLat)));
  return parallel / (tileSizePx * std::exp2(zoom));
}

ScaleRing GetScaleRing(double metersPerPx, double smallerSidePx, measurement_utils::Units units, double shownMeters)
{
  ASSERT_GREATER(metersPerPx, 0, ());
  ASSERT_GREATER(smallerSidePx, 0, ());
  double const sideMeters = metersPerPx * smallerSidePx;
  auto const share = [&](double meters) { return 2 * meters / sideMeters; };

  Radius radius = GetFirst(units);
  while (!IsLast(radius))
  {
    double const meters = radius.GetMeters();
    // One of other units is never met here.
    if (meters == shownMeters && share(meters) >= kMinShare && share(meters) <= kMaxShare)
      break;
    auto const next = GetNext(radius);
    if (share(next.GetMeters()) > kMaxShare)
      break;
    radius = next;
  }
  return {radius.GetMeters(), GetText(radius)};
}

void ScaleRingFader::Aim()
{
  m_leftSeconds = kHoldSeconds + kFadeSeconds;
}

void ScaleRingFader::Step(double seconds)
{
  m_leftSeconds = std::max(m_leftSeconds - seconds, 0.0);
}

double ScaleRingFader::Get() const
{
  return std::min(m_leftSeconds / kFadeSeconds, 1.0);
}
}  // namespace wearable
