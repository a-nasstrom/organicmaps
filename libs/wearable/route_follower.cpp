#include "wearable/route_follower.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace wearable
{
namespace
{
using routing::turns::TurnItem;

// The destination counts as reached this close.
double constexpr kFinishMeters = 20;
// A stop or the destination is reached this close to it in a straight line, also from another side than the
// route's, as Ferrostar's arrival (our choice of the distance: the GPS's error plus a few steps).
double constexpr kReachedMeters = 25;
// Of a route whose start is this near its end, as a loop, the end counts by the straight line only after
// half the route: not at its start.
double constexpr kLoopMeters = 2 * kReachedMeters;
// A track that passes its end earlier than this before it (a loop or an out-and-back followed from the user, with no
// approach or recovered partway) ends by the straight line only on its last way there, as a loop; nearer (a last
// switchback) a user stepping across is there. Our choice, as Guidance's round.
double constexpr kEndPassedMeters = 300;
// The turn after the next one is told with it when it comes this soon after it, as Valhalla joins two
// maneuvers (13 s), or within the next one's notice.
double constexpr kThenTurnSeconds = 13;
// The first notice is given 35 s before the turn, as Valhalla's early pre-transition, within these
// distances, plus the lead.
double constexpr kApproachingSeconds = 35;
double constexpr kApproachingMinMeters = 200;
double constexpr kApproachingMaxMeters = 2000;
// No first notice for a turn this close when it becomes the next one: the second one comes soon.
double constexpr kApproachingSkipMeters = 170;
// The second notice is given 10 s before the turn, as Valhalla's final one, within these distances. On foot
// at least 30 m (our choice): with the saving GPS a position comes every 20 m, one must fall before the turn.
// By bicycle at least Valhalla's 40 m.
double constexpr kTurnLeadSeconds = 10;
double constexpr kTurnLeadPedestrian[] = {30, 50};
double constexpr kTurnLeadBicycle[] = {40, 250};
// Going against the route: the course this far from the route's direction, this many positions in a row
// (our choice: a U-turn, not a bend of the way or the noise of a course), over this way at least: with a
// position each second three of them are a step or two (as MapLibre Navigation asks the distance to grow,
// OsmAnd a U-turn to last 10 s).
double constexpr kWrongWayDegrees = 135;
uint32_t constexpr kWrongWayPositions = 3;
double constexpr kWrongWayMeters = 20;
// The user turned back along the route, for the arrow and the map only: this far back or the fix's error when larger,
// in at least two positions, so that a few steps back or one position do not turn them (our choice). The way done tells
// it before the course: that one needs three steps of the last positions when the GPS gives none.
double constexpr kGoingBackMeters = 8;
uint32_t constexpr kGoingBackPositions = 2;
// Along a route by the roads the matching goes forward only: a user going back stays matched to the farthest point,
// within the matching's distance of it.
double constexpr kBehindMeters = 50;
// The route's direction is that of the straightest piece of it this long with the user on it, the most centered one of
// about as straight ones (our choice). So it turns at a corner itself, at once, and goes with a bend; a step of the
// line to the side, or a short piece to the road at its start, is a corner only when longer than two thirds of this (10
// m): a shorter one does not turn the arrow and the map across the way and back.
double constexpr kDirectionMeters = 15;
double constexpr kDirectionStepMeters = 0.5;
// The most a piece not centered counts as longer than straight, meters: less than any turn of 25 degrees or more costs.
double constexpr kDirectionAsideMeters = 0.3;
// Off the route for sure: positions not matching it for this long, at least this many (a position every 20 m
// with the saving GPS), as COROS's alert (20 m for 10 s); while moving this far or clearly away (twice the
// matching distance), as the phone counts only positions that moved, so that drift while standing is not
// taken for leaving.
double constexpr kOffRouteSeconds = 10;
uint32_t constexpr kOffRoutePositions = 2;
double constexpr kOffRouteMovedMeters = 10;
// A position this many times the matching distance off the route, and this many times its own error, is no drift: off
// the route at once, also standing there with no position after it (the GPS back at a new place, watchos F7; our
// choice: 80 m on foot, 120 m by bicycle).
double constexpr kFarOffThresholdFactor = 4;
double constexpr kFarOffAccuracyFactor = 3;
// The positions wander in a forest or between buildings, the receiver's speed and course, measured apart from them,
// do not: when less than this share of the way off the route is the user's own by these, the user has not left it. Told
// by them for this long since the last position this near the line: longer, their own error adds up (our choices).
double constexpr kReckonedShare = 0.6;
double constexpr kReckonedSeconds = 75;
double constexpr kReckonedFromMeters = 10;
// A receiver that gives no course: the user goes no faster than this many times the pace along the route by its last
// positions of this time, or than the receiver's speed where it gives that, setting off from a stop than this (on foot,
// by bicycle). In steps of so many seconds, as the noise of shorter ones is more than the way, from the last position
// this near the line. One who goes on along the route less than this share of the pace has left it, whatever the speed
// (our choices, checked on simulated wanders and leavings: GuidanceSimulation_WanderWithoutACourse,
// _LeavingFasterWithoutACourse).
double constexpr kPaceSeconds = 30;
double constexpr kMinPaceSeconds = 10;
double constexpr kMaxPaceShare = 1.2;
double constexpr kMaxSpeedShare = 1.1;
double constexpr kSettingOffMps[] = {1.5, 3.5};
double constexpr kOwnStepSeconds = 5;
double constexpr kOwnStepsFromMeters = 5;
double constexpr kGoesOnShare = 0.5;
// Turned around without a course: this far back, as fast as before within these shares of it, as
// PositionHeading's, each position this near to an even way over this at least (our choices).
double constexpr kBackAtPaceMeters = 12;
double constexpr kMinBackPaceShare = 0.6;
double constexpr kMaxBackPaceShare = 1.4;
double constexpr kEvenWayMeters = 4;
double constexpr kMinEvenWayMeters = 5;
// Slower than this the user stands, and there is no course.
double constexpr kStandingSpeedMps = 0.3;
// Positions less accurate than this tell nothing about being on the route or off it, as OsmAnd's 50 m for
// routing and Ferrostar's accuracy limit.
double constexpr kMaxOffRouteAccuracyMeters = 50;
// Back on the route within this share of the matching distance, not at its edge: the banner does not flicker there
// (our choice between OsmAnd's 0.3 of its alert distance and none). One such position is enough: a walker standing back
// on the route gives no second one with a distance filter (run G4: "off the route 0 m" for 25 s).
double constexpr kBackOnRouteShare = 0.75;
uint32_t constexpr kBackOnRoutePositions = 1;
// The alert of being off the route again after a minute, then after pauses 2.5 times longer each, as OsmAnd's
// voice; the pauses start anew only after a minute back on the route, so that a way along the route's edge
// does not buzz at every step off it.
double constexpr kOffRouteRepeatSeconds = 60;
double constexpr kOffRouteRepeatFactor = 2.5;
// A repeat waits while the user stands (run G8): moved less than this over the last this many seconds (our choice:
// more than the GPS's jitter at rest, less than a slow walk's 16 m).
double constexpr kStandingWindowSeconds = 20;
double constexpr kStandingMeters = 15;
// The point to rejoin the route is not behind the way done by more than this, as OsmAnd rejoins a track; of
// the points ahead, the nearest by its distance plus this share of the route it skips (our choice: 10 m more
// to walk spares 100 m of the route skipped), so that the way back of an out-and-back or a later part of a
// loop is not taken for the way ahead.
double constexpr kRejoinLookBackMeters = 300;
double constexpr kRejoinSkipWeight = 0.1;
// Off the route but this near it, its nearest segment tells the way.
double constexpr kWrongWayNearMeters = 50;
// A track that turns back on itself (an out-and-back's far end) is followed on its way back once this many positions go
// against its way out, when the user went on to within this of the turn: seldom does a position fall just at it, and
// the matching takes the way back for a walk back (watchos run 2, N1). The way back is under the user, as near as the
// way out within this: a hairpin's other leg beside the path is not (our choices).
uint32_t constexpr kTurnedBackPositions = 2;
double constexpr kTurnMissedMeters = 50;
double constexpr kSameWayMeters = 10;
// A turn where the line doubles back, as the track router's U-turn: by the ways this far before and after it.
double constexpr kTurnBackDegrees = 150;
double constexpr kTurnBackWindowMeters = 20;
double constexpr kMinTurnBackWindowMeters = 5;
// Come this near it the user has reached such a turn, and passed it once this much farther from it again (or the GPS's
// error when larger): the way there and the way back are one line, the matching sees no turn (our choices).
double constexpr kTurnBackReachedMeters = 10;
double constexpr kTurnBackPassedMeters = 5;
// A course is taken from the GPS from this speed, from the positions after this way.
double constexpr kMinCourseSpeedMps = 0.7;
double constexpr kCourseStepMeters = 10;
// On foot the position is shown on the route only within the GPS's error, at most this far: a path beside
// the route is a few meters away, the route's line must not hide a wrong turn onto it (our choice; the
// phone moves a walker onto the route within its 20 m matching, Route::MatchLocationToRoute, keeping only the
// walker's direction). By bike within the route's matching threshold, as the phone.
double constexpr kWalkSnapMeters = 10;

double Bearing(m2::PointD const & from, m2::PointD const & to)
{
  double const degrees = std::atan2(to.x - from.x, to.y - from.y) * 180 / M_PI;
  return degrees < 0 ? degrees + 360 : degrees;
}

double AngleBetween(double a, double b)
{
  double const difference = std::fmod(std::abs(a - b), 360.0);
  return difference > 180 ? 360 - difference : difference;
}

// Below this the route's time to the turn tells no speed.
double constexpr kMinTimeToTurnSeconds = 1;

bool IsNoticeable(TurnItem const & turn)
{
  return !turn.IsTurnNone() && !turn.IsTurnReachedYourDestination();
}

// The point of the route this far along it past the vertex, or before it when negative; the route's end when farther.
routing::FollowedPolyline::Iter GetPointFrom(std::vector<m2::PointD> const & points, size_t vertex, double meters)
{
  bool const forward = meters >= 0;
  double left = std::abs(meters);
  size_t i = vertex;
  while (forward ? i + 1 < points.size() : i > 0)
  {
    size_t const next = forward ? i + 1 : i - 1;
    double const length = mercator::DistanceOnEarth(points[i], points[next]);
    if (length >= left && length > 0)
      return {points[i] + (points[next] - points[i]) * (left / length), std::min(i, next)};
    left -= length;
    i = next;
  }
  return {points[i], std::min(i, points.size() - 2)};
}

bool IsTurnBack(std::vector<m2::PointD> const & points, size_t vertex)
{
  if (vertex == 0 || vertex + 1 >= points.size())
    return false;
  auto const & turn = points[vertex];
  auto const before = GetPointFrom(points, vertex, -kTurnBackWindowMeters).m_pt;
  auto const after = GetPointFrom(points, vertex, kTurnBackWindowMeters).m_pt;
  return mercator::DistanceOnEarth(before, turn) >= kMinTurnBackWindowMeters &&
         mercator::DistanceOnEarth(turn, after) >= kMinTurnBackWindowMeters &&
         AngleBetween(Bearing(before, turn), Bearing(turn, after)) >= kTurnBackDegrees;
}

// A walker's turns are only right and left: where the line doubles back, the U-turn of that side.
void SetTurnBack(routing::turns::CarDirection & turn, routing::turns::PedestrianDirection & pedestrianTurn)
{
  using routing::turns::CarDirection, routing::turns::PedestrianDirection;
  if (pedestrianTurn != PedestrianDirection::TurnRight && pedestrianTurn != PedestrianDirection::TurnLeft)
    return;
  turn = pedestrianTurn == PedestrianDirection::TurnRight ? CarDirection::UTurnRight : CarDirection::UTurnLeft;
  pedestrianTurn = PedestrianDirection::None;
}

// Where the route comes within `meters` of the point, meters along it, in order; `isAway`: its beginning is not a pass.
std::vector<double> GetPasses(routing::Route const & route, m2::PointD const & point, double meters, bool isAway)
{
  std::vector<double> passes;
  auto const & points = route.GetPoly().GetPoints();
  auto const & ends = route.GetSegDistanceMeters();
  for (size_t i = 0; i + 1 < points.size(); ++i)
  {
    if (isAway)
    {
      m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(points[i], points[i + 1]).ClosestPointTo(point);
      double const along = (i == 0 ? 0 : ends[i - 1]) + mercator::DistanceOnEarth(points[i], closest);
      if (mercator::DistanceOnEarth(closest, point) <= meters && (passes.empty() || along - passes.back() > 2 * meters))
        passes.push_back(along);
    }
    isAway = mercator::DistanceOnEarth(points[i + 1], point) > meters;
  }
  return passes;
}
}  // namespace

RouteFollower::RouteFollower(std::shared_ptr<routing::Route> route, routing::VehicleType type)
  : m_route(std::move(route))
  , m_type(type)
  , m_matchingThresholdMeters(routing::GetRoutingSettings(type).m_matchingThresholdM)
{
  ASSERT(m_route && m_route->IsValid(), ());
  auto const & points = m_route->GetPoly().GetPoints();
  if (mercator::DistanceOnEarth(points.front(), points.back()) < kLoopMeters)
  {
    double const total = m_route->GetTotalDistanceMeters();
    double lastPassed = 0;
    for (double const back : GetStartReturns(*m_route, kReachedMeters))
      if (back < total - kLoopMeters)
        lastPassed = back;
    m_loopFinishMeters = (lastPassed + total) / 2;
  }
  else if (m_route->IsTrack())
  {
    // By where the track passes its end, not by where the route built along it starts (review 9 P1-A).
    double const total = m_route->GetTotalDistanceMeters();
    for (double const pass : GetPasses(*m_route, points.back(), kReachedMeters, true /* isAway */))
      if (pass < total - kEndPassedMeters)
        m_loopFinishMeters = (pass + total) / 2;
  }
}

std::optional<double> RouteFollower::GetOffRouteCourse() const
{
  return m_offRouteConfirmed ? GetLastCourse() : std::nullopt;
}

std::optional<double> RouteFollower::GetLastCourse() const
{
  return m_lastCourse >= 0 ? std::optional(m_lastCourse) : std::nullopt;
}

double RouteFollower::GetLeadMeters(double speedMps) const
{
  auto const & lead = m_type == routing::VehicleType::Pedestrian ? kTurnLeadPedestrian : kTurnLeadBicycle;
  return std::clamp(kTurnLeadSeconds * speedMps, lead[0], lead[1]);
}

RouteFollower::Notice RouteFollower::GetNotice(TurnItem const & turn, double distanceMeters, double speedMps)
{
  if (!IsNoticeable(turn))
    return Notice::None;
  if (turn.m_index != m_noticeTurn)
  {
    m_noticeTurn = turn.m_index;
    m_approachingGiven = distanceMeters <= kApproachingSkipMeters;
    m_turnGiven = false;
  }
  double const leadMeters = GetLeadMeters(speedMps);
  if (!m_turnGiven && distanceMeters <= leadMeters)
  {
    m_approachingGiven = m_turnGiven = true;
    return Notice::Turn;
  }
  double const approachingMeters =
      std::clamp(kApproachingSeconds * speedMps, kApproachingMinMeters, kApproachingMaxMeters) + leadMeters;
  if (!m_approachingGiven && distanceMeters <= approachingMeters)
  {
    m_approachingGiven = true;
    return Notice::Approaching;
  }
  return Notice::None;
}

double RouteFollower::GetCourse(location::GpsInfo const & info, m2::PointD const & position)
{
  if (info.HasBearing() && info.HasSpeed() && info.m_speed >= kMinCourseSpeedMps)
  {
    m_courseAnchor = position;
    return info.m_bearing;
  }
  if (!m_courseAnchor)
  {
    m_courseAnchor = position;
    return -1;
  }
  if (mercator::DistanceOnEarth(*m_courseAnchor, position) < kCourseStepMeters)
    return -1;
  double const course = Bearing(*m_courseAnchor, position);
  m_courseAnchor = position;
  return course;
}

double RouteFollower::GetDistanceToRoute(m2::PointD const & point, size_t * segment) const
{
  auto const & points = m_route->GetPoly().GetPoints();
  double nearest = std::numeric_limits<double>::max();
  for (size_t i = 1; i < points.size(); ++i)
  {
    m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(points[i - 1], points[i]).ClosestPointTo(point);
    double const distance = mercator::DistanceOnEarth(point, closest);
    if (distance < nearest)
    {
      nearest = distance;
      if (segment)
        *segment = i - 1;
    }
  }
  return nearest;
}

bool RouteFollower::PassedTurnBack(m2::PointD const & position, uint32_t turnIndex, double accuracyMeters)
{
  double const distance = mercator::DistanceOnEarth(position, m_route->GetPoly().GetPoints()[turnIndex]);
  if (!m_turnBack || m_turnBack->first != turnIndex)
    m_turnBack = {turnIndex, distance};
  m_turnBack->second = std::min(m_turnBack->second, distance);
  return m_route->IsTrack() && m_turnBack->second <= kTurnBackReachedMeters &&
         distance >= m_turnBack->second + std::max(kTurnBackPassedMeters, accuracyMeters);
}

std::optional<routing::FollowedPolyline::Iter> RouteFollower::GetWayBack(m2::PointD const & position, double course,
                                                                         double accuracyMeters) const
{
  auto const here = m_route->GetCurrentIter();
  if (!m_route->IsTrack() || !here.IsValid())
    return {};
  auto const & points = m_route->GetPoly().GetPoints();
  auto const & ends = m_route->GetSegDistanceMeters();
  double const hereMeters = m_route->GetCurrentDistanceFromBeginMeters();
  // As far past the turn as the user is now before it, the turn within reach of the last position going on.
  double const turnMeters = m_forwardMeters + std::max(kTurnMissedMeters, m_forwardStepMeters);
  double const lastMeters = 2 * turnMeters - hereMeters;
  double nearest = mercator::DistanceOnEarth(position, here.m_pt) + std::max(kSameWayMeters, accuracyMeters);
  std::optional<routing::FollowedPolyline::Iter> best;
  for (size_t i = here.m_ind + 1; i + 1 < points.size() && ends[i - 1] <= lastMeters; ++i)
  {
    m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(points[i], points[i + 1]).ClosestPointTo(position);
    double const distance = mercator::DistanceOnEarth(position, closest);
    if (distance < nearest && ends[i - 1] + mercator::DistanceOnEarth(points[i], closest) <= lastMeters &&
        AngleBetween(course, Bearing(points[i], points[i + 1])) < 180 - kWrongWayDegrees)
    {
      nearest = distance;
      best = {closest, i};
    }
  }
  return best;
}

m2::PointD RouteFollower::GetRejoinPoint(m2::PointD const & point, double & routeMeters) const
{
  auto const & points = m_route->GetPoly().GetPoints();
  double const passed = m_route->GetCurrentDistanceFromBeginMeters();
  double along = 0;
  double bestCost = std::numeric_limits<double>::max();
  m2::PointD best = points.back();
  routeMeters = m_route->GetTotalDistanceMeters();
  for (size_t i = 1; i < points.size(); ++i)
  {
    double const length = mercator::DistanceOnEarth(points[i - 1], points[i]);
    if (along + length >= passed - kRejoinLookBackMeters)
    {
      m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(points[i - 1], points[i]).ClosestPointTo(point);
      double const at = along + mercator::DistanceOnEarth(points[i - 1], closest);
      double const skipped = std::max(0.0, at - passed);
      double const cost = mercator::DistanceOnEarth(point, closest) + kRejoinSkipWeight * skipped;
      if (cost < bestCost)
      {
        bestCost = cost;
        best = closest;
        routeMeters = at;
      }
    }
    along += length;
  }
  return best;
}

routing::FollowedPolyline::Iter RouteFollower::GetPointAt(m2::PointD const & position) const
{
  auto best = m_route->GetCurrentIter();
  if (!best.IsValid())
    return best;
  auto const matched = best;
  auto const & points = m_route->GetPoly().GetPoints();
  double const firstMeters = GetMetersAlong(matched) - kBehindMeters;
  double nearest = mercator::DistanceOnEarth(position, matched.m_pt);
  for (size_t i = matched.m_ind + 1; i-- > 0;)
  {
    m2::PointD const end = i == matched.m_ind ? matched.m_pt : points[i + 1];
    m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(points[i], end).ClosestPointTo(position);
    double const distance = mercator::DistanceOnEarth(position, closest);
    if (distance < nearest)
    {
      nearest = distance;
      best = {closest, i};
    }
    if (GetMetersAlong({points[i], i}) < firstMeters)
      break;
  }
  return best;
}

double RouteFollower::GetMetersAlong(routing::FollowedPolyline::Iter const & iter) const
{
  auto const & ends = m_route->GetSegDistanceMeters();
  return (iter.m_ind == 0 ? 0 : ends[iter.m_ind - 1]) +
         mercator::DistanceOnEarth(m_route->GetPoly().GetPoints()[iter.m_ind], iter.m_pt);
}

void RouteFollower::UpdateGoingBack(double alongMeters, location::GpsInfo const & info)
{
  auto const setFarthest = [&]
  {
    m_farthest = {info.m_timestamp, alongMeters};
    m_farthestPace = GetPace().value_or(0);
    m_returnPositions = 0;
  };
  if (!m_farthest)
    setFarthest();
  double const gone = alongMeters - m_farthest->m_meters;
  // Against the way known, either way while none is.
  double const returned = m_isGoingBack ? (*m_isGoingBack ? gone : -gone) : std::abs(gone);
  if (returned <= 0)
  {
    setFarthest();
  }
  else if (++m_returnPositions >= kGoingBackPositions &&
           returned >= std::max(kGoingBackMeters, info.m_horizontalAccuracy))
  {
    m_isGoingBack = gone < 0;
    m_isBackAtPace = false;
    m_turned = *m_farthest;
    m_turnedPace = m_farthestPace;
    setFarthest();
  }
  if (m_isGoingBack.value_or(false) && !m_isBackAtPace)
    m_isBackAtPace = IsBackAtPace(alongMeters, info);
}

bool RouteFollower::IsBackAtPace(double alongMeters, location::GpsInfo const & info) const
{
  if (m_turnedPace < kStandingSpeedMps || m_turned.m_meters - alongMeters < kBackAtPaceMeters ||
      (info.HasSpeed() && info.m_speed < kMinBackPaceShare * m_turnedPace))
  {
    return false;
  }
  // From the first position back: the user turned somewhere past the farthest one.
  auto const from = std::ranges::find_if(m_alongs, [&](Along const & a) { return a.m_time > m_turned.m_time; });
  if (from == m_alongs.end() || from->m_meters - alongMeters < kMinEvenWayMeters)
    return false;
  double const speed = (from->m_meters - alongMeters) / (info.m_timestamp - from->m_time);
  return speed >= kMinBackPaceShare * m_turnedPace && speed <= kMaxBackPaceShare * m_turnedPace &&
         std::all_of(from, m_alongs.end(), [&](Along const & a)
  { return std::abs(from->m_meters - speed * (a.m_time - from->m_time) - a.m_meters) <= kEvenWayMeters; });
}

std::optional<double> RouteFollower::GetPace() const
{
  if (m_alongs.empty())
    return {};
  double const seconds = m_alongs.back().m_time - m_alongs.front().m_time;
  if (seconds < kMinPaceSeconds)
    return {};
  return std::abs(m_alongs.back().m_meters - m_alongs.front().m_meters) / seconds;
}

double RouteFollower::GetBearingAt(routing::FollowedPolyline::Iter const & iter) const
{
  auto const & points = m_route->GetPoly().GetPoints();
  double const along = GetMetersAlong(iter);
  double const vertex = GetMetersAlong({points[iter.m_ind], iter.m_ind});
  double const lastFrom = std::max(m_route->GetTotalDistanceMeters() - kDirectionMeters, 0.0);
  double best = std::numeric_limits<double>::max();
  // Where the line doubles back a piece's ends may meet.
  double bearing = Bearing(points[iter.m_ind], points[iter.m_ind + 1]);
  // Of two as good the one behind: at a corner itself, as past it straight on, the turn is not made yet.
  for (double before = kDirectionMeters; before >= 0; before -= kDirectionStepMeters)
  {
    double const from = std::clamp(along - before, 0.0, lastFrom);
    auto const begin = GetPointFrom(points, iter.m_ind, from - vertex).m_pt;
    auto const end = GetPointFrom(points, iter.m_ind, from + kDirectionMeters - vertex).m_pt;
    double const straight = mercator::DistanceOnEarth(begin, end);
    double const aside = 2 * before / kDirectionMeters - 1;
    double const cost = kDirectionMeters - straight + kDirectionAsideMeters * aside * aside;
    if (straight >= 1 && cost < best - 1e-3)
    {
      best = cost;
      bearing = Bearing(begin, end);
    }
  }
  return bearing;
}

void RouteFollower::EnterAt(routing::FollowedPolyline::Iter const & iter, location::GpsInfo const & info)
{
  m_wrongWayCount = 0;
  m_wrongWayStart.reset();
  m_isTurnedBack = false;
  m_isGoingBack = false;
  m_isBackAtPace = false;
  m_farthest.reset();
  m_alongs.clear();
  m_route->EnterAt(iter, info);
}

m2::PointD RouteFollower::GetOwnStep(m2::PointD const & from, m2::PointD const & to, double seconds,
                                     std::optional<double> speedMps) const
{
  size_t segment = 0;
  GetDistanceToRoute(to, &segment);
  auto const & points = m_route->GetPoly().GetPoints();
  double const angle = (Bearing(from, to) - Bearing(points[segment], points[segment + 1])) * M_PI / 180;
  double const meters = mercator::DistanceOnEarth(from, to);
  double const along = std::abs(std::cos(angle)) * meters;
  double const across = std::abs(std::sin(angle)) * meters;

  double ownMps = 0;
  if (speedMps)
  {
    ownMps = kMaxSpeedShare * *speedMps;
  }
  else
  {
    double const settingOffMps = kSettingOffMps[m_type == routing::VehicleType::Pedestrian ? 0 : 1];
    double const paceMps = GetPace().value_or(0);
    if (paceMps >= settingOffMps / 2 && along < kGoesOnShare * paceMps * seconds)
      return to - from;
    ownMps = std::max(kMaxPaceShare * paceMps, settingOffMps);
  }
  // Farther along the route than that, the user goes faster than before.
  double const own = std::max(ownMps * seconds, kMaxPaceShare * along);
  double const ownAcross = std::sqrt(own * own - along * along);
  if (across <= ownAcross)
    return to - from;
  auto const way = (points[segment + 1] - points[segment]).Normalize();
  auto const alongStep = way * m2::DotProduct(way, to - from);
  return alongStep + (to - from - alongStep) * (ownAcross / across);
}

void RouteFollower::UpdateReckoned(location::GpsInfo const & info, m2::PointD const & position)
{
  bool const isStanding = info.HasSpeed() && info.m_speed < kStandingSpeedMps;
  double const now = info.m_timestamp;
  double const course = info.m_bearing * M_PI / 180;
  std::optional<m2::PointD> velocity;
  if (isStanding)
    velocity = m2::PointD::Zero();
  else if (info.HasSpeed() && info.HasBearing())
    velocity = m2::PointD(std::sin(course), std::cos(course)) * info.m_speed;
  if (GetDistanceToRoute(position) <= (velocity ? kReckonedFromMeters : kOwnStepsFromMeters))
  {
    m_reckoned.reset();
    if (velocity || GetPace())
      m_reckoned = Reckoned{position, 0, now, velocity, now, position, position};
  }
  if (!m_reckoned)
    return;
  double const seconds = now - m_reckoned->m_time;
  if (velocity && m_reckoned->m_velocity)
  {
    double const unit = mercator::MetersToMercator(1) / std::cos(info.m_latitude * M_PI / 180);
    m_reckoned->m_point += (*m_reckoned->m_velocity + *velocity) * (seconds / 2 * unit);
  }
  else
  {
    auto const speed = info.HasSpeed() ? std::optional(info.m_speed) : std::nullopt;
    m_reckoned->m_point =
        m_reckoned->m_stepPoint + GetOwnStep(m_reckoned->m_stepPosition, position, now - m_reckoned->m_stepTime, speed);
  }
  if (velocity || now - m_reckoned->m_stepTime >= kOwnStepSeconds)
  {
    m_reckoned->m_stepTime = now;
    m_reckoned->m_stepPosition = position;
    m_reckoned->m_stepPoint = m_reckoned->m_point;
  }
  if (!isStanding)
    m_reckoned->m_movingSeconds += seconds;
  m_reckoned->m_time = now;
  m_reckoned->m_velocity = velocity;
}

bool RouteFollower::IsWander(double now, double distanceToRouteMeters) const
{
  return m_reckoned && m_reckoned->m_movingSeconds <= kReckonedSeconds &&
         now - m_offRouteRun->m_startTime <= kReckonedSeconds &&
         GetDistanceToRoute(m_reckoned->m_point) < kReckonedShare * distanceToRouteMeters;
}

void RouteFollower::UpdateOffRoute(location::GpsInfo const & info, m2::PointD const & position, State & state)
{
  double const now = info.m_timestamp;
  if (info.m_horizontalAccuracy >= 0 && info.m_horizontalAccuracy <= kMaxOffRouteAccuracyMeters)
  {
    double const threshold = std::max(m_matchingThresholdMeters, info.m_horizontalAccuracy);
    if (state.m_onRoute)
    {
      m_offRouteRun.reset();
      if (m_offRouteConfirmed)
      {
        bool const near =
            mercator::DistanceOnEarth(position, m_route->GetCurrentIter().m_pt) <= kBackOnRouteShare * threshold;
        m_backOnRoutePositions = near ? m_backOnRoutePositions + 1 : 0;
        if (m_backOnRoutePositions >= kBackOnRoutePositions)
        {
          m_offRouteConfirmed = false;
          m_backOnRoutePositions = 0;
          m_backOnRouteTime = now;
          if (m_offRouteNoticeGiven)
            state.m_notice = Notice::BackOnRoute;
          m_offRouteNoticeGiven = false;
        }
      }
    }
    else
    {
      if (!m_offRouteRun)
        m_offRouteRun = OffRouteRun{now, position, 0};
      ++m_offRouteRun->m_positions;
      bool const lasted =
          now - m_offRouteRun->m_startTime >= kOffRouteSeconds && m_offRouteRun->m_positions >= kOffRoutePositions;
      bool const moved = mercator::DistanceOnEarth(m_offRouteRun->m_startPoint, position) >= kOffRouteMovedMeters ||
                         state.m_distanceToRouteMeters >= 2 * threshold;
      m_backOnRoutePositions = 0;
      bool const isFarOff = state.m_distanceToRouteMeters >= kFarOffThresholdFactor * m_matchingThresholdMeters &&
                            state.m_distanceToRouteMeters >= kFarOffAccuracyFactor * info.m_horizontalAccuracy;
      bool const isWander = IsWander(now, state.m_distanceToRouteMeters);
      if (!m_offRouteConfirmed && ((lasted && moved && !isWander) || isFarOff))
      {
        m_offRouteConfirmed = true;
        if (!m_backOnRouteTime || now - *m_backOnRouteTime >= kOffRouteRepeatSeconds)
        {
          m_nextOffRouteNoticeTime = now;
          m_offRouteRepeatSeconds = kOffRouteRepeatSeconds;
        }
      }
      state.m_isWander = isWander && !m_offRouteConfirmed;
    }
  }
  state.m_offRoute = m_offRouteConfirmed;
  if (!m_offRouteConfirmed)
  {
    m_recentPositions.clear();
    return;
  }
  // A fix too inaccurate to tell being off the route tells no move either.
  if (info.m_horizontalAccuracy >= 0 && info.m_horizontalAccuracy <= kMaxOffRouteAccuracyMeters)
    m_recentPositions.emplace_back(now, position);
  while (m_recentPositions.size() > 1 && now - m_recentPositions[1].first >= kStandingWindowSeconds)
    m_recentPositions.pop_front();
  state.m_rejoinPoint = GetRejoinPoint(position, state.m_rejoinRouteMeters);
  state.m_rejoinDistanceMeters = mercator::DistanceOnEarth(position, state.m_rejoinPoint);
  state.m_rejoinBearing = Bearing(position, state.m_rejoinPoint);
  bool const isStanding =
      !m_recentPositions.empty() && now - m_recentPositions.front().first >= kStandingWindowSeconds &&
      mercator::DistanceOnEarth(m_recentPositions.front().second, m_recentPositions.back().second) < kStandingMeters;
  if (now >= m_nextOffRouteNoticeTime && !(m_offRouteNoticeGiven && isStanding))
  {
    state.m_notice = Notice::OffRoute;
    m_offRouteNoticeGiven = true;
    m_nextOffRouteNoticeTime = now + m_offRouteRepeatSeconds;
    m_offRouteRepeatSeconds *= kOffRouteRepeatFactor;
  }
}

RouteFollower::State RouteFollower::Update(location::GpsInfo const & info)
{
  m2::PointD const position = mercator::FromLatLon(info.m_latitude, info.m_longitude);
  UpdateReckoned(info, position);
  // As RoutingSession: an uncertain fix must not move along a track, whose matching relies on order.
  if (m_route->IsTrack() && info.m_horizontalAccuracy > m_matchingThresholdMeters)
  {
    State state = m_last;
    state.m_notice = Notice::None;
    return state;
  }

  State state;
  state.m_onRoute = m_route->MoveIterator(info);
  // As RoutingSession::PassCheckpoints: the position is matched within the part up to the next stop; the
  // stop is reached also when the user comes to it from another side.
  while (m_route->GetCurrentSubrouteIdx() + 1 < m_route->GetSubrouteCount())
  {
    auto const & stop = m_route->GetSubrouteAttrs(m_route->GetCurrentSubrouteIdx()).GetFinish().GetPoint();
    bool const passed = state.m_onRoute && m_route->IsSubroutePassed(m_route->GetCurrentSubrouteIdx());
    if (!passed && mercator::DistanceOnEarth(position, stop) > kReachedMeters)
      break;
    m_route->PassNextSubroute();
    state.m_stopReached = true;
    // The next part is matched from the stop.
    if (!passed)
      state.m_onRoute = m_route->MoveIterator(info);
  }
  m_offRouteCount = state.m_onRoute ? 0 : m_offRouteCount + 1;

  state.m_distanceToEndMeters = m_route->GetCurrentDistanceToEndMeters();
  state.m_timeToEndSeconds = m_route->GetCurrentTimeToEndSec();
  if (!m_route->IsTrack() && m_route->GetCurrentSubrouteIdx() + 1 < m_route->GetSubrouteCount())
  {
    size_t const end = m_route->GetSubrouteAttrs(m_route->GetCurrentSubrouteIdx()).GetEndSegmentIdx();
    // No way at all to a stop at the start.
    double const stopMeters = end > 0 ? m_route->GetSegDistanceMeters()[end - 1] : 0;
    state.m_metersToStop = std::max(stopMeters - m_route->GetCurrentDistanceFromBeginMeters(), 0.0);
  }
  double const total = m_route->GetTotalDistanceMeters();
  state.m_completion = total > 0 ? std::clamp(1 - state.m_distanceToEndMeters / total, 0.0, 1.0) : 0;
  state.m_finished = state.m_onRoute && state.m_distanceToEndMeters < kFinishMeters;
  if (!state.m_finished && m_route->GetCurrentSubrouteIdx() + 1 == m_route->GetSubrouteCount())
  {
    auto const & points = m_route->GetPoly().GetPoints();
    state.m_finished = mercator::DistanceOnEarth(position, points.back()) <= kReachedMeters &&
                       (!m_loopFinishMeters || total - state.m_distanceToEndMeters >= *m_loopFinishMeters);
  }

  std::vector<routing::turns::TurnItemDist> turns;
  m_route->GetNextTurns(turns);
  ASSERT(!turns.empty(), ());
  TurnItem const & turn = turns.front().m_turnItem;
  state.m_distanceToTurnMeters = turns.front().m_distMeters;
  state.m_turn = turn.m_turn;
  state.m_pedestrianTurn = turn.m_pedestrianTurn;
  state.m_exitNum = turn.m_exitNum;
  state.m_turnIndex = turn.m_index;
  auto const & points = m_route->GetPoly().GetPoints();
  if (IsNoticeable(turn) && IsTurnBack(points, turn.m_index))
  {
    if (PassedTurnBack(position, turn.m_index, info.m_horizontalAccuracy) && state.m_onRoute)
    {
      // As far past the turn as the user is from it.
      EnterAt(GetPointFrom(points, turn.m_index, mercator::DistanceOnEarth(position, points[turn.m_index])), info);
      return Update(info);
    }
    SetTurnBack(state.m_turn, state.m_pedestrianTurn);
  }
  // The speed the route plans to the turn, as Valhalla times its notices by the route: the GPS speed is 0
  // at a stop and jumps after it. Without the route's time, the GPS's.
  double const timeToTurn = m_route->GetCurrentTimeToNearestTurnSec();
  double const speedMps =
      timeToTurn >= kMinTimeToTurnSeconds ? state.m_distanceToTurnMeters / timeToTurn : std::max(info.m_speed, 0.0);
  double const thenMeters = std::max(kThenTurnSeconds * speedMps, GetLeadMeters(speedMps));
  if (turns.size() > 1 && turns[1].m_distMeters - state.m_distanceToTurnMeters < thenMeters)
  {
    state.m_thenTurn = turns[1].m_turnItem.m_turn;
    state.m_thenPedestrianTurn = turns[1].m_turnItem.m_pedestrianTurn;
    state.m_thenTurnIndex = turns[1].m_turnItem.m_index;
    if (IsTurnBack(points, turns[1].m_turnItem.m_index))
      SetTurnBack(state.m_thenTurn, state.m_thenPedestrianTurn);
  }
  routing::RouteSegment::RoadNameInfo street;
  m_route->GetNextTurnStreetName(street);
  state.m_nextStreet = street.m_name.empty() ? street.m_ref : street.m_name;

  // The route's segment the user is at: the matched one, or off the route the nearest one.
  std::optional<size_t> segment;
  if (!state.m_onRoute)
  {
    size_t nearest = 0;
    state.m_distanceToRouteMeters = GetDistanceToRoute(position, &nearest);
    if (state.m_distanceToRouteMeters <= kWrongWayNearMeters)
      segment = nearest;
  }
  else if (auto const iter = m_route->GetCurrentIter(); iter.IsValid())
  {
    segment = iter.m_ind;
  }

  // Shown on the route's line when the GPS's error explains the difference.
  state.m_shownPoint = position;
  if (state.m_onRoute)
  {
    auto const iter = GetPointAt(position);
    if (iter.IsValid())
    {
      double const along = GetMetersAlong(iter);
      if (mercator::DistanceOnEarth(position, iter.m_pt) <= kReckonedFromMeters)
        m_alongs.push_back({info.m_timestamp, along});
      while (m_alongs.size() > 2 && info.m_timestamp - m_alongs[1].m_time >= kPaceSeconds)
        m_alongs.pop_front();
      UpdateGoingBack(along, info);
    }
    bool const onFoot = m_type == routing::VehicleType::Pedestrian;
    double const snapMeters =
        onFoot ? std::min(kWalkSnapMeters, std::max(info.m_horizontalAccuracy, 5.0)) : m_matchingThresholdMeters;
    if (iter.IsValid() && iter.m_ind + 1 < points.size() &&
        mercator::DistanceOnEarth(position, iter.m_pt) <= snapMeters)
    {
      state.m_snapped = true;
      state.m_shownPoint = iter.m_pt;
      if (m_isGoingBack)
        state.m_routeBearing = std::fmod(GetBearingAt(iter) + (*m_isGoingBack ? 180 : 0), 360);
    }
  }
  // Going against the route, as on a way back taken by mistake: on it or still near it, as the matching
  // follows the route forward only and soon loses a user going back.
  double const course = GetCourse(info, position);
  if (course >= 0)
    m_lastCourse = course;
  bool isWander = false;
  if (segment && *segment + 1 < points.size())
  {
    double const routeCourse = Bearing(points[*segment], points[*segment + 1]);
    bool const isStanding = info.HasSpeed() && info.m_speed < kStandingSpeedMps;
    bool const hasOwnCourse = !isStanding && info.HasSpeed() && info.HasBearing();
    // The positions go back, the user by the receiver's own speed and course does not.
    isWander = isStanding || (hasOwnCourse && AngleBetween(info.m_bearing, routeCourse) <= kWrongWayDegrees);
    if (!m_isGoingBack.value_or(false))
    {
      m_isTurnedBack = false;
    }
    else if (hasOwnCourse || m_isBackAtPace)
    {
      // Not where a track itself comes back: its way back is entered below once that is sure.
      double const back = hasOwnCourse ? info.m_bearing : std::fmod(routeCourse + 180, 360);
      m_isTurnedBack = !isWander && !GetWayBack(position, back, info.m_horizontalAccuracy);
    }
    if (course >= 0)
    {
      bool const against = AngleBetween(course, routeCourse) > kWrongWayDegrees;
      m_wrongWayCount = against ? m_wrongWayCount + 1 : 0;
      // Gone back as far as "turn around" takes: a few steps back before the turn are not its passing.
      if (m_wrongWayCount >= kTurnedBackPositions && state.m_onRoute && m_wrongWayStart &&
          mercator::DistanceOnEarth(*m_wrongWayStart, position) >= kWrongWayMeters)
      {
        if (auto const wayBack = GetWayBack(position, course, info.m_horizontalAccuracy))
        {
          EnterAt(*wayBack, info);
          return Update(info);
        }
      }
      if (!against)
      {
        m_isTurnedBack = false;
        m_turnAroundGiven = false;
        m_wrongWayStart.reset();
      }
      else if (!m_wrongWayStart)
      {
        m_wrongWayStart = position;
        m_wrongWayStartTime = info.m_timestamp;
      }
    }
  }
  else
  {
    m_isTurnedBack = false;
    m_wrongWayCount = 0;
    m_turnAroundGiven = false;
    m_wrongWayStart.reset();
  }
  if (m_wrongWayCount == 0)
  {
    double const along = m_route->GetCurrentDistanceFromBeginMeters();
    m_forwardStepMeters = std::max(along - m_forwardMeters, 0.0);
    m_forwardMeters = along;
  }
  bool const isWrongWaySure = m_wrongWayCount >= kWrongWayPositions && m_wrongWayStart &&
                              mercator::DistanceOnEarth(*m_wrongWayStart, position) >= kWrongWayMeters &&
                              (!isWander || info.m_timestamp - m_wrongWayStartTime > kReckonedSeconds);
  state.m_wrongWay = isWrongWaySure || m_isTurnedBack;

  // Off the route the next turn is one the user is not heading to. Off it for sure, the alerts of it. Back on
  // it, that is told; a turn's first notice, due since, waits for the next position, the turn's own does not.
  UpdateOffRoute(info, position, state);
  if (state.m_onRoute && !state.m_offRoute)
  {
    Notice const turnNotice = GetNotice(turn, state.m_distanceToTurnMeters, speedMps);
    if (turnNotice == Notice::Approaching && state.m_notice == Notice::BackOnRoute)
      m_approachingGiven = false;
    else if (turnNotice != Notice::None)
      state.m_notice = turnNotice;
  }
  if (isWrongWaySure && !m_turnAroundGiven)
  {
    m_turnAroundGiven = true;
    state.m_notice = Notice::TurnAround;
  }
  m_last = state;
  return state;
}

std::vector<double> GetStartReturns(routing::Route const & route, double meters)
{
  return GetPasses(route, route.GetPoly().GetPoints().front(), meters, false /* isAway */);
}

std::string DebugPrint(RouteFollower::Notice notice)
{
  switch (notice)
  {
  case RouteFollower::Notice::None: return "None";
  case RouteFollower::Notice::Approaching: return "Approaching";
  case RouteFollower::Notice::Turn: return "Turn";
  case RouteFollower::Notice::TurnAround: return "TurnAround";
  case RouteFollower::Notice::OffRoute: return "OffRoute";
  case RouteFollower::Notice::BackOnRoute: return "BackOnRoute";
  case RouteFollower::Notice::RouteStart: return "RouteStart";
  }
  UNREACHABLE();
}
}  // namespace wearable
