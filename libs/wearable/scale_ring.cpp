#include "wearable/scale_ring.hpp"

#include "platform/distance.hpp"
#include "platform/locale.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"
#include "geometry/rect_intersect.hpp"

#include "base/assert.hpp"
#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

namespace wearable
{
namespace
{
using platform::Distance;

// The ring's diameter, of the room around its center: on the smallest watches it goes between the buttons at the rim,
// the open + and - too.
double constexpr kShare = 0.52;

// Of the screen's smaller side, the least room around the center: a position that glides back to its place may be at
// the very edge, or off the screen.
double constexpr kMinRoomShare = 0.3;

size_t constexpr kLinePoints = 72;
// Right of and below the center, away from an arrow that looks up; clockwise from the right.
double constexpr kTextDegrees = 45;
// The text keeps this far off the controls and the screen's sides, off its top and bottom as a mark does, for the
// rounded corners, and off the position's mark around the center.
double constexpr kTextGapPoints = 4;
double constexpr kMarkReachPoints = 12;
// The line ends this far from the text.
double constexpr kLineGapPoints = 2;

double constexpr kHoldSeconds = 1.5;
double constexpr kFadeSeconds = 0.4;

double constexpr kMetersInKilometer = 1000;
// From here on in miles.
double constexpr kMinMiles = 0.5;

// By two digits, and how many of them are after the point.
std::pair<double, int> RoundToTwoDigits(double value)
{
  int const digits = static_cast<int>(std::floor(std::log10(value)));
  double const step = std::pow(10, digits - 1);
  double const rounded = std::round(value / step) * step;
  // 9.96 is 10.
  bool const isLonger = rounded >= std::pow(10, digits + 1);
  return {rounded, std::max(1 - digits - (isLonger ? 1 : 0), 0)};
}

std::string GetText(double meters, measurement_utils::Units units)
{
  bool const isMetric = units == measurement_utils::Units::Metric;
  auto const getValue = [&](Distance::Units unit)
  { return RoundToTwoDigits(Distance(meters, Distance::Units::Meters).To(unit).GetDistance()); };
  auto unit = isMetric ? Distance::Units::Meters : Distance::Units::Feet;
  auto value = getValue(unit);
  auto const larger = isMetric ? Distance::Units::Kilometers : Distance::Units::Miles;
  if (isMetric ? value.first >= kMetersInKilometer : getValue(larger).first >= kMinMiles)
  {
    unit = larger;
    value = getValue(unit);
  }
  return measurement_utils::ToStringPrecision(value.first, value.second) + platform::kNarrowNonBreakingSpace +
         Distance(value.first, unit).GetUnitsString();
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

m2::RectD GetBox(m2::PointD const & middle, m2::PointD const & size)
{
  return {middle - size / 2, middle + size / 2};
}

m2::PointD GetTextPlace(std::vector<m2::PointD> const & line, m2::PointD const & center, m2::PointD const & textSize,
                        screen::Screen const & screen)
{
  auto const getPlace = [&](m2::PointD const & point)
  {
    m2::PointD place = point;
    m2::PointD const step = (point - center).Normalize() * screen.m_pxPerPoint;
    while (!screen::IsNameClearOf(center, kMarkReachPoints * screen.m_pxPerPoint, GetBox(place, textSize)))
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
      if (fits(GetBox(place, textSize)))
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

// The closed line of these points without its part in the box.
std::vector<m2::PointD> Interrupt(std::vector<m2::PointD> const & line, m2::RectD const & box)
{
  size_t const count = line.size();
  auto const clip = [&](size_t i) -> std::optional<std::pair<m2::PointD, m2::PointD>>
  {
    m2::PointD from = line[i % count], to = line[(i + 1) % count];
    if (!m2::Intersect(box, from, to))
      return {};
    return std::pair(from, to);
  };
  // The last segment in the box, the next one is out of it.
  size_t last = 0;
  while (last < count && !(clip(last) && !clip(last + 1)))
    ++last;
  std::vector<m2::PointD> rest;
  if (last == count)
  {
    // Not in it, or, the ring as small as the text, all in it.
    if (!clip(0))
    {
      rest = line;
      rest.push_back(line.front());
    }
    return rest;
  }
  rest.push_back(clip(last)->second);
  for (size_t i = last + 1;; ++i)
  {
    rest.push_back(line[i % count]);
    if (auto const next = clip(i))
    {
      rest.push_back(next->first);
      return rest;
    }
  }
}
}  // namespace

double GetMetersPerPixel(double lat, double zoom, double tileSizePx)
{
  double const maxLat = mercator::YToLat(mercator::Bounds::kMaxY);
  double const parallel =
      2 * std::numbers::pi * ms::kEarthRadiusMeters * std::cos(math::DegToRad(std::clamp(lat, -maxLat, maxLat)));
  return parallel / (tileSizePx * std::exp2(zoom));
}

ScaleRing GetScaleRing(double metersPerPx, double sidePx, measurement_utils::Units units)
{
  ASSERT_GREATER(metersPerPx, 0, ());
  ASSERT_GREATER(sidePx, 0, ());
  double const radius = kShare * sidePx / 2;
  return {radius, GetText(metersPerPx * radius, units)};
}

ScaleRingShape GetScaleRingShape(m2::PointD const & center, double radiusPx, Tilt const & tilt,
                                 m2::PointD const & anchor, m2::PointD const & textSize, screen::Screen const & screen)
{
  std::vector<m2::PointD> line;
  line.reserve(kLinePoints + 1);
  m2::PointD const ground = tilt.Unproject(center - anchor);
  for (size_t i = 0; i < kLinePoints; ++i)
  {
    double const angle = math::DegToRad(kTextDegrees + i * 360.0 / kLinePoints);
    line.push_back(anchor + tilt.Project(ground + m2::PointD(std::cos(angle), std::sin(angle)) * radiusPx));
  }
  auto const text = GetTextPlace(line, center, textSize, screen);
  double const gap = kLineGapPoints * screen.m_pxPerPoint;
  return {Interrupt(line, m2::Inflate(GetBox(text, textSize), gap, gap)), text};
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
