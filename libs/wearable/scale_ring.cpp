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
#include <optional>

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

// Of the screen's smaller side, the least room around the center: a position that glides back to its place may be at
// the very edge, or off the screen.
double constexpr kMinRoomShare = 0.3;

size_t constexpr kLinePoints = 48;
// Right of and below the center, away from an arrow that looks up.
double constexpr kTextDegrees = 135;
// The text keeps this far off the controls and the screen's sides, off its top and bottom as a mark does, for the
// rounded corners, and off the position's mark around the center.
double constexpr kTextGapPoints = 4;
double constexpr kMarkReachPoints = 12;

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

bool IsTextWhole(m2::RectD const & text, screen::Screen const & screen)
{
  double const corner = screen::kMarkMarginPoints * screen.m_pxPerPoint;
  if (text.minY() < screen.m_rect.minY() + corner || text.maxY() > screen.m_rect.maxY() - corner)
    return false;
  m2::PointD const size(screen.m_rect.SizeX(), screen.m_rect.SizeY());
  auto const span = screen::GetFreeSpan(size, screen.m_isRound, 0 /* panelPx */, text.minY(), text.maxY());
  double const gap = kTextGapPoints * screen.m_pxPerPoint;
  return text.minX() >= span.x + gap && text.maxX() <= span.y - gap;
}

bool IsTextClear(m2::RectD const & text, screen::Screen const & screen)
{
  double const gap = kTextGapPoints * screen.m_pxPerPoint;
  return std::ranges::none_of(screen.m_controls, [&](m2::RectD const & control)
  { return !control.IsEmptyInterior() && control.IsIntersect(m2::Inflate(text, gap, gap)); });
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

std::vector<ms::LatLon> GetScaleRingLine(ms::LatLon const & center, double meters, double mapHeading)
{
  // The points this far along the great circles from the center.
  double const angle = meters / ms::kEarthRadiusMeters;
  double const lat = math::DegToRad(center.m_lat);
  std::vector<ms::LatLon> line;
  line.reserve(kLinePoints);
  for (size_t i = 0; i < kLinePoints; ++i)
  {
    double const azimuth = math::DegToRad(mapHeading + kTextDegrees + i * 360.0 / kLinePoints);
    double const sinLat = std::sin(lat) * std::cos(angle) + std::cos(lat) * std::sin(angle) * std::cos(azimuth);
    double const lon =
        std::atan2(std::sin(azimuth) * std::sin(angle) * std::cos(lat), std::cos(angle) - std::sin(lat) * sinLat);
    line.emplace_back(math::RadToDeg(std::asin(sinLat)), center.m_lon + math::RadToDeg(lon));
  }
  return line;
}

m2::PointD GetScaleRingTextPlace(std::vector<m2::PointD> const & line, m2::PointD const & center,
                                 m2::PointD const & textSize, screen::Screen const & screen)
{
  ASSERT(!line.empty(), ());
  auto const getBox = [&](m2::PointD const & middle)
  { return m2::RectD(middle - textSize / 2, middle + textSize / 2); };
  auto const getPlace = [&](m2::PointD const & point)
  {
    m2::PointD place = point;
    // At the map's edge by a pole the points beyond it are at the center.
    m2::PointD const out = point.EqualDxDy(center, 1e-3) ? m2::PointD(1, 1) : point - center;
    m2::PointD const step = out.Normalize() * screen.m_pxPerPoint;
    while (!screen::IsNameClearOf(center, kMarkReachPoints * screen.m_pxPerPoint, getBox(place)))
      place += step;
    return place;
  };
  // Of the points as near the first one, the lower one.
  auto const find = [&](auto const & fits) -> std::optional<m2::PointD>
  {
    for (size_t i = 0; i < line.size(); ++i)
    {
      size_t const step = (i + 1) / 2;
      auto const place = getPlace(line[i % 2 == 1 ? step : (line.size() - step) % line.size()]);
      if (fits(getBox(place)))
        return place;
    }
    return {};
  };
  if (auto const place =
          find([&](m2::RectD const & box) { return IsTextWhole(box, screen) && IsTextClear(box, screen); }))
    return *place;
  // Over a control rather than not on the screen.
  if (auto const place = find([&](m2::RectD const & box) { return IsTextWhole(box, screen); }))
    return *place;
  return getPlace(line.front());
}

ScaleRingRoom GetScaleRingRoom(m2::PointD const & sizePx, bool isRound, double panelWidth,
                               std::optional<m2::PointD> const & followed)
{
  // In the middle as the position is when it is not low.
  auto const middle = screen::GetFollowedAnchor(sizePx, isRound, panelWidth, false /* isLow */);
  m2::PointD const center = followed.value_or(m2::PointD(middle.x * sizePx.x, middle.y * sizePx.y));
  double const toEdge = isRound ? sizePx.x / 2 - center.Length(sizePx / 2)
                                : std::min({sizePx.x - center.x, center.y, sizePx.y - center.y});
  double const toPanel = center.x - panelWidth * sizePx.x;
  return {center, std::max(2 * std::min(toEdge, toPanel), kMinRoomShare * std::min(sizePx.x, sizePx.y))};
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
