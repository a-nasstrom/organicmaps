#include "wearable/guidance.hpp"

#include "wearable/navigation_screen.hpp"
#include "wearable/route_ahead.hpp"

#include "routing/routing_settings.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace wearable
{
namespace
{
// The approach ends this close to the route's start in a straight line, as a stop is reached
// (route_follower's arrival by distance).
double constexpr kStartReachedMeters = 25;
// The approach also ends on the route itself: positions staying within its matching corridor (the router's
// threshold for the way of travel, wider by a worse fix, as the route's own matching), the last at least this far
// along the route from the first of them (and farther than the fix's error) and going along it for most of the way
// between them. One position near the route does not do (crossing it on the way to the start, a GPS jump), nor
// standing beside it, nor going against it.
double constexpr kJoinAlongMeters = 10;
double constexpr kJoinAlongShare = 0.7;
// The user on the approach nearer than this to the route is on it, and off nothing; the turn's distance ends there too
// (screen::kTurnHereMeters).
double constexpr kOnTheRouteItselfMeters = 10;
// The last positions within the corridor kept for it: a minute on foot with a fix each second.
size_t constexpr kJoinPositions = 60;
// A route ending this near its start, and this many times longer than the way between its ends, is a round: no join
// in its second half, the way back (review 6 P1-2). The length keeps a short straight route out, which may be joined
// anywhere: a round goes out and comes back, many times its ends' distance (our choice: 4).
double constexpr kRoundMeters = 300;
double constexpr kRoundLengthFactor = 4;

// A user who takes another way than the one proposed over a break is last matched up to this before it.
double constexpr kBreakMarginMeters = 25;

// The nearest point of the route's segments [first, last) to the point.
struct Projection
{
  double m_distanceMeters = std::numeric_limits<double>::max();
  double m_alongMeters = 0;
  routing::FollowedPolyline::Iter m_iter;
};

Projection Project(routing::Route const & route, m2::PointD const & point, size_t first, size_t last)
{
  auto const & points = route.GetPoly().GetPoints();
  auto const & ends = route.GetSegDistanceMeters();
  Projection best;
  for (size_t i = first; i < last; ++i)
  {
    m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(points[i], points[i + 1]).ClosestPointTo(point);
    double const distance = mercator::DistanceOnEarth(point, closest);
    if (distance < best.m_distanceMeters)
    {
      double const begin = i == 0 ? 0 : ends[i - 1];
      best = {distance, begin + mercator::DistanceOnEarth(points[i], closest), {closest, i}};
    }
  }
  return best;
}
}  // namespace

namespace
{
// The point of a line nearest to the user: the segment it is on (the line goes on from its end), how far it is from
// the user and along the line.
struct LinePoint
{
  size_t m_segment = 0;
  m2::PointD m_point;
  double m_meters = std::numeric_limits<double>::max();
  double m_alongMeters = 0;
};

// Among the segments beginning before `maxAlongMeters`.
LinePoint FindNearest(kml::TrackGeometry const & line, m2::PointD const & user,
                      double maxAlongMeters = std::numeric_limits<double>::max())
{
  LinePoint nearest;
  double along = 0;
  for (size_t i = 0; i + 1 < line.size() && along < maxAlongMeters; ++i)
  {
    m2::PointD const & begin = line[i].GetPoint();
    m2::PointD const point = m2::ParametrizedSegment<m2::PointD>(begin, line[i + 1].GetPoint()).ClosestPointTo(user);
    double const meters = mercator::DistanceOnEarth(user, point);
    if (meters < nearest.m_meters)
      nearest = {i, point, meters, along + mercator::DistanceOnEarth(begin, point)};
    along += mercator::DistanceOnEarth(begin, line[i + 1].GetPoint());
  }
  return nearest;
}

double GetLength(kml::TrackGeometry const & line)
{
  double length = 0;
  for (size_t i = 1; i < line.size(); ++i)
    length += mercator::DistanceOnEarth(line[i - 1].GetPoint(), line[i].GetPoint());
  return length;
}

// The line from the point on: the point, with the height of its segment's beginning, then the rest.
kml::TrackGeometry GetLineFrom(kml::TrackGeometry const & line, LinePoint const & entry)
{
  kml::TrackGeometry rest = {{entry.m_point, line[entry.m_segment].GetAltitude()}};
  for (size_t i = entry.m_segment + 1; i < line.size(); ++i)
    if (line[i].GetPoint() != rest.back().GetPoint())
      rest.push_back(line[i]);
  return rest;
}

// A round line from the point the whole way round, back to the point: to its end, from its start (the start itself when
// the ends are apart) to the point.
kml::TrackGeometry GetRoundFrom(kml::TrackGeometry const & line, LinePoint const & entry)
{
  auto round = GetLineFrom(line, entry);
  for (size_t i = 0; i <= entry.m_segment; ++i)
    if (line[i].GetPoint() != round.back().GetPoint())
      round.push_back(line[i]);
  if (entry.m_point != round.back().GetPoint())
    round.emplace_back(entry.m_point, line[entry.m_segment].GetAltitude());
  return round;
}

// `lines[followed]` (the other way when `isFollowedReversed`) from its start, unless entered at the point of all the
// lines nearest to the user; `isReversed`: another line, or a round, the other way too.
LineToFollow ChooseEntry(std::vector<kml::TrackGeometry> lines, size_t followed, bool isFollowedReversed,
                         m2::PointD const & user, bool fromStart, bool isReversed)
{
  ASSERT_LESS(followed, lines.size(), ());
  LineToFollow none{lines[followed], false};
  if (isFollowedReversed)
    std::reverse(none.m_track.begin(), none.m_track.end());
  double const startMeters = mercator::DistanceOnEarth(user, none.m_track.front().GetPoint());
  if (fromStart || startMeters < kEnterNearestMinGainMeters)
    return none;
  size_t best = 0;
  LinePoint entry;
  for (size_t i = 0; i < lines.size(); ++i)
  {
    auto const nearest = FindNearest(lines[i], user);
    if (nearest.m_meters < entry.m_meters)
    {
      best = i;
      entry = nearest;
    }
  }
  if (!IsNearestEntryWorth(startMeters, entry.m_meters))
    return none;
  auto & line = lines[best];
  auto const reverse = [&]
  {
    std::reverse(line.begin(), line.end());
    entry = FindNearest(line, entry.m_point);
  };
  double const length = GetLength(line);
  double const endsMeters = mercator::DistanceOnEarth(line.front().GetPoint(), line.back().GetPoint());
  kml::TrackGeometry track;
  if (endsMeters <= kRoundMeters && length >= kRoundLengthFactor * endsMeters)
  {
    if (isReversed)
      reverse();
    // Where the line also passes on its way out, not on its way back (an out-and-back, a lollipop's stick), as near
    // within the two ways' spacing.
    if (2 * entry.m_alongMeters > length)
    {
      auto const out = FindNearest(line, user, length / 2);
      if (out.m_meters <= entry.m_meters + kSameLegMeters)
        entry = out;
    }
    track = GetRoundFrom(line, entry);
  }
  else
  {
    if (best == followed ? isFollowedReversed : (2 * entry.m_alongMeters > length) != isReversed)
      reverse();
    track = GetLineFrom(line, entry);
  }
  if (track.size() < 2)
    return none;
  return {std::move(track), true};
}
}  // namespace

bool IsNearestEntryWorth(double startMeters, double nearestMeters)
{
  return startMeters > kEnterNearestRatio * nearestMeters && startMeters - nearestMeters >= kEnterNearestMinGainMeters;
}

LineToFollow ChooseTrackEntry(kml::TrackGeometry const & track, m2::PointD const & user, bool fromStart)
{
  if (track.size() < 2)
    return {track, false};
  return ChooseEntry({track}, 0, false /* isFollowedReversed */, user, fromStart, false /* isReversed */);
}

LineToFollow ChooseTrailEntry(std::vector<kml::TrackGeometry> lines, m2::PointD const & user, bool fromStart,
                              bool isReversed)
{
  ASSERT(!lines.empty(), ());
  auto const longest =
      std::max_element(lines.begin(), lines.end(), [](auto const & l, auto const & r) { return l.size() < r.size(); });
  bool const isEndNearer = mercator::DistanceOnEarth(user, longest->back().GetPoint()) <
                           mercator::DistanceOnEarth(user, longest->front().GetPoint());
  auto const followed = static_cast<size_t>(std::distance(lines.begin(), longest));
  return ChooseEntry(std::move(lines), followed, isEndNearer != isReversed, user, fromStart, isReversed);
}

std::optional<TrailPoint> GetNearestTrailPoint(std::vector<kml::TrackGeometry> const & lines, m2::PointD const & user)
{
  std::optional<TrailPoint> best;
  for (auto const & line : lines)
  {
    if (line.size() < 2)
      continue;
    auto const nearest = FindNearest(line, user);
    if (!best || nearest.m_meters < best->m_meters)
      best = {nearest.m_point, nearest.m_meters};
  }
  return best;
}

Guidance::Guidance(std::shared_ptr<routing::Route> route, routing::VehicleType type,
                   std::shared_ptr<routing::Route> approach)
  : m_type(type)
  , m_route(std::move(route), type)
  , m_startReturns(GetStartReturns(m_route.GetRoute(), kStartReachedMeters))
{
  auto const & points = GetRoute().GetPoly().GetPoints();
  double const ends = mercator::DistanceOnEarth(points.front(), points.back());
  m_isRound = ends <= kRoundMeters && GetRoute().GetTotalDistanceMeters() >= kRoundLengthFactor * ends;
  SetApproach(std::move(approach));
}

void Guidance::SetApproach(std::shared_ptr<routing::Route> approach)
{
  // A new approach is told as a new route: the quiet seconds start again at its first position.
  m_firstTime.reset();
  m_quietNoticeGiven = false;
  m_shownThenTurn.reset();
  m_turnToldTime.reset();
  if (approach && approach->IsValid())
    m_approach.emplace(std::move(approach), m_type);
  else
    m_approach.reset();
}

void Guidance::OnApproachBuilt(routing::RouterResultCode code, std::shared_ptr<routing::Route> approach)
{
  if (code == routing::RouterResultCode::NoError)
    SetApproach(std::move(approach));
}

Guidance::Way Guidance::GetWayTo(double routeMeters) const
{
  Way way;
  if (m_approach || !m_left)
  {
    if (m_left)
      way = *m_left;
    else if (m_approach)
      way = {m_approach->GetRoute().GetTotalDistanceMeters(), m_approach->GetRoute().GetTotalTimeSec()};
    way.m_meters += routeMeters;
    way.m_seconds += GetSeconds(0, routeMeters);
  }
  else
  {
    double const total = GetRoute().GetTotalDistanceMeters();
    way = {std::max(m_left->m_meters - (total - routeMeters), 0.0),
           std::max(m_left->m_seconds - GetSeconds(routeMeters, total), 0.0)};
  }
  way.m_seconds *= 1 + m_restRatio;
  return way;
}

uint32_t Guidance::GetOffRouteCount() const
{
  return m_approach ? m_approach->GetOffRouteCount() : m_route.GetOffRouteCount();
}

std::optional<double> Guidance::GetOffRouteCourse() const
{
  return m_approach ? m_approach->GetOffRouteCourse() : m_route.GetOffRouteCourse();
}

std::optional<double> Guidance::GetLastCourse() const
{
  return m_approach ? m_approach->GetLastCourse() : m_route.GetLastCourse();
}

RouteFollower::State Guidance::Update(location::GpsInfo const & info)
{
  auto state = Follow(info);
  if (m_doneMeters > 0)
  {
    double const total = GetRoute().GetTotalDistanceMeters();
    state.m_completion = (m_doneMeters + state.m_completion * total) / (m_doneMeters + total);
  }
  ApplyBreaks(state);
  // Gone off in a break and on the route after it, until that is sure: nothing to show either.
  m_isOffInBreak = state.m_offRoute && (state.m_isInBreak || (m_isOffInBreak && state.m_onRoute));
  state.m_isOffRouteShown = state.m_offRoute && !m_isOffInBreak;
  if (state.m_isOffRouteShown)
    state.m_metersToRouteShown = state.m_rejoinDistanceMeters;
  else if (!state.m_metersToRouteShown && !state.m_onRoute && !state.m_isWander && !state.m_isInBreak &&
           !m_isOffInBreak)
    state.m_metersToRouteShown = state.m_distanceToRouteMeters;
  // "0 m" to the route the user stands on told nothing.
  if (state.m_metersToRouteShown && *state.m_metersToRouteShown < kOnTheRouteItselfMeters)
    state.m_metersToRouteShown.reset();
  state.m_rebuilds = state.m_offRoute && (state.m_onApproach || state.m_isInBreak || !GetRoute().IsTrack());
  m_toFinishSeconds = 0.0;
  if (!state.m_finished)
  {
    m_toFinishSeconds =
        state.m_leftSeconds + (state.m_onApproach ? GetSeconds(0, GetRoute().GetTotalDistanceMeters()) : 0);
  }
  state.m_arrivalSeconds = GetArrivalSeconds();
  m_left = Way{state.m_leftMeters, state.m_leftSeconds};
  if (!m_firstTime)
    m_firstTime = info.m_timestamp;
  bool const isTurnNotice =
      state.m_notice == RouteFollower::Notice::Approaching || state.m_notice == RouteFollower::Notice::Turn;
  if (isTurnNotice && info.m_timestamp - *m_firstTime < kQuietSeconds)
  {
    if (m_quietNoticeGiven && state.m_notice == RouteFollower::Notice::Approaching)
      state.m_notice = RouteFollower::Notice::None;
    else if (state.m_notice == RouteFollower::Notice::Turn && m_shownThenTurn == state.m_turnIndex)
      state.m_isBrief = true;
    m_quietNoticeGiven = true;
  }
  // Told as a "then" only by a notice at a turn: the first notice is spoken without it.
  if (state.m_notice == RouteFollower::Notice::Turn)
    m_shownThenTurn = state.m_thenTurnIndex;
  // The first instruction, "in 250 m…" and the notice at the turn (a fast bicycle hears it 150-250 m before): the turn
  // shown in full a few seconds however far it is.
  if (!m_turnToldTime || state.m_notice == RouteFollower::Notice::Approaching ||
      state.m_notice == RouteFollower::Notice::Turn)
    m_turnToldTime = info.m_timestamp;
  state.m_isTurnPanelDue = screen::IsTurnPanelDue(state.m_distanceToTurnMeters, m_type == routing::VehicleType::Bicycle,
                                                  info.m_timestamp - *m_turnToldTime);
  return state;
}

void Guidance::ApplyBreaks(RouteFollower::State & state)
{
  m_currentBreak.reset();
  if (m_breaks.empty() || state.m_onApproach || state.m_finished)
    return;
  double const passed = GetRoute().GetTotalDistanceMeters() - state.m_distanceToEndMeters;
  for (size_t i = 0; i < m_breaks.size() && !m_currentBreak; ++i)
    if (passed >= m_breaks[i].m_fromMeters - kBreakMarginMeters && passed < m_breaks[i].m_toMeters)
      m_currentBreak = i;
  state.m_isInBreak = m_currentBreak.has_value();
  if (state.m_notice == RouteFollower::Notice::OffRoute)
    if (state.m_isInBreak)
      state.m_notice = RouteFollower::Notice::None;
    else
      m_isOffRouteTold = true;
  else if (state.m_notice == RouteFollower::Notice::BackOnRoute && !std::exchange(m_isOffRouteTold, false))
    state.m_notice = RouteFollower::Notice::None;
}

RouteFollower::State Guidance::Follow(location::GpsInfo const & info)
{
  if (m_approach)
  {
    auto state = m_approach->Update(info);
    m2::PointD const position = mercator::FromLatLon(info.m_latitude, info.m_longitude);
    auto const & start = GetRoute().GetPoly().GetPoints().front();
    NearRoute near;
    auto const join = JoinsRoute(info, position, near);
    if (!state.m_finished && !join && mercator::DistanceOnEarth(position, start) > kStartReachedMeters)
    {
      // The approach is not the route's way: not learned from.
      if (m_pace)
        m_pace->Interrupt();
      state.m_onApproach = true;
      state.m_metersToStop.reset();
      // On the route itself the user is about to join it, not off the way (run G2).
      if (near.m_meters)
      {
        state.m_offRoute = false;
        if (!state.m_onRoute)
          state.m_metersToRouteShown = near.m_meters;
      }
      // Nor going the wrong way: that is the approach's, which often comes back along the route.
      if (!state.m_wrongWay)
        m_isTurnAroundHeld = false;
      if (near.m_isJoinable)
      {
        state.m_wrongWay = false;
        if (state.m_notice == RouteFollower::Notice::TurnAround)
        {
          state.m_notice = RouteFollower::Notice::None;
          m_isTurnAroundHeld = true;
        }
      }
      else if (state.m_wrongWay && std::exchange(m_isTurnAroundHeld, false))
      {
        state.m_notice = RouteFollower::Notice::TurnAround;
      }
      // Off the approach or back on it is not told: it is rebuilt quietly, the route not entered yet.
      if (state.m_notice == RouteFollower::Notice::OffRoute || state.m_notice == RouteFollower::Notice::BackOnRoute)
        state.m_notice = RouteFollower::Notice::None;
      auto const & approach = m_approach->GetRoute();
      SetLeft(approach, [&approach](double meters)
      {
        return std::max(route_ahead::GetTimeAt(approach, approach.GetTotalDistanceMeters()) -
                            route_ahead::GetTimeAt(approach, meters),
                        0.0);
      }, state);
      // The route's progress has not begun.
      state.m_completion = 0;
      return state;
    }
    m_approach.reset();
    m_isTurnAroundHeld = false;
    m_nearPositions.clear();
    // Entered partway: matched on from there, not where a later part of the route passes as well.
    if (join)
      m_route.EnterAt(*join, info);
    auto routeState = m_route.Update(info);
    routeState.m_routeStarted = true;
    ApplyPace(info, routeState);
    // The start told, unless a turn is due right there.
    if (routeState.m_notice != RouteFollower::Notice::Turn)
      routeState.m_notice = RouteFollower::Notice::RouteStart;
    SetLeft(GetRoute(), [this](double meters) { return GetSeconds(meters, GetRoute().GetTotalDistanceMeters()); },
            routeState);
    return routeState;
  }
  auto state = m_route.Update(info);
  ApplyPace(info, state);
  SetLeft(GetRoute(), [this](double meters) { return GetSeconds(meters, GetRoute().GetTotalDistanceMeters()); }, state);
  return state;
}

std::optional<routing::FollowedPolyline::Iter> Guidance::JoinsRoute(location::GpsInfo const & info,
                                                                    m2::PointD const & position, NearRoute & near)
{
  near = {};
  double const threshold = routing::GetRoutingSettings(m_type).m_matchingThresholdM;
  // A fix too uncertain to tell the route from the way beside it says nothing, and keeps the last.
  if (info.m_horizontalAccuracy < 0 || info.m_horizontalAccuracy > threshold)
    return {};
  double const corridor = std::max(threshold, info.m_horizontalAccuracy);
  auto const & route = GetRoute();
  // From the route's progress (its start before it began) to the end of its part up to the first stop.
  size_t const from = route.GetCurrentIter().IsValid() ? route.GetCurrentIter().m_ind : 0;
  size_t const to =
      std::min(route.GetSubrouteAttrs(route.GetCurrentSubrouteIdx()).GetEndSegmentIdx(), route.GetPoly().GetSize() - 1);
  auto const isNear = [&](size_t segment)
  { return Project(route, position, segment, segment + 1).m_distanceMeters <= corridor; };
  // Each passage of the route by the user, in the route's order (segments in a row within the corridor): the first
  // one the user goes along joins, measured from the first of the last positions in a row within its corridor.
  double const alongMeters = std::max(kJoinAlongMeters, info.m_horizontalAccuracy);
  for (size_t i = from; i < to;)
  {
    if (!isNear(i))
    {
      ++i;
      continue;
    }
    size_t const first = i;
    while (i < to && isNear(i))
      ++i;
    auto const here = Project(route, position, first, i);
    near.m_meters = std::min(near.m_meters.value_or(here.m_distanceMeters), here.m_distanceMeters);
    if (IsWayBackToStart(here.m_alongMeters))
      continue;
    near.m_isJoinable = true;
    // Of them, those since the user turned back to go along the route, when gone against it before.
    auto start = std::make_pair(here.m_alongMeters, position);
    auto back = start;
    for (auto it = m_nearPositions.rbegin(); it != m_nearPositions.rend(); ++it)
    {
      auto const last = Project(route, *it, first, i);
      if (last.m_distanceMeters > corridor)
        break;
      if (last.m_alongMeters - back.first >= alongMeters)
      {
        start = back;
        break;
      }
      start = {last.m_alongMeters, *it};
      if (start.first < back.first)
        back = start;
    }
    double const along = here.m_alongMeters - start.first;
    if (along >= alongMeters && along >= kJoinAlongShare * mercator::DistanceOnEarth(start.second, position))
      return here.m_iter;
  }
  if (!near.m_meters)
  {
    m_nearPositions.clear();
    return {};
  }
  m_nearPositions.push_back(position);
  if (m_nearPositions.size() > kJoinPositions)
    m_nearPositions.pop_front();
  return {};
}

bool Guidance::IsWayBackToStart(double alongMeters) const
{
  // A route ending near its start: its second half.
  if (m_isRound && alongMeters > GetRoute().GetTotalDistanceMeters() / 2)
    return true;
  double stretchBegin = 0;
  for (double const back : m_startReturns)
  {
    if (alongMeters <= back)
      return alongMeters - stretchBegin > back - alongMeters;
    stretchBegin = back;
  }
  return false;
}

template <typename SecondsFrom>
void Guidance::SetLeft(routing::Route const & followed, SecondsFrom && secondsFrom, RouteFollower::State & state) const
{
  state.m_leftMeters = state.m_distanceToEndMeters;
  state.m_leftSeconds = state.m_timeToEndSeconds;
  if (!state.m_offRoute || state.m_finished)
    return;
  double const total = followed.GetTotalDistanceMeters();
  double const rejoinAt = std::clamp(state.m_rejoinRouteMeters, 0.0, total);
  // On flat ground at the user's pace; without a pace learned on the route, at the followed route's average.
  double secondsPerMeter = m_pace ? m_pace->GetFlatSecondsPerMeter() : 0;
  if (secondsPerMeter <= 0 && total > 0)
    secondsPerMeter = followed.GetTotalTimeSec() / total;
  state.m_leftMeters = state.m_rejoinDistanceMeters + (total - rejoinAt);
  state.m_leftSeconds = state.m_rejoinDistanceMeters * secondsPerMeter + secondsFrom(rejoinAt);
}

void Guidance::ApplyPace(location::GpsInfo const & info, RouteFollower::State & state)
{
  if (!m_pace || state.m_finished)
    return;
  double const total = GetRoute().GetTotalDistanceMeters();
  double const passed = std::clamp(total - state.m_distanceToEndMeters, 0.0, total);
  // Only the way along the route, moving, teaches the pace; standing, a detour, a wrong way do not.
  if (state.m_onRoute && !state.m_offRoute && !state.m_wrongWay)
  {
    bool const moving = !info.HasSpeed() || info.m_speed >= PersonalPace::kMovingSpeed;
    m_pace->Update(passed, info.m_timestamp, moving);
  }
  else
  {
    m_pace->Interrupt();
  }
  state.m_timeToEndSeconds = m_pace->GetSeconds(passed, total);
}

double Guidance::GetPlannedArrivalSeconds() const
{
  double const approach = m_approach ? m_approach->GetRoute().GetTotalTimeSec() : 0;
  return (GetSeconds(0, GetRoute().GetTotalDistanceMeters()) + approach) * (1 + m_restRatio);
}

double Guidance::GetSeconds(double fromMeters, double toMeters) const
{
  if (m_pace)
    return m_pace->GetSeconds(fromMeters, toMeters);
  auto const & route = GetRoute();
  return std::max(route_ahead::GetTimeAt(route, toMeters) - route_ahead::GetTimeAt(route, fromMeters), 0.0);
}
}  // namespace wearable
