#include "wearable/workout_route.hpp"

#include "wearable/workout_events.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include <algorithm>

namespace wearable
{
namespace
{
// Less accurate positions add their jitter to the distance and zigzags to the way (our choice; Apple's
// sample of a workout route keeps up to 50 m).
double constexpr kMaxAccuracyMeters = 30;
// Faster than these is a position fixed anew, not a way done (our choice: above a sprinter's 12 m/s on
// foot, a descent's 30 m/s by bike).
double constexpr kMaxSpeedOnFootMps = 12;
double constexpr kMaxSpeedCyclingMps = 30;
// Positions in a row after a jump that agree with each other: the user is there, the earlier ones were off.
uint32_t constexpr kJumpConfirmations = 3;
// A jump this much faster than the way of travel is no descent at its edge (our choice).
double constexpr kFarJumpFactor = 1.5;
// Positions closer in time count as a second apart, as fixes come once a second at most.
double constexpr kMinIntervalSeconds = 1;
// A step shorter than this, or than half the accuracy, may be the GPS's jitter standing (V-10).
double constexpr kMinStepMeters = 3;
double constexpr kMinStepAccuracyShare = 0.5;
// Over these positions, and this time at least, the positions of a way get at least this share of their path away;
// the jitter standing does not (our choices: a slow walk with a 1 m error and a jitter of 4 m both counted right in
// simulations).
double constexpr kZigzagSeconds = 10;
size_t constexpr kZigzagPositions = 4;
// The last positions judged alone as well.
size_t constexpr kZigzagTail = 3;
double constexpr kMinStraightness = 0.4;

double GetMaxSpeedOf(routing::VehicleType type)
{
  switch (type)
  {
  case routing::VehicleType::Bicycle: return kMaxSpeedCyclingMps;
  // The watches record on foot and by bicycle only.
  case routing::VehicleType::Car:
  case routing::VehicleType::Pedestrian:
  case routing::VehicleType::Transit:
  case routing::VehicleType::Count: return kMaxSpeedOnFootMps;
  }
  return kMaxSpeedOnFootMps;
}
}  // namespace

double GetPositionSpeed(routing::VehicleType type)
{
  return GetMaxSpeedOf(type);
}

GapSpeedBounds GetGapSpeedBounds(routing::VehicleType type)
{
  return type == routing::VehicleType::Bicycle ? GapSpeedBounds{15, 20} : GapSpeedBounds{3, 6};
}

size_t GetResumeIndex(std::vector<ms::LatLon> const & line, double passedMeters, ms::LatLon const & user)
{
  // The window's least length (our choice: some 10 min of a walk after the kill).
  double constexpr kMinWindowMeters = 1000;
  if (line.size() < 2)
    return 0;
  size_t from = 0;
  double fromMeters = 0;
  double meters = 0;
  for (size_t i = 1; i < line.size() && meters < passedMeters; ++i)
  {
    meters += ms::DistanceOnEarth(line[i - 1], line[i]);
    if (meters <= passedMeters)
    {
      from = i;
      fromMeters = meters;
    }
  }
  // Near enough to be where the user is, beyond the GPS's error (our choice).
  double constexpr kNearMeters = 25;
  double const window = std::max(kMinWindowMeters, 2 * ms::DistanceOnEarth(line[from], user));
  size_t best = from;
  double bestDistance = ms::DistanceOnEarth(line[from], user);
  meters = fromMeters;
  for (size_t i = from + 1; i < line.size() && bestDistance > kNearMeters; ++i)
  {
    meters += ms::DistanceOnEarth(line[i - 1], line[i]);
    if (meters > fromMeters + window)
      break;
    if (double const distance = ms::DistanceOnEarth(line[i], user); distance < bestDistance)
    {
      best = i;
      bestDistance = distance;
    }
  }
  return std::min(best, line.size() - 2);
}

std::vector<ms::LatLon> GetResumeLine(std::vector<ms::LatLon> const & line, double passedMeters,
                                      ms::LatLon const & user)
{
  if (line.size() < 2)
    return line;
  size_t const index = GetResumeIndex(line, passedMeters, user);
  m2::PointD const point = mercator::FromLatLon(user);
  auto const closest = [&](size_t i)
  {
    return m2::ParametrizedSegment<m2::PointD>(mercator::FromLatLon(line[i]), mercator::FromLatLon(line[i + 1]))
        .ClosestPointTo(point);
  };
  // On the way to the vertex (from the one before) or past it: the nearer of the two segments around it.
  size_t segment = index;
  m2::PointD entry = closest(index);
  if (index > 0)
  {
    m2::PointD const before = closest(index - 1);
    if (mercator::DistanceOnEarth(point, before) < mercator::DistanceOnEarth(point, entry))
    {
      segment = index - 1;
      entry = before;
    }
  }
  // The entry on a vertex is that vertex, not a point twice.
  size_t next = segment + 1;
  if (next + 1 < line.size() && mercator::DistanceOnEarth(entry, mercator::FromLatLon(line[next])) < 1)
    ++next;
  std::vector<ms::LatLon> rest = {mercator::ToLatLon(entry)};
  rest.insert(rest.end(), line.begin() + next, line.end());
  return rest;
}

ResumeCourse GetResumeCourse(std::vector<ms::LatLon> const & line, bool byRoads, bool waitsForRoute,
                             double passedMeters, ms::LatLon const & user)
{
  ResumeCourse course;
  course.m_byRoads = byRoads;
  if (byRoads)
  {
    if (waitsForRoute && !line.empty())
      course.m_start = line.front();
    return course;
  }
  course.m_hasApproach = waitsForRoute;
  course.m_line = waitsForRoute ? line : GetResumeLine(line, passedMeters, user);
  return course;
}

WorkoutRouteFilter::WorkoutRouteFilter(routing::VehicleType type)
  : m_maxSpeedMps(GetMaxSpeedOf(type))
  , m_gapSpeedMps(GetGapSpeedBounds(type).m_max)
  , m_stopSpeedMps(workout_events::GetStopSpeed(type == routing::VehicleType::Bicycle))
{}

// static
bool WorkoutRouteFilter::IsReachable(Fix const & from, Fix const & to, double maxSpeedMps)
{
  double const seconds = std::max(to.m_time - from.m_time, kMinIntervalSeconds);
  return mercator::DistanceOnEarth(from.m_point, to.m_point) <= maxSpeedMps * seconds;
}

void WorkoutRouteFilter::ClearRecent()
{
  m_recent.clear();
  m_recentPath = 0;
}

bool WorkoutRouteFilter::IsJitter() const
{
  if (m_recent.size() < 3)
    return false;
  double const away = mercator::DistanceOnEarth(m_recent.front().m_point, m_recent.back().m_point);
  if (away < kMinStraightness * m_recentPath)
    return true;
  // The last positions alone too: a long straight way before a stop would hide its jitter over the whole window.
  if (m_recent.size() <= kZigzagTail)
    return false;
  size_t const first = m_recent.size() - kZigzagTail;
  double path = 0;
  for (size_t i = first; i + 1 < m_recent.size(); ++i)
    path += mercator::DistanceOnEarth(m_recent[i].m_point, m_recent[i + 1].m_point);
  return mercator::DistanceOnEarth(m_recent[first].m_point, m_recent.back().m_point) < kMinStraightness * path;
}

// static
bool WorkoutRouteFilter::IsAccurate(location::GpsInfo const & info)
{
  return info.m_horizontalAccuracy >= 0 && info.m_horizontalAccuracy <= kMaxAccuracyMeters;
}

bool WorkoutRouteFilter::Add(location::GpsInfo const & info, bool paused, double trustedSpeed)
{
  m_lastAddedMeters = 0;
  m_confirmedJump.reset();
  if (paused || !IsAccurate(info))
    return false;
  Fix const fix{mercator::FromLatLon(info.m_latitude, info.m_longitude), info.m_timestamp};
  if (!m_last)
  {
    m_last = fix;
    m_startsStretch = true;
    ClearRecent();
    m_recent.push_back(fix);
    return true;
  }
  // A repeated or late position.
  if (fix.m_time <= m_last->m_time || (!m_recent.empty() && fix.m_time <= m_recent.back().m_time))
    return false;
  // After a jump the time alone does not make its positions reachable: 80 m are within 12 m/s 7 s later, before
  // enough positions 5 m apart have confirmed them (run report wearos-2, P2-2). Nor does the time stood, no position
  // kept, make a jump from there.
  bool const isReachable = IsReachable(*m_last, fix, m_jump && m_isFarJump ? m_gapSpeedMps : m_maxSpeedMps) &&
                           (m_jump || m_recent.empty() || IsReachable(m_recent.back(), fix, m_maxSpeedMps));
  if (isReachable)
  {
    if (!m_recent.empty())
      m_recentPath += mercator::DistanceOnEarth(m_recent.back().m_point, fix.m_point);
    m_recent.push_back(fix);
    while (m_recent.size() > kZigzagPositions && m_recent[1].m_time <= fix.m_time - kZigzagSeconds)
    {
      m_recentPath -= mercator::DistanceOnEarth(m_recent[0].m_point, m_recent[1].m_point);
      m_recent.pop_front();
    }
    double const meters = mercator::DistanceOnEarth(m_last->m_point, fix.m_point);
    // The GPS's own speed first: the motion's word comes late at a stop (Wear OS's "still" 30-45 s on).
    bool const isSurelyMoving = trustedSpeed >= 0 ? trustedSpeed >= m_stopSpeedMps : m_isStill == false;
    bool const isStill = !isSurelyMoving && m_isStill == true;
    if (meters < std::max(kMinStepMeters, kMinStepAccuracyShare * info.m_horizontalAccuracy) ||
        (!isSurelyMoving && (isStill || IsJitter())))
      return false;
    // Across a gap of the GPS the straight line, unless faster than the workout goes (a subway, a bus): then none.
    double const seconds = fix.m_time - m_last->m_time;
    // A held way is judged whole, as a vehicle or not.
    m_lastAddedMeters = !m_isHolding && seconds >= kGapSeconds && meters > m_gapSpeedMps * seconds ? 0 : meters;
    (m_isHolding ? m_heldMeters : m_distanceMeters) += m_lastAddedMeters;
    m_startsStretch = m_lastAddedMeters == 0;
    m_last = fix;
    m_jump.reset();
    m_jumpCount = 0;
    return true;
  }
  // A jump: kept only once the next positions agree with it.
  if (m_jump && IsReachable(*m_jump, fix, m_maxSpeedMps))
  {
    ++m_jumpCount;
  }
  else
  {
    m_jumpCount = 1;
    m_jumpStart = fix;
    m_seenBeforeJump = m_recent.empty() ? m_last->m_time : m_recent.back().m_time;
    m_isFarJump = !IsReachable(m_recent.empty() ? *m_last : m_recent.back(), fix, kFarJumpFactor * m_maxSpeedMps);
  }
  m_jump = fix;
  if (m_jumpCount < kJumpConfirmations)
    return false;
  // The way since the jump was done, and its time counted: only the jump is not.
  m_confirmedJump = m_jumpStart;
  m_lastAddedMeters = mercator::DistanceOnEarth(m_jumpStart->m_point, fix.m_point);
  (m_isHolding ? m_heldMeters : m_distanceMeters) += m_lastAddedMeters;
  m_last = fix;
  m_startsStretch = false;
  m_jump.reset();
  m_jumpCount = 0;
  ClearRecent();
  m_recent.push_back(fix);
  return true;
}

void WorkoutRouteFilter::Hold(double fromMeters)
{
  fromMeters = std::min(fromMeters, m_distanceMeters);
  m_heldMeters = m_distanceMeters - fromMeters;
  m_distanceMeters = fromMeters;
  m_isHolding = true;
}

void WorkoutRouteFilter::Release()
{
  m_distanceMeters += m_heldMeters;
  m_heldMeters = 0;
  m_isHolding = false;
}

void WorkoutRouteFilter::DropHeld()
{
  m_heldMeters = 0;
  m_isHolding = false;
}

std::optional<WorkoutRouteFilter::WayFromLast> WorkoutRouteFilter::GetWayFromLast(m2::PointD const & point) const
{
  if (!m_last)
    return {};
  return WayFromLast{mercator::DistanceOnEarth(m_last->m_point, point), m_last->m_time};
}

bool WorkoutRouteFilter::Resume(location::GpsInfo const & info, double awayMeters)
{
  m_jump.reset();
  m_jumpCount = 0;
  m_confirmedJump.reset();
  ClearRecent();
  Fix const fix{mercator::FromLatLon(info.m_latitude, info.m_longitude), info.m_timestamp};
  bool const isKept = IsAccurate(info);
  // The way from the stop as the kept positions draw it, so that the track's length is the distance (run report W3);
  // none without a last position or a way, and the track starts a stretch there.
  m_lastAddedMeters = isKept && m_last && awayMeters > 0 ? mercator::DistanceOnEarth(m_last->m_point, fix.m_point) : 0;
  m_distanceMeters += m_lastAddedMeters;
  m_startsStretch = m_lastAddedMeters == 0;
  if (!isKept)
  {
    m_last.reset();
    return false;
  }
  m_last = fix;
  m_recent.push_back(*m_last);
  return true;
}

void WorkoutRouteFilter::Restart()
{
  m_last.reset();
  m_confirmedJump.reset();
  ClearRecent();
  m_jump.reset();
  m_jumpCount = 0;
  m_lastAddedMeters = 0;
}
}  // namespace wearable
