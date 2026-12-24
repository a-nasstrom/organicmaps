#include "wearable/position_heading.hpp"

#include "geometry/distance_on_sphere.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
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
// Turned back: the way of the last positions is farther than this off the course (our choices from here on, checked on
// simulated noise: PositionHeading_TurnBackNoise). Hairpins too.
double constexpr kTurnedBackDegrees = 120;
// It is walked, not jumped: for this long at least, and each position within this share of the way from where an even
// walk would be then.
double constexpr kTurnedBackSeconds = 4;
double constexpr kTurnedBackMaxOffShare = 0.25;
// The GPS's own smoothing of its course: that late it tells a turn (our choice).
double constexpr kGpsCourseLagSeconds = 3;
// Within a quarter turn of a way is along it.
double constexpr kAlongDegrees = 90;
// Gone this far (or the fix's accuracy when larger) since the route turned, the user has turned with it or not: went
// straight on past the turn when farther than this from the route's new way (our choices).
double constexpr kTurnTakenMeters = 8;
double constexpr kTurnTakenDegrees = 60;
// The route's directions nearer than this are of one way.
double constexpr kOneWayDegrees = 5;

// Not NaN nor infinite, told by the bits: -ffast-math lets std::isnan fold to false (review 8).
bool IsFinite(double value)
{
  return ((std::bit_cast<uint64_t>(value) >> 52) & 0x7ff) != 0x7ff;
}

// A value from a platform, negative (not known) when it is not a number.
double Known(double value)
{
  return IsFinite(value) ? value : -1;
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

void PositionHeading::OnCompass(double degrees, double seconds)
{
  if (!IsFinite(degrees))
    return;
  if (m_lastCompass && std::abs(std::remainder(degrees - *m_lastCompass, 360.0)) < m_compassFilterDegrees)
    return;
  m_lastCompass = degrees;
  m_look.Add(degrees, seconds);
}

void PositionHeading::StopCompass()
{
  m_look.Reset();
  m_lastCompass.reset();
}

void PositionHeading::SetMoving(std::optional<bool> isMoving, double seconds)
{
  m_isMoving = isMoving;
  m_seconds = std::max(m_seconds, seconds);
  if (isMoving == false && !m_untrustedSince)
    m_untrustedSince = seconds;
}

void PositionHeading::SetOuting(bool isOuting)
{
  if (isOuting && !m_isOuting)
  {
    m_course.Reset();
    m_isCourseTrusted = false;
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
  if (!IsFinite(lat) || !IsFinite(lon))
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
    m_lastFixes.clear();
    m_derivedSpeed = -1;
    OnCourse(course, speed, seconds - kGpsCourseLagSeconds, seconds);
    return;
  }
  std::erase_if(m_lastFixes, [&](auto const & fix) { return seconds - fix.m_seconds > kDerivedLifetimeSeconds; });
  m_lastFixes.push_back(here);
  if (!m_anchor)
  {
    m_anchor = here;
    return;
  }
  if (auto const turn = FindTurnBack())
  {
    double const back = Bearing(turn->m_lat, turn->m_lon, lat, lon);
    // The next step goes on from here, the same way.
    m_anchor = here;
    m_lastStep = {back, turn->m_seconds, seconds};
    m_derivedSpeed = ms::DistanceOnEarth(turn->m_lat, turn->m_lon, lat, lon) / (seconds - turn->m_seconds);
    m_derivedSeconds = seconds;
    OnCourse(back, speed >= 0 ? speed : m_derivedSpeed, turn->m_seconds, seconds, true /* isTurn */);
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

std::optional<PositionHeading::Anchor> PositionHeading::FindTurnBack() const
{
  // Only a way known is turned back from, and moving for sure: standing, the noise wanders as far.
  if (m_isMoving != true || !GetCourse())
    return {};
  // The last position so far away, beyond both errors, and so long ago: the turn's soon after it. Before that it is one
  // of the way there, and from it the way is not even.
  Anchor const & here = m_lastFixes.back();
  auto const meters = [&here](Anchor const & fix)
  { return ms::DistanceOnEarth(fix.m_lat, fix.m_lon, here.m_lat, here.m_lon); };
  auto const last = std::find_if(m_lastFixes.rbegin(), m_lastFixes.rend(), [&](auto const & fix)
  {
    return here.m_seconds - fix.m_seconds >= kTurnedBackSeconds &&
           meters(fix) >= std::max(kMinDerivedMeters, fix.m_accuracy + here.m_accuracy);
  });
  if (last == m_lastFixes.rend())
    return {};
  auto const from = std::prev(last.base());
  double const back = Bearing(from->m_lat, from->m_lon, here.m_lat, here.m_lon);
  if (DegreesApart(back, m_lastCourse) < kTurnedBackDegrees)
    return {};

  double const total = meters(*from);
  double const duration = here.m_seconds - from->m_seconds;
  bool const isEven = std::all_of(from, m_lastFixes.end(), [&](auto const & fix)
  {
    double const share = (fix.m_seconds - from->m_seconds) / duration;
    ms::LatLon const even(std::lerp(from->m_lat, here.m_lat, share), std::lerp(from->m_lon, here.m_lon, share));
    return ms::DistanceOnEarth(even, {fix.m_lat, fix.m_lon}) <= kTurnedBackMaxOffShare * total;
  });
  if (!isEven)
    return {};
  return *from;
}

void PositionHeading::OnCourse(double course, double speed, double fromSeconds, double seconds, bool isTurn)
{
  if (m_isMoving)
    m_isCourseTrusted = *m_isMoving && speed >= kCourseUntrustedSpeed;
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
  m_lastCourse = course;
  m_courseFromSeconds = fromSeconds;
  if (isTurn)
    m_course.TurnTo(course, seconds);
  else
    m_course.Add(course, seconds);
}

bool PositionHeading::IsCourseGone(double seconds) const
{
  if (m_untrustedSince && seconds - *m_untrustedSince > kHeldCourseSeconds)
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
}  // namespace wearable
