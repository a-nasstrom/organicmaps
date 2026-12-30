#include "wearable/position_heading.hpp"

#include "geometry/distance_on_sphere.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace wearable
{
namespace
{
// Two samples in a row off the mean by the turn's angle are a turn, one is noise.
int constexpr kTurnSamples = 2;
// The drawn direction is within this of where it goes: no more steps are worth drawing.
double constexpr kSettledDegrees = 1;
// The means are stepped by this at most, so that a turn starts within a step of its sample.
double constexpr kStepSeconds = 0.02;
// Longer silences are not stepped through: the means are where they go after twenty of their times.
double constexpr kMaxAdvanceSeconds = 30;
// The course of the last positions: beyond their noise (their accuracy, at least ten meters), fresh for 20 s.
double constexpr kMinDerivedMeters = 10;
double constexpr kDerivedLifetimeSeconds = 20;
// Two steps of the last positions the same way within this are a way walked; a jump and its way back are not.
double constexpr kSameWayDegrees = 45;
// A new way (PositionHeading::FindNewWay) is told from the noise of standing by the positions of this time, and at
// least so many of them with a sparse distance filter (our choices from here on, checked on simulated noise:
// PositionHeading_StandingNoise, PositionHeading_TurnBackByPositions).
double constexpr kMotionSeconds = 30;
size_t constexpr kMinTurnFixes = 5;
size_t constexpr kMinSetOffFixes = 4;
// So many times nearer to the positions than standing is, each position's own error taken as so many meters at least.
double constexpr kTurnBackEvidence = 5;
double constexpr kTurnBackMinError = 0.5;
double constexpr kSetOffEvidence = 8;
double constexpr kSetOffMinError = 1;
double constexpr kBendStepSeconds = 0.5;
// Turned back: farther than this off the way before (hairpins too), as fast as it within these shares, so far already.
double constexpr kTurnedBackDegrees = 135;
double constexpr kMinTurnSpeedShare = 0.6;
double constexpr kMaxTurnSpeedShare = 1.6;
double constexpr kTurnedBackMeters = 8;
// Set off from a stop: as fast and as far already.
double constexpr kSetOffSpeed = 0.7;
double constexpr kSetOffMeters = 10;
// Standing: slower than this share of the speed before for sure, by at least so many positions, each off by so many
// meters at least.
double constexpr kStandingSpeedShare = 0.25;
double constexpr kMinStandingFixes = 4;
double constexpr kStandingMinError = 0.5;
double constexpr kStandingErrors = 3;
// So many times the time a position is due in: turned back right before it, the user passes the last one's place again.
double constexpr kSilentStopSteps = 3;
// A step of the positions against the course is beyond so many times their own noise.
double constexpr kStepBackNoises = 5;
// The GPS's own smoothing of its course: that late it tells a turn (our choice).
double constexpr kGpsCourseLagSeconds = 3;
// Within a quarter turn of a way is along it.
double constexpr kAlongDegrees = 90;
// A correction onto the route's line is good within this of its way: at it, half as far off the line (our choice).
double constexpr kStillAlongDegrees = 30;
// Gone this far (or the fix's accuracy when larger) since the route turned, the user has turned with it or not: went
// straight on past the turn when farther than this from the route's new way (our choices).
double constexpr kTurnTakenMeters = 8;
double constexpr kTurnTakenDegrees = 60;
// The route's directions nearer than this are of one way.
double constexpr kOneWayDegrees = 5;

// A value from a platform, negative (not known) when it is not a number.
double Known(double value)
{
  return std::isfinite(value) ? value : -1;
}

double Degrees(double radians)
{
  return radians * 180 / math::pi;
}

double Radians(double degrees)
{
  return degrees * math::pi / 180;
}

// The clockwise angle from one direction to another, in (-180, 180].
template <typename Vector>
double SignedAngle(Vector const & from, Vector const & to)
{
  return Degrees(std::atan2(to.m_east * from.m_north - to.m_north * from.m_east,
                            to.m_north * from.m_north + to.m_east * from.m_east));
}

double DegreesApart(double a, double b)
{
  return std::abs(std::remainder(a - b, 360.0));
}

bool IsAlong(double course, double way)
{
  return DegreesApart(course, way) < kAlongDegrees;
}

// The initial great-circle bearing.
double Bearing(double lat1, double lon1, double lat2, double lon2)
{
  double const phi1 = Radians(lat1);
  double const phi2 = Radians(lat2);
  double const dLon = Radians(lon2 - lon1);
  double const y = std::sin(dLon) * std::cos(phi2);
  double const x = std::cos(phi1) * std::sin(phi2) - std::sin(phi1) * std::cos(phi2) * std::cos(dLon);
  return std::fmod(Degrees(std::atan2(y, x)) + 360, 360);
}

// Meters and seconds from the last position.
struct LocalPoint
{
  double m_east = 0;
  double m_north = 0;
  double m_seconds = 0;
};

struct Velocity
{
  double m_east = 0;
  double m_north = 0;

  double GetSpeed() const { return std::hypot(m_east, m_north); }
  double GetCourse() const { return Degrees(std::atan2(m_east, m_north)); }
};

// An even straight way up to a bend and another one from it, or standing before or after it, by the least squares.
struct WayFit
{
  LocalPoint m_bend;
  Velocity m_before;
  Velocity m_after;
  // Of the positions' distances from it.
  double m_squares = 0;
};

WayFit FitWay(std::vector<LocalPoint> const & points, double bendSeconds, bool isGoingBefore, bool isGoingAfter)
{
  // position = bend + before * min(t, 0) + after * max(t, 0): the normal equations of the terms in use, east and north
  // on the right.
  size_t constexpr kTerms = 3;
  std::array<bool, kTerms> const isUsed = {true, isGoingBefore, isGoingAfter};
  std::array<std::array<double, kTerms + 2>, kTerms> rows{};
  double squares = 0;
  for (auto const & p : points)
  {
    double const t = p.m_seconds - bendSeconds;
    std::array<double, kTerms> const terms = {1, std::min(t, 0.0), std::max(t, 0.0)};
    for (size_t i = 0; i < kTerms; ++i)
    {
      for (size_t j = 0; j < kTerms; ++j)
        rows[i][j] += terms[i] * terms[j];
      rows[i][kTerms] += terms[i] * p.m_east;
      rows[i][kTerms + 1] += terms[i] * p.m_north;
    }
    squares += p.m_east * p.m_east + p.m_north * p.m_north;
  }
  auto const sums = rows;
  // No positions on a side of the bend: its way is none.
  double constexpr kRidge = 1e-6;
  for (size_t i = 0; i < kTerms; ++i)
  {
    if (!isUsed[i])
      continue;
    rows[i][i] += kRidge;
    for (size_t other = 0; other < kTerms; ++other)
    {
      if (other == i || !isUsed[other])
        continue;
      double const share = rows[other][i] / rows[i][i];
      for (size_t j = 0; j < rows[i].size(); ++j)
        rows[other][j] -= share * rows[i][j];
    }
  }
  std::array<Velocity, kTerms> solved;
  for (size_t i = 0; i < kTerms; ++i)
  {
    if (!isUsed[i])
      continue;
    solved[i] = {rows[i][kTerms] / rows[i][i], rows[i][kTerms + 1] / rows[i][i]};
    squares -= solved[i].m_east * sums[i][kTerms] + solved[i].m_north * sums[i][kTerms + 1];
  }
  return {{solved[0].m_east, solved[0].m_north, bendSeconds}, solved[1], solved[2], std::max(squares, 0.0)};
}

// The even way of the positions added, by the least squares.
struct EvenWay
{
  void Add(LocalPoint const & p)
  {
    m_count += 1;
    m_seconds += p.m_seconds;
    m_secondsSquares += p.m_seconds * p.m_seconds;
    m_sum.m_east += p.m_east;
    m_sum.m_north += p.m_north;
    m_products.m_east += p.m_seconds * p.m_east;
    m_products.m_north += p.m_seconds * p.m_north;
    m_squares += p.m_east * p.m_east + p.m_north * p.m_north;
  }

  double GetSpread() const { return m_secondsSquares - m_seconds * m_seconds / m_count; }

  double GetSpeed() const
  {
    if (m_count < 2)
      return 0;
    return std::hypot(m_products.m_east - m_seconds * m_sum.m_east / m_count,
                      m_products.m_north - m_seconds * m_sum.m_north / m_count) /
           GetSpread();
  }

  // By how far the positions are off it.
  double GetSpeedError() const
  {
    double const speed = GetSpeed();
    double const sums = m_sum.m_east * m_sum.m_east + m_sum.m_north * m_sum.m_north;
    double const left = std::max(m_squares - sums / m_count - speed * speed * GetSpread(), 0.0);
    return std::max(std::sqrt(left / (2 * m_count - 4)), kStandingMinError) / std::sqrt(GetSpread());
  }

  double m_count = 0;
  double m_seconds = 0;
  double m_secondsSquares = 0;
  Velocity m_sum;
  Velocity m_products;
  double m_squares = 0;
};

bool IsSetOff(WayFit const & motion)
{
  double const speed = motion.m_after.GetSpeed();
  return speed >= kSetOffSpeed && -motion.m_bend.m_seconds * speed >= kSetOffMeters;
}

bool IsTurnBack(WayFit const & motion, double course, double courseSpeed)
{
  auto const isAsFast = [&](double speed)
  { return speed >= kMinTurnSpeedShare * courseSpeed && speed <= kMaxTurnSpeedShare * courseSpeed; };
  double const speed = motion.m_after.GetSpeed();
  double const back = motion.m_after.GetCourse();
  return speed >= kCourseUntrustedSpeed && isAsFast(speed) && isAsFast(motion.m_before.GetSpeed()) &&
         motion.m_bend.m_seconds * speed <= -kTurnedBackMeters &&
         DegreesApart(back, motion.m_before.GetCourse()) >= kTurnedBackDegrees && !IsAlong(back, course);
}

// Whether the positions are clearly nearer to the new way than to the other.
bool IsEvident(WayFit const & motion, WayFit const & other, size_t count, bool isSetOff)
{
  double const times = isSetOff ? kSetOffEvidence : kTurnBackEvidence;
  double const minError = isSetOff ? kSetOffMinError : kTurnBackMinError;
  double const error = count * minError * minError;
  return other.m_squares + error >= times * (motion.m_squares + error);
}
}  // namespace

HeadingMean::Params HeadingMean::Compass()
{
  Params params;
  // The wrist swings some ±30° with each pair of steps (about 0.9 Hz) while walking: a mean of 1.5 s keeps ±3.5° of
  // it, and a magnetometer's noise of 5° at 16 readings a second under 1°.
  params.m_slowSeconds = 1.5;
  // Long enough to halve the swing, short enough to see a turn within a tenth of a second.
  params.m_recentSeconds = 0.25;
  params.m_turnSeconds = 0.15;
  // The recent mean swings within some ±22° at a slow walk's 0.6 Hz: a turn is beyond it. Not by samples: through the
  // heading filter a quick turn comes as one reading.
  params.m_recentTurnDegrees = 30;
  // A smaller look held a second, longer than half a swing even at a slow walk's 0.6 Hz; beyond the power plan's
  // heading filter of 5°, which keeps a reading off by that much without a change.
  params.m_heldDegrees = 8;
  params.m_heldSeconds = 1;
  // The compass tells only its changes (watchOS's heading filter, the power plan's on Wear OS): the last one holds.
  params.m_maxSampleSeconds = kMaxAdvanceSeconds;
  return params;
}

HeadingMean::Params HeadingMean::Course()
{
  Params params;
  // The GPS course of a walk is some ±10° off: a mean of 3 s keeps some ±4° of it.
  params.m_slowSeconds = 3;
  params.m_recentSeconds = 0.5;
  params.m_turnSeconds = 0.3;
  // A junction's turn: two courses in a row beyond it. Not by the recent mean: one wild course moves it that far.
  params.m_sampleTurnDegrees = 30;
  params.m_heldDegrees = 10;
  params.m_heldSeconds = 3;
  // A course is a moment's: rare ones (the power saved, a position each 20 m) count as much as frequent ones.
  params.m_maxSampleSeconds = 1;
  return params;
}

HeadingMean::HeadingMean(Params const & params) : m_params(params) {}

void HeadingMean::Reset()
{
  *this = HeadingMean(m_params);
}

void HeadingMean::Add(double degrees, double seconds)
{
  double const radians = Radians(degrees);
  Vector const sample{std::sin(radians), std::cos(radians)};
  if (!m_hasValue)
  {
    m_hasValue = true;
    m_sample = m_mean = m_recent = sample;
    m_seconds = m_sampleSeconds = seconds;
    return;
  }
  Advance(seconds);
  double const off = SignedAngle(m_mean, sample);
  int const side = off > 0 ? 1 : -1;
  if (std::abs(off) >= m_params.m_sampleTurnDegrees)
  {
    // Around a half turn the side is chance: there the two are near each other.
    bool const isSameTurn = side == m_offSide || std::abs(SignedAngle(m_sample, sample)) < kSameWayDegrees;
    m_offSamples = m_offSamples > 0 && isSameTurn ? m_offSamples + 1 : 1;
    m_offSide = side;
    if (m_offSamples >= kTurnSamples)
      m_turning = true;
  }
  else
  {
    m_offSamples = 0;
  }
  m_sample = sample;
  m_sampleSeconds = m_seconds;
}

void HeadingMean::TurnTo(double degrees, double seconds)
{
  Add(degrees, seconds);
  m_recent = m_sample;
  m_turning = true;
}

void HeadingMean::Advance(double seconds)
{
  if (!m_hasValue || seconds <= m_seconds)
    return;
  double const last = std::min(seconds, m_seconds + kMaxAdvanceSeconds);
  double const live = std::min(last, m_sampleSeconds + m_params.m_maxSampleSeconds);
  // A turn begun goes through: the next course may be ten meters away.
  while (m_seconds < (m_turning ? last : live))
  {
    double const step = std::min(kStepSeconds, (m_turning ? last : live) - m_seconds);
    Step(step);
    m_seconds += step;
  }
  m_seconds = seconds;
}

void HeadingMean::Step(double seconds)
{
  double const recentShare = 1 - std::exp(-seconds / m_params.m_recentSeconds);
  m_recent.m_east += recentShare * (m_sample.m_east - m_recent.m_east);
  m_recent.m_north += recentShare * (m_sample.m_north - m_recent.m_north);

  double const off = SignedAngle(m_mean, m_recent);
  int const side = off > 0 ? 1 : -1;
  if (std::abs(off) >= m_params.m_recentTurnDegrees)
    m_turning = true;
  if (std::abs(off) < m_params.m_heldDegrees)
  {
    m_heldSide = 0;
    m_heldSeconds = 0;
  }
  else if (side == m_heldSide)
  {
    m_heldSeconds += seconds;
    if (m_heldSeconds >= m_params.m_heldSeconds)
      m_turning = true;
  }
  else
  {
    m_heldSide = side;
    m_heldSeconds = seconds;
  }

  if (m_turning && std::abs(off) < kTurnEndDegrees)
  {
    m_turning = false;
    m_offSamples = 0;
    m_heldSide = 0;
    m_heldSeconds = 0;
  }
  if (m_turning)
  {
    // As an angle toward the recent mean: through the turn, not across the circle.
    double const turn = Radians(off * (1 - std::exp(-seconds / m_params.m_turnSeconds)));
    Vector const mean = m_mean;
    m_mean.m_east = mean.m_east * std::cos(turn) + mean.m_north * std::sin(turn);
    m_mean.m_north = mean.m_north * std::cos(turn) - mean.m_east * std::sin(turn);
    return;
  }
  double const share = 1 - std::exp(-seconds / m_params.m_slowSeconds);
  m_mean.m_east += share * (m_sample.m_east - m_mean.m_east);
  m_mean.m_north += share * (m_sample.m_north - m_mean.m_north);
}

std::optional<double> HeadingMean::Get() const
{
  if (!m_hasValue)
    return {};
  return std::fmod(Degrees(std::atan2(m_mean.m_east, m_mean.m_north)) + 360, 360);
}

bool HeadingMean::IsSettled() const
{
  if (!m_hasValue)
    return true;
  if (m_turning)
    return false;
  return m_seconds >= m_sampleSeconds + m_params.m_maxSampleSeconds ||
         std::abs(SignedAngle(m_mean, m_sample)) < kSettledDegrees;
}

PositionHeading::PositionHeading() : m_look(HeadingMean::Compass()), m_course(HeadingMean::Course()) {}

bool PositionHeading::OnCompass(double degrees, double seconds)
{
  if (!std::isfinite(degrees))
    return false;
  if (m_lastCompass && std::abs(std::remainder(degrees - *m_lastCompass, 360.0)) < m_compassFilterDegrees)
    return false;
  m_lastCompass = degrees;
  m_look.Add(degrees, seconds);
  return true;
}

void PositionHeading::StopCompass()
{
  m_look.Reset();
  m_lastCompass.reset();
}

void PositionHeading::SetMoving(std::optional<bool> isMoving, double seconds)
{
  if (isMoving == true && m_isMoving == false)
    m_isStanding = false;
  m_isMoving = isMoving;
  m_seconds = std::max(m_seconds, seconds);
  if (isMoving == false && !m_untrustedSince)
    m_untrustedSince = seconds;
  // The session tells the way set off on now too.
  if (isMoving == true && m_isSetOff && !IsCourseGone(m_seconds))
    m_untrustedSince.reset();
}

void PositionHeading::SetOuting(bool isOuting)
{
  if (isOuting && !m_isOuting)
  {
    m_course.Reset();
    m_isCourseTrusted = false;
    m_isSetOff = false;
    m_isStanding = false;
    m_untrustedSince.reset();
    // Nor by a step begun before it.
    m_anchor.reset();
    m_lastStep.reset();
    m_lastFixes.clear();
    m_routeCourses.clear();
  }
  m_isOuting = isOuting;
}

void PositionHeading::OnFix(double lat, double lon, double accuracy, double course, double speed, double seconds)
{
  if (!std::isfinite(lat) || !std::isfinite(lon))
    return;
  accuracy = Known(accuracy);
  course = Known(course);
  speed = Known(speed);
  m_seconds = std::max(m_seconds, seconds);
  m_fixSpeed = speed;
  m_fixSeconds = seconds;
  Anchor const here{lat, lon, seconds, accuracy};
  m_lastFix = here;
  if (course >= 0 && speed >= 0)
  {
    m_anchor = here;
    m_lastStep.reset();
    m_isStanding = m_isStanding && speed < kCourseUntrustedSpeed;
    m_derivedSpeed = -1;
    // Set off, the way is told by the positions before the session here too, not later than without the GPS's course.
    bool isNewWay = false;
    if (m_isMoving == false)
    {
      KeepFix(here);
      auto const from = FindNewWay();
      isNewWay = from && IsAlong(Bearing(from->m_lat, from->m_lon, lat, lon), course);
    }
    else
    {
      m_lastFixes.clear();
    }
    OnCourse(course, speed, seconds - kGpsCourseLagSeconds, seconds, isNewWay);
    return;
  }
  // The GPS's own speed tells the stop, though without a course.
  if (speed >= 0 && speed < kCourseUntrustedSpeed && !m_untrustedSince)
    m_untrustedSince = seconds;
  else if (speed >= kCourseUntrustedSpeed && m_isMoving == true && !m_isStanding && !IsCourseGone(seconds))
    m_untrustedSince.reset();
  KeepFix(here);
  if (!m_anchor)
  {
    m_anchor = here;
    return;
  }
  if (auto const since = speed >= 0 ? std::nullopt : FindStop())
  {
    StandSince(*since);
    m_anchor = here;
    return;
  }
  if (auto const from = FindNewWay())
  {
    double const way = Bearing(from->m_lat, from->m_lon, lat, lon);
    // The next step goes on from here, the same way.
    m_anchor = here;
    m_lastStep = {way, from->m_seconds, seconds};
    m_derivedSpeed = ms::DistanceOnEarth(from->m_lat, from->m_lon, lat, lon) / (seconds - from->m_seconds);
    m_derivedSeconds = seconds;
    // Turned back, the way before it is no more the one to turn from.
    if (m_isMoving == true)
      std::erase_if(m_lastFixes, [&](auto const & fix) { return fix.m_seconds < from->m_seconds; });
    OnCourse(way, speed >= 0 ? speed : m_derivedSpeed, from->m_seconds, seconds, true /* isNewWay */);
    return;
  }
  double const meters = ms::DistanceOnEarth(m_anchor->m_lat, m_anchor->m_lon, lat, lon);
  double const elapsed = seconds - m_anchor->m_seconds;
  if (meters < std::max({kMinDerivedMeters, accuracy, m_anchor->m_accuracy}) || elapsed <= 0)
  {
    if (elapsed > kDerivedLifetimeSeconds)
      m_anchor = here;
    return;
  }
  double const derived = Bearing(m_anchor->m_lat, m_anchor->m_lon, lat, lon);
  // Standing, before the session tells the stop, the noise goes as far.
  if (GetCourse() && !IsAlong(derived, m_lastCourse) && meters < kStepBackNoises * m_noiseMeters)
    return;
  auto const lastStep = std::exchange(m_lastStep, Step{derived, m_anchor->m_seconds, seconds});
  bool const isSameWay = lastStep && lastStep->m_seconds == m_anchor->m_seconds &&
                         std::abs(std::remainder(derived - lastStep->m_course, 360.0)) <= kSameWayDegrees;
  m_anchor = here;
  if (!isSameWay)
    return;
  // Slow ones too: whether the course is trusted is told by its speed, the GPS's own when it has one.
  m_derivedSpeed = meters / elapsed;
  m_derivedSeconds = seconds;
  // Both steps: two courses in a row the same way are a turn already, not a third one 10 m later.
  double const trustedSpeed = speed >= 0 ? speed : m_derivedSpeed;
  OnCourse(lastStep->m_course, trustedSpeed, lastStep->m_fromSeconds, seconds);
  OnCourse(derived, trustedSpeed, lastStep->m_fromSeconds, seconds);
}

void PositionHeading::KeepFix(Anchor const & fix)
{
  // One older too: with a distance filter the user stood where it is until the next one.
  while (m_lastFixes.size() > kMinTurnFixes && fix.m_seconds - m_lastFixes[1].m_seconds > kMotionSeconds)
    m_lastFixes.erase(m_lastFixes.begin());
  m_lastFixes.push_back(fix);
}

std::optional<PositionHeading::Anchor> PositionHeading::FindNewWay()
{
  m_noiseMeters = 0;
  bool const isSetOff = m_isMoving == false || m_isStanding;
  // Only a way known is turned back from, and moving for sure.
  if (!isSetOff && (m_isMoving != true || !GetCourse()))
    return {};

  Anchor const & here = m_lastFixes.back();
  double const metersPerDegree = Radians(ms::kEarthRadiusMeters);
  double const metersPerLon = metersPerDegree * std::cos(Radians(here.m_lat));
  std::vector<LocalPoint> points;
  for (size_t i = 0; i < m_lastFixes.size(); ++i)
  {
    // Setting off, the way before the stop is no part of it.
    if (isSetOff && i + 1 < m_lastFixes.size() && here.m_seconds - m_lastFixes[i + 1].m_seconds > kMotionSeconds)
      continue;
    auto const & fix = m_lastFixes[i];
    points.push_back({(fix.m_lon - here.m_lon) * metersPerLon, (fix.m_lat - here.m_lat) * metersPerDegree,
                      fix.m_seconds - here.m_seconds});
  }
  if (points.size() < (isSetOff ? kMinSetOffFixes : 3))
    return {};

  // The best of each kind over the bends: a new way against standing all the time, or since some time.
  std::optional<WayFit> standing;
  std::optional<WayFit> any;
  std::optional<WayFit> newWay;
  auto const better = [](std::optional<WayFit> & best, WayFit const & motion)
  {
    if (!best || motion.m_squares < best->m_squares)
      best = motion;
  };
  for (double bend = std::max(points.front().m_seconds, -kCourseLifetimeSeconds); bend <= 0; bend += kBendStepSeconds)
  {
    if (!isSetOff || !standing)
      better(standing, FitWay(points, bend, !isSetOff, false /* isGoingAfter */));
    auto const motion = FitWay(points, bend, !isSetOff, true /* isGoingAfter */);
    better(any, motion);
    if (isSetOff ? IsSetOff(motion) : IsTurnBack(motion, m_lastCourse, m_lastCourseSpeed))
      better(newWay, motion);
  }
  if (!isSetOff && points.size() >= kMinTurnFixes)
    m_noiseMeters = std::sqrt(std::min(standing->m_squares, any->m_squares) / (2 * points.size() - 4));
  if (!newWay || !IsEvident(*newWay, *standing, points.size(), isSetOff))
    return {};
  return Anchor{here.m_lat + newWay->m_bend.m_north / metersPerDegree,
                here.m_lon + newWay->m_bend.m_east / metersPerLon, here.m_seconds + newWay->m_bend.m_seconds,
                here.m_accuracy};
}

std::optional<double> PositionHeading::FindStop() const
{
  if (m_isStanding || !GetCourse())
    return {};
  Anchor const & here = m_lastFixes.back();
  double const metersPerDegree = Radians(ms::kEarthRadiusMeters);
  double const metersPerLon = metersPerDegree * std::cos(Radians(here.m_lat));
  EvenWay sinceThen;
  EvenWay latest;
  auto latestFrom = m_lastFixes.rbegin();
  for (auto fix = m_lastFixes.rbegin(); fix != m_lastFixes.rend(); ++fix)
  {
    double const seconds = here.m_seconds - fix->m_seconds;
    if (seconds > kMotionSeconds)
      break;
    auto const add = [&](EvenWay & way, Anchor const & a)
    {
      way.Add({(a.m_lon - here.m_lon) * metersPerLon, (a.m_lat - here.m_lat) * metersPerDegree,
               a.m_seconds - here.m_seconds});
    };
    add(sinceThen, *fix);
    // Its later half: turned back or set off again is no standing.
    for (; here.m_seconds - latestFrom->m_seconds <= seconds / 2; ++latestFrom)
      add(latest, *latestFrom);
    if (seconds < kHeldCourseSeconds || sinceThen.m_count < kMinStandingFixes)
      continue;
    if (sinceThen.GetSpeed() + kStandingErrors * sinceThen.GetSpeedError() < kStandingSpeedShare * m_lastCourseSpeed &&
        latest.GetSpeed() < 2 * kStandingSpeedShare * m_lastCourseSpeed)
    {
      return fix->m_seconds;
    }
  }
  return {};
}

std::optional<double> PositionHeading::GetSilentStop(double seconds) const
{
  if (m_isStanding || m_distanceFilterMeters <= 0 || !m_course.Get() || m_lastCourseSpeed <= 0)
    return {};
  double const due = m_distanceFilterMeters / m_lastCourseSpeed;
  // The stop was before the next position, somewhere.
  double const stop = m_lastFix.m_seconds + due / 2;
  if (seconds < std::max(stop + kHeldCourseSeconds, m_lastFix.m_seconds + kSilentStopSteps * due))
    return {};
  return stop;
}

void PositionHeading::StandSince(double since)
{
  m_isStanding = true;
  m_untrustedSince = std::min(since, m_untrustedSince.value_or(since));
  // The way before the stop is no part of the next one.
  while (m_lastFixes.size() > 1 && m_lastFixes[1].m_seconds <= since)
    m_lastFixes.erase(m_lastFixes.begin());
  m_lastStep.reset();
}

void PositionHeading::OnCourse(double course, double speed, double fromSeconds, double seconds, bool isNewWay)
{
  if (speed >= kCourseUntrustedSpeed)
    m_lastWay = course;
  if (m_isMoving)
    m_isCourseTrusted = ((*m_isMoving && !m_isStanding) || isNewWay) && speed >= kCourseUntrustedSpeed;
  else if (speed >= kCourseTrustedSpeed)
    m_isCourseTrusted = true;
  else if (speed >= 0 && speed < kCourseUntrustedSpeed)
    m_isCourseTrusted = false;

  if (!m_isCourseTrusted)
  {
    if (!m_untrustedSince)
      m_untrustedSince = seconds;
    return;
  }
  // A course gone is not turned from: the new one is taken as it is.
  if (IsCourseGone(seconds))
    m_course.Reset();
  m_untrustedSince.reset();
  m_trustedSeconds = seconds;
  m_isSetOff = isNewWay && m_isMoving == false;
  m_isStanding = false;
  bool const isTurn = isNewWay && !IsAlong(course, m_lastCourse);
  m_lastCourse = course;
  m_lastCourseSpeed = speed;
  m_courseFromSeconds = fromSeconds;
  if (isTurn)
    m_course.TurnTo(course, seconds);
  else
    m_course.Add(course, seconds);
}

bool PositionHeading::IsCourseGone(double seconds) const
{
  // Set off, the session still tells the stop, and a position now and then does not tell the way.
  double const heldSeconds = m_isSetOff ? kDerivedLifetimeSeconds : kHeldCourseSeconds;
  if (m_untrustedSince && seconds - *m_untrustedSince > heldSeconds)
    return true;
  return m_course.Get() && seconds - m_trustedSeconds > kCourseLifetimeSeconds;
}

std::optional<double> PositionHeading::GetCourse() const
{
  if (IsCourseGone(m_seconds))
    return {};
  return m_course.Get();
}

double PositionHeading::GetWayCourse(double routeCourse)
{
  double const course = GetCourse().value_or(-1);
  if (course < 0)
  {
    m_routeCourses.clear();
    return course;
  }
  // Still turning to a new course, the mean is of the old one.
  if (IsAlong(course, m_lastCourse))
    std::erase_if(m_routeCourses, [&](auto const & c) { return c.m_seconds < m_courseFromSeconds; });
  bool const wasAlong = std::any_of(m_routeCourses.begin(), m_routeCourses.end(),
                                    [&](auto const & c) { return IsAlong(course, c.m_course); });
  if (routeCourse < 0)
  {
    if (!wasAlong || IsTurnPassed())
      return course;
    // Off the route right after its turn: the way it went last is newer than the course, or than its mean, still
    // turning.
    double const latest = m_routeCourses.back().m_course;
    bool const isNewer =
        m_routeCourses.size() > 1 || DegreesApart(latest, m_lastCourse) < DegreesApart(course, m_lastCourse);
    return isNewer ? latest : course;
  }
  // The mean still turning to a way along the route is not of it any more, though across it halfway.
  bool const isTurningAlong = m_course.IsTurning() && IsAlong(m_lastCourse, routeCourse);
  if (!wasAlong && !isTurningAlong && !IsAlong(course, routeCourse))
    return course;
  if (m_routeCourses.empty() || DegreesApart(m_routeCourses.back().m_fromCourse, routeCourse) > kOneWayDegrees)
    m_routeCourses.push_back({routeCourse, routeCourse, m_seconds, m_lastFix});
  m_routeCourses.back().m_course = routeCourse;
  m_routeCourses.back().m_seconds = m_seconds;
  return IsTurnPassed() ? course : routeCourse;
}

bool PositionHeading::IsStillAlong(double routeCourse) const
{
  if (routeCourse < 0)
    return false;
  auto const course = GetCourse();
  return !course || DegreesApart(*course, routeCourse) <= kStillAlongDegrees;
}

bool PositionHeading::IsTurnPassed() const
{
  auto const & way = m_routeCourses.back();
  double const meters = ms::DistanceOnEarth(way.m_from.m_lat, way.m_from.m_lon, m_lastFix.m_lat, m_lastFix.m_lon);
  return meters >= std::max({kTurnTakenMeters, way.m_from.m_accuracy, m_lastFix.m_accuracy}) &&
         DegreesApart(Bearing(way.m_from.m_lat, way.m_from.m_lon, m_lastFix.m_lat, m_lastFix.m_lon), way.m_fromCourse) >
             kTurnTakenDegrees;
}

void PositionHeading::Advance(double seconds)
{
  m_seconds = std::max(m_seconds, seconds);
  if (auto const since = GetSilentStop(m_seconds))
    StandSince(*since);
  m_look.Advance(seconds);
  m_course.Advance(seconds);
}

double PositionHeading::GetSpeed() const
{
  if (m_fixSpeed >= 0)
    return m_fixSpeed;
  if (m_derivedSpeed >= 0 && m_fixSeconds - m_derivedSeconds < kDerivedLifetimeSeconds)
    return m_derivedSpeed;
  return -1;
}

MapTurn GetMapTurn(bool isOuting, bool isHeadingUp)
{
  if (!isHeadingUp)
    return MapTurn::NorthUp;
  return isOuting ? MapTurn::AlongWay : MapTurn::AlongCompass;
}

bool MayTurnMap(bool isOuting, bool usesCompass)
{
  return isOuting || usesCompass;
}

double TurnMap(MapTurn turn, double current, double wayCourse, double look, bool force)
{
  double target = -1;
  switch (turn)
  {
  case MapTurn::NorthUp: return 0;
  case MapTurn::AlongCompass: target = look >= 0 ? look : wayCourse; break;
  case MapTurn::AlongWay: target = wayCourse >= 0 ? wayCourse : look; break;
  }
  if (target < 0)
    return current;
  target = std::fmod(target, 360);
  if (force || std::abs(std::remainder(target - current, 360.0)) >= kMapTurnDegrees)
    return target;
  return current;
}

bool IsMapTurned(MapTurn turn, bool wasTurned, double wayCourse, double look)
{
  return turn != MapTurn::NorthUp && (wasTurned || wayCourse >= 0 || look >= 0);
}

int GetCompassSide(double north, int shownSide)
{
  double constexpr kSideDegrees = 360.0 / kCompassSides;
  if (shownSide >= 0 && std::abs(std::remainder(-north - shownSide * kSideDegrees, 360.0)) <=
                            kSideDegrees / 2 + kCompassSideMarginDegrees)
  {
    return shownSide;
  }
  // Of [-180, 180]: the south from either end.
  auto const side = static_cast<int>(std::lround(std::remainder(-north, 360.0) / kSideDegrees));
  return (side + kCompassSides) % kCompassSides;
}

int GetCompassTurn(double north, int shownTurn)
{
  if (shownTurn >= 0 && std::abs(std::remainder(north - shownTurn, 360.0)) < kCompassStepDegrees)
    return shownTurn;
  auto const steps = static_cast<int>(std::lround(std::remainder(north, 360.0) / kCompassStepDegrees));
  return (steps * kCompassStepDegrees + 360) % 360;
}
}  // namespace wearable
