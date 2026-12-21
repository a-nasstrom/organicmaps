#include "wearable/elevation_profile.hpp"

#include "routing/route.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>

namespace wearable
{
namespace
{
// The phone's ElevationInfo::kDefThresholdMWM.
geometry::Altitude constexpr kAscentThresholdMeters = 5;

struct Sample
{
  double m_distance;
  geometry::Altitude m_altitude;
};

ElevationProfile MakeProfile(std::vector<Sample> const & samples, size_t maxPoints)
{
  ASSERT_GREATER_OR_EQUAL(maxPoints, 2, ());
  ElevationProfile profile;
  // Maps without heights give the default height everywhere.
  bool const hasHeights = std::any_of(samples.begin(), samples.end(), [](Sample const & s)
  { return s.m_altitude != geometry::kDefaultAltitudeMeters; });
  if (samples.size() < 2 || !hasHeights)
    return profile;

  // As ElevationInfo::CalculateAltitudesInfo: the filtered totals, the raw ones for a flat line.
  uint32_t ascentRaw = 0, descentRaw = 0;
  geometry::Altitude previous = samples.front().m_altitude;
  geometry::Altitude reference = previous;
  profile.m_minAltitude = profile.m_maxAltitude = previous;
  // The climb up to each sample, filtered and raw: the raw one for a line flat within the noise, as the totals.
  std::vector<double> cumFiltered, cumRaw;
  cumFiltered.reserve(samples.size());
  cumRaw.reserve(samples.size());
  for (auto const & sample : samples)
  {
    geometry::Altitude const altitude = sample.m_altitude;
    profile.m_minAltitude = std::min(profile.m_minAltitude, altitude);
    profile.m_maxAltitude = std::max(profile.m_maxAltitude, altitude);
    int const raw = altitude - previous;
    (raw > 0 ? ascentRaw : descentRaw) += std::abs(raw);
    previous = altitude;
    int const filtered = altitude - reference;
    if (std::abs(filtered) > kAscentThresholdMeters)
    {
      (filtered > 0 ? profile.m_ascentMeters : profile.m_descentMeters) += std::abs(filtered);
      reference = altitude;
    }
    cumFiltered.push_back(profile.m_ascentMeters);
    cumRaw.push_back(ascentRaw);
  }
  bool const isFlat = profile.m_ascentMeters == 0 && profile.m_descentMeters == 0;
  if (isFlat)
  {
    profile.m_ascentMeters = ascentRaw;
    profile.m_descentMeters = descentRaw;
  }
  auto const & cum = isFlat ? cumRaw : cumFiltered;

  // The chart at even steps of distance.
  double const length = samples.back().m_distance - samples.front().m_distance;
  size_t const count = length > 0 ? std::min(maxPoints, samples.size()) : 1;
  profile.m_distancesMeters.reserve(count);
  profile.m_altitudes.reserve(count);
  profile.m_cumAscentMeters.reserve(count);
  size_t i = 1;
  for (size_t point = 0; point < count; ++point)
  {
    double const distance =
        count == 1 ? samples.front().m_distance
                   : samples.front().m_distance + length * static_cast<double>(point) / static_cast<double>(count - 1);
    while (i + 1 < samples.size() && samples[i].m_distance < distance)
      ++i;
    Sample const & from = samples[i - 1];
    Sample const & to = samples[i];
    double const span = to.m_distance - from.m_distance;
    double const t = span > 0 ? std::clamp((distance - from.m_distance) / span, 0.0, 1.0) : 1.0;
    profile.m_distancesMeters.push_back(distance);
    profile.m_altitudes.push_back(
        static_cast<geometry::Altitude>(std::lround(std::lerp(from.m_altitude, to.m_altitude, t))));
    profile.m_cumAscentMeters.push_back(std::lerp(cum[i - 1], cum[i], t));
  }
  return profile;
}
}  // namespace

ElevationProfile MakeElevationProfile(std::vector<geometry::PointWithAltitude> const & line, size_t maxPoints)
{
  std::vector<Sample> samples;
  samples.reserve(line.size());
  double distance = 0;
  for (size_t i = 0; i < line.size(); ++i)
  {
    if (i > 0)
      distance += mercator::DistanceOnEarth(line[i - 1].GetPoint(), line[i].GetPoint());
    if (line[i].GetAltitude() != geometry::kInvalidAltitude)
      samples.push_back({distance, line[i].GetAltitude()});
  }
  return MakeProfile(samples, maxPoints);
}

ElevationProfile MakeElevationProfile(routing::Route const & route, size_t maxPoints, std::vector<bool> const & level)
{
  auto const & segments = route.GetRouteSegments();
  ASSERT(level.empty() || level.size() == segments.size(), (level.size(), segments.size()));
  std::vector<Sample> samples;
  samples.reserve(segments.size());
  for (size_t i = 0; i < segments.size(); ++i)
  {
    auto const & segment = segments[i];
    // A segment's point is its end: within a bridge or a tunnel when the next one is on it too. Its ends
    // stay, the chart and the totals go straight between them.
    if (!level.empty() && level[i] && i + 1 < segments.size() && level[i + 1])
      continue;
    if (segment.GetJunction().GetAltitude() != geometry::kInvalidAltitude)
      samples.push_back({segment.GetDistFromBeginningMeters(), segment.GetJunction().GetAltitude()});
  }
  return MakeProfile(samples, maxPoints);
}

namespace
{
double CumAscentAt(std::vector<double> const & distances, std::vector<double> const & cumAscent, double distance)
{
  auto const it = std::lower_bound(distances.begin(), distances.end(), distance);
  if (it == distances.begin())
    return cumAscent.front();
  if (it == distances.end())
    return cumAscent.back();
  size_t const i = static_cast<size_t>(it - distances.begin());
  double const share = (distance - distances[i - 1]) / std::max(distances[i] - distances[i - 1], 1e-9);
  return std::lerp(cumAscent[i - 1], cumAscent[i], share);
}
}  // namespace

double GetAscentBetween(std::vector<double> const & distances, std::vector<double> const & cumAscent, double from,
                        double to)
{
  ASSERT_EQUAL(distances.size(), cumAscent.size(), ());
  if (distances.empty() || to <= from)
    return 0;
  return CumAscentAt(distances, cumAscent, to) - CumAscentAt(distances, cumAscent, from);
}

double GetAscentLeft(std::vector<double> const & distances, std::vector<double> const & cumAscent, double passed)
{
  ASSERT_EQUAL(distances.size(), cumAscent.size(), ());
  if (distances.empty())
    return 0;
  return cumAscent.back() - CumAscentAt(distances, cumAscent, passed);
}

double GetDistanceAlong(std::vector<geometry::PointWithAltitude> const & line, m2::PointD const & point)
{
  double nearest = std::numeric_limits<double>::max();
  double result = 0;
  double distance = 0;
  for (size_t i = 1; i < line.size(); ++i)
  {
    m2::PointD const & from = line[i - 1].GetPoint();
    m2::ParametrizedSegment<m2::PointD> const segment(from, line[i].GetPoint());
    m2::PointD const projection = segment.ClosestPointTo(point);
    double const squared = projection.SquaredLength(point);
    if (squared < nearest)
    {
      nearest = squared;
      result = distance + mercator::DistanceOnEarth(from, projection);
    }
    distance += mercator::DistanceOnEarth(from, line[i].GetPoint());
  }
  return result;
}
double GetHikingDifficultyRating(double lengthMeters, double ascentMeters)
{
  double constexpr kFeetPerMeter = 3.28084;
  double constexpr kMetersPerMile = 1609.344;
  return std::sqrt(2 * std::max(ascentMeters, 0.0) * kFeetPerMeter * std::max(lengthMeters, 0.0) / kMetersPerMile);
}

namespace
{
// The NPS classes and British Cycling's bands, from grade 2 up.
std::initializer_list<double> constexpr kHikingBounds = {50, 100, 150, 200};
std::initializer_list<double> constexpr kCyclingBounds = {100, 200, 300, 450};

int GetGrade(double value, std::initializer_list<double> bounds)
{
  int grade = 1;
  for (double const bound : bounds)
    grade += value >= bound ? 1 : 0;
  return grade;
}

// From the value to the band of the grade, in widths of the first band.
double GetGradeDistance(double value, int grade, std::initializer_list<double> bounds)
{
  ASSERT(grade >= 1 && grade <= static_cast<int>(bounds.size()) + 1, (grade));
  auto const * bound = bounds.begin();
  double const lower = grade > 1 ? bound[grade - 2] : 0;
  double const upper = grade <= static_cast<int>(bounds.size()) ? bound[grade - 1] : std::numeric_limits<double>::max();
  double const unit = bound[0];
  if (value < lower)
    return (lower - value) / unit;
  return value > upper ? (value - upper) / unit : 0;
}
}  // namespace

int GetHikingSlopeGrade(double grade)
{
  // Tobler's walking speed against its top, at grade -0.05.
  double const share = std::exp(-3.5 * (std::abs(grade + 0.05)));
  int slope = 1;
  for (double const bound : {0.7, 0.5, 0.35, 0.2})
    slope += share < bound ? 1 : 0;
  return slope;
}

int GetCyclingSlopeGrade(double grade)
{
  return GetGrade(grade * 100, {3, 6, 9, 12});
}

int GetHikingGrade(double lengthMeters, double ascentMeters)
{
  return GetGrade(GetHikingDifficultyRating(lengthMeters, ascentMeters), kHikingBounds);
}

double GetHikingGradeDistance(double lengthMeters, double ascentMeters, int grade)
{
  return GetGradeDistance(GetHikingDifficultyRating(lengthMeters, ascentMeters), grade, kHikingBounds);
}

double GetCyclingDifficultyScore(double lengthMeters, double ascentMeters)
{
  return std::max(lengthMeters, 0.0) / 1000 * std::max(ascentMeters, 0.0) / 1000;
}

int GetCyclingGrade(double lengthMeters, double ascentMeters)
{
  return GetGrade(GetCyclingDifficultyScore(lengthMeters, ascentMeters), kCyclingBounds);
}

double GetCyclingGradeDistance(double lengthMeters, double ascentMeters, int grade)
{
  return GetGradeDistance(GetCyclingDifficultyScore(lengthMeters, ascentMeters), grade, kCyclingBounds);
}

}  // namespace wearable
