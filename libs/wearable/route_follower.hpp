#pragma once

#include "routing/route.hpp"
#include "routing/turns.hpp"
#include "routing/vehicle_mask.hpp"

#include "platform/location.hpp"

#include <cstdint>
#include <deque>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace wearable
{
// Guidance along a route built on the watch: the next turn and what is left, from GPS positions.
class RouteFollower
{
public:
  // When to tell about the next turn (by a tap on the wrist), at the distances of the phone's voice.
  enum class Notice
  {
    None,
    // Some hundreds of meters before the turn ("In 300 meters turn right").
    Approaching,
    // At the turn ("Turn right").
    Turn,
    // Going along the route the wrong way ("Make a U-turn"), once each time.
    TurnAround,
    // Off the route for sure: told when it is, then again after 60 s and longer pauses while it lasts.
    OffRoute,
    // Back on the route after being told off it.
    BackOnRoute,
    // At the start of the route after the approach to it: the route begins.
    RouteStart,
  };

  struct State
  {
    // The position matches the route; when it does not for a while, the route should be rebuilt.
    bool m_onRoute = false;
    bool m_finished = false;
    // The next turn: one of the two, a walker's in m_pedestrianTurn but where the line doubles back (a U-turn).
    routing::turns::CarDirection m_turn = routing::turns::CarDirection::None;
    routing::turns::PedestrianDirection m_pedestrianTurn = routing::turns::PedestrianDirection::None;
    uint32_t m_exitNum = 0;
    double m_distanceToTurnMeters = 0;
    std::string m_nextStreet;
    // The turn after the next one when it follows soon, as the phone's "Then…".
    routing::turns::CarDirection m_thenTurn = routing::turns::CarDirection::None;
    routing::turns::PedestrianDirection m_thenPedestrianTurn = routing::turns::PedestrianDirection::None;
    // The next turn's and that "then" turn's places in the route, to tell them apart.
    uint32_t m_turnIndex = 0;
    std::optional<uint32_t> m_thenTurnIndex;
    // A notice at a turn the previous notice at a turn already told as its "then", within Guidance::kQuietSeconds: no
    // voice, the tap of its own side still (a burst of close turns after a reroute, wearos-2 N3; review 6 P1-3).
    bool m_isBrief = false;
    // The next turn in full on the screen, not only its sign (Guidance, wearable::screen::IsTurnPanelDue): near it,
    // or for a few seconds after it was told (the first instruction, "in 250 m…", the notice at it), by the positions'
    // clock.
    bool m_isTurnPanelDue = false;
    double m_distanceToEndMeters = 0;
    double m_timeToEndSeconds = 0;
    // Along a route by the roads to its next stop; none without one, and on the approach (Guidance).
    std::optional<double> m_metersToStop;
    // Of the route passed, from 0 to 1; after a kill of the whole of it (Guidance::SetDoneMeters).
    double m_completion = 0;
    // Off the route: how far it is, to get back to it.
    double m_distanceToRouteMeters = 0;
    // Off the route for sure, not a position or two of GPS drift: for the "off the route" banner and
    // alert and for rebuilding the route.
    bool m_offRoute = false;
    // While off the route: the nearest point of the route ahead of the way done, where to rejoin it, its
    // distance and direction (degrees clockwise from the north), and how far along the route it is.
    m2::PointD m_rejoinPoint;
    double m_rejoinDistanceMeters = 0;
    double m_rejoinBearing = -1;
    double m_rejoinRouteMeters = 0;
    Notice m_notice = Notice::None;
    // A stop of the route was just passed: the guidance goes on to the next one.
    bool m_stopReached = false;
    // On the route but going against it: for the screens, 8 m back; Notice::TurnAround comes once that is sure, 20 m.
    bool m_wrongWay = false;
    // On the approach to the route's start (Guidance): the state is the approach's, m_leftMeters and m_leftSeconds
    // are to the start, m_arrivalSeconds the whole way; the screens say "to the start" on those two (run G7).
    bool m_onApproach = false;
    // The approach ended at this position, at the route's start or joining it (Guidance): the route begins, and with
    // it a workout that waited for it, whatever the notice (a turn due right there is told rather than the start).
    bool m_routeStarted = false;
    // In a break of a way back (Guidance::SetBreaks): the way there is a proposal by the map, not the walked track.
    bool m_isInBreak = false;
    // Off the way for sure where a new one is built from the user, when RouteRebuild's pauses allow (Guidance): off
    // the approach (a new approach), off a route by the roads (a new route) or in a break of a way back (a new way over
    // it); off a track or a trail the way back to it is shown instead.
    bool m_rebuilds = false;
    // For the screens (Guidance): the notice, the panel and the arrow back to the route. Off the route, but not in a
    // break of a way back, where another way than the one proposed is no mistake.
    bool m_isOffRouteShown = false;
    // For the panel (Guidance): how far the route is from the first position off it, where the next turn is no more the
    // one to take; the way back to it once that is sure. On the approach how far that is, or the route itself where it
    // is near. None on it and in a break.
    std::optional<double> m_metersToRouteShown;
    // Not matched, and not off the route: the GPS wanders, the user's own speed and course keep them on it.
    // The next turn is still the one to take.
    bool m_isWander = false;
    // Where it rebuilds: whether the watch has the map there to build from (told by the router, which knows the maps;
    // RouteRebuild starts no later try without it, watchos F14).
    bool m_hasMapHere = true;
    // What is left to show (Guidance): on the approach to the route's start, on the route to its end; off them,
    // with the way back. The distances above stay those of the route itself, for the way done along it.
    double m_leftMeters = 0;
    // Moving time, at the user's pace.
    double m_leftSeconds = 0;
    // To the finish with the user's rests (RestRatio): m_leftSeconds, on the approach with the route's time after it,
    // times 1 + rho; the arrival is now + this.
    double m_arrivalSeconds = 0;
    // Where to show the user (mercator): on the route's line when the position is near enough that the GPS's
    // error explains the difference, the position itself otherwise.
    m2::PointD m_shownPoint;
    bool m_snapped = false;
    // The direction the user goes along the route there, degrees clockwise from the north, when snapped: the route's
    // at a corner the new one at once, not a short piece's across it; the opposite one once the positions go back along
    // it, sooner than m_wrongWay is sure. Negative otherwise, and until the first meters tell which way that is.
    double m_routeBearing = -1;
  };

  RouteFollower(std::shared_ptr<routing::Route> route, routing::VehicleType type);

  State Update(location::GpsInfo const & info);
  // The route is entered here from this fix, partway along it (Guidance's join, its way back past a turn), the user
  // going on along it: matched on from this point.
  void EnterAt(routing::FollowedPolyline::Iter const & iter, location::GpsInfo const & info);
  routing::Route const & GetRoute() const { return *m_route; }
  // Consecutive positions that did not match the route.
  uint32_t GetOffRouteCount() const { return m_offRouteCount; }
  // The direction the user goes off the route for sure, degrees clockwise from the north; none on it or not known.
  std::optional<double> GetOffRouteCourse() const;
  // The same on the route too.
  std::optional<double> GetLastCourse() const;

private:
  Notice GetNotice(routing::turns::TurnItem const & turn, double distanceMeters, double speedMps);
  // Before the turn where its notice is given, for the speed.
  double GetLeadMeters(double speedMps) const;
  // The direction the user goes, degrees clockwise from the north: the GPS's course when moving, else from
  // the last positions; negative when not known.
  double GetCourse(location::GpsInfo const & info, m2::PointD const & position);
  // To the nearest segment of the route, which `segment` gets when given.
  double GetDistanceToRoute(m2::PointD const & point, size_t * segment = nullptr) const;
  // The point to rejoin the route: on it, ahead of the way done (a little behind allowed), the nearest one
  // counting the route it would skip, not the way back of a loop.
  m2::PointD GetRejoinPoint(m2::PointD const & point, double & routeMeters) const;
  // Whether the user has reached the turn, where a track doubles back, and moved away from it.
  bool PassedTurnBack(m2::PointD const & position, uint32_t turnIndex, double accuracyMeters);
  // Going against a track by this course where it turned back on itself just ahead: the point of its way back here.
  std::optional<routing::FollowedPolyline::Iter> GetWayBack(m2::PointD const & position, double course,
                                                            double accuracyMeters) const;
  // The point of the route nearest to the position on it: the matched one, or one just behind, as the matching goes
  // forward only.
  routing::FollowedPolyline::Iter GetPointAt(m2::PointD const & position) const;
  double GetMetersAlong(routing::FollowedPolyline::Iter const & iter) const;
  // Which way along the route the user goes, by the last position on it, this far along it.
  void UpdateGoingBack(double alongMeters, location::GpsInfo const & info);
  // Whether the last positions go back along the route evenly and about as fast as the user went on before, not in a
  // jump: turned around, where the receiver gives no course to tell it.
  bool IsBackAtPace(double alongMeters, location::GpsInfo const & info) const;
  // The user's speed along the route by the last positions at its line; none while they are of too short a time.
  std::optional<double> GetPace() const;
  // The route's direction there.
  double GetBearingAt(routing::FollowedPolyline::Iter const & iter) const;
  // Where the user is by the receiver's own speed and course since the last position at the route's line, without them
  // by GetOwnStep.
  void UpdateReckoned(location::GpsInfo const & info, m2::PointD const & position);
  // Of the way between two positions what the user can have gone themself, by the receiver's speed if any, else by the
  // pace before: farther across the route than that takes them the positions wander.
  m2::PointD GetOwnStep(m2::PointD const & from, m2::PointD const & to, double seconds,
                        std::optional<double> speedMps) const;
  // The user's own speed and course keep them at the route, this far from it by the positions: these wander.
  bool IsWander(double now, double distanceToRouteMeters) const;
  // Whether the user is off the route for sure, by the positions not matched so far; the notices of it.
  void UpdateOffRoute(location::GpsInfo const & info, m2::PointD const & position, State & state);

  std::shared_ptr<routing::Route> m_route;
  routing::VehicleType m_type;
  double m_matchingThresholdMeters;
  // A loop ends by the straight line to its end only past this far along it: half the way from where it last passed
  // its start (a figure-8's middle) to its end, not at its start or the crossing. So does a track that passes its end
  // on its way, wherever the route along it starts.
  std::optional<double> m_loopFinishMeters;
  uint32_t m_offRouteCount = 0;
  State m_last;

  // Since when and where the positions do not match the route, how many; whether that is told, when next.
  struct OffRouteRun
  {
    double m_startTime = 0;
    m2::PointD m_startPoint;
    uint32_t m_positions = 0;
  };
  std::optional<OffRouteRun> m_offRouteRun;
  // From the last position at the route's line, moved on by the speeds and the courses since, without them by the
  // user's own steps; none while neither these nor a pace are known.
  struct Reckoned
  {
    m2::PointD m_point;
    // Seconds moving since then: standing adds no error.
    double m_movingSeconds = 0;
    // At the last position, meters a second to the east and to the north; none without a course.
    double m_time = 0;
    std::optional<m2::PointD> m_velocity;
    // The begin of the step by the positions: when, the position and m_point then.
    double m_stepTime = 0;
    m2::PointD m_stepPosition;
    m2::PointD m_stepPoint;
  };
  std::optional<Reckoned> m_reckoned;
  // The last positions at the route's line, in order.
  struct Along
  {
    double m_time = 0;
    double m_meters = 0;
  };
  std::deque<Along> m_alongs;
  bool m_offRouteConfirmed = false;
  // Whether the alert of this time off the route was given; positions in a row back on the route; since when
  // the user is back on it (the alerts go on by their pauses after short returns).
  bool m_offRouteNoticeGiven = false;
  uint32_t m_backOnRoutePositions = 0;
  std::optional<double> m_backOnRouteTime;
  double m_nextOffRouteNoticeTime = 0;
  double m_offRouteRepeatSeconds = 0;
  // Off the route, the positions of the last kStandingWindowSeconds and the one before them: a repeat waits while the
  // user stands.
  std::deque<std::pair<double, m2::PointD>> m_recentPositions;

  // Positions in a row going against the route, where the first of them was, and the last one a course was
  // taken from.
  uint32_t m_wrongWayCount = 0;
  std::optional<m2::PointD> m_wrongWayStart;
  double m_wrongWayStartTime = 0;
  bool m_turnAroundGiven = false;
  std::optional<m2::PointD> m_courseAnchor;
  // The last one known; negative before.
  double m_lastCourse = -1;
  // The next turn when the line doubles back there, and how near it the user has come.
  std::optional<std::pair<uint32_t, double>> m_turnBack;
  // Meters along the route of the last position not going against it, and from the one before to it.
  double m_forwardMeters = 0;
  double m_forwardStepMeters = 0;

  // Going back along the route or on, not known at first; the farthest the user came that way (at first where the user
  // was), meters along the route, and the positions in a row short of it since.
  std::optional<bool> m_isGoingBack;
  std::optional<Along> m_farthest;
  // The pace on the way there.
  double m_farthestPace = 0;
  uint32_t m_returnPositions = 0;
  // Going back: where the user turned, the pace before it, and whether IsBackAtPace was so since.
  Along m_turned;
  double m_turnedPace = 0;
  bool m_isBackAtPace = false;
  // Going back by the receiver's own course too; where it gives none, evenly at the user's pace.
  bool m_isTurnedBack = false;

  // The turn notices were given for.
  uint32_t m_noticeTurn = std::numeric_limits<uint32_t>::max();
  bool m_approachingGiven = false;
  bool m_turnGiven = false;
};

// Where the route comes back within `meters` of its start after leaving it, meters along it, in order: a loop's end, a
// figure-8's middle.
std::vector<double> GetStartReturns(routing::Route const & route, double meters);

std::string DebugPrint(RouteFollower::Notice notice);
}  // namespace wearable
