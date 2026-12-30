#pragma once

#include "wearable/personal_pace.hpp"
#include "wearable/route_follower.hpp"

#include "routing/routing_callbacks.hpp"

#include "kml/type_utils.hpp"

#include <deque>
#include <memory>
#include <optional>
#include <vector>

namespace wearable
{
// Guidance along a route with the approach to its start (RouteBuilder::BuildApproach): the approach first, as a route
// of its own, then the route from its start. The approach is not part of the route: the route's length, time, heights
// and progress are its own. It ends at the route's start (within 25 m of it), with Notice::RouteStart; a user who
// reaches the start another way ends it as well, and so does one who joins the route along it (two positions in a row
// within its matching corridor, going along it): the route then goes on from there (C0-1). On the approach a position
// within the route's corridor is never off the way (run G2), nor going the wrong way where the route may be joined, and
// nothing is told of being off the approach or back on it: the approach is rebuilt quietly. Joined only where the route
// first passes the user going that way, searching forward from its progress, and never on a way back to its start (the
// second half of a part of the route that ends there, as a loop's return, or of a route that ends within 300 m of it
// and is 4 times longer than that): a loop, a figure-8 or an out-and-back entered along its way back still leads to its
// start.
//
// What is left (State::m_leftMeters, m_leftSeconds), shown with the arrival, counts the way the user has to go:
// off the route (or the approach) for sure, the way back to the point to rejoin it in a straight line, at the
// user's pace on flat ground, plus the rest from that point, until a route rebuilt from where the user is
// replaces it. Before that is sure, a position or two of drift, the user may still be on it: the route's own. The
// arrival (State::m_arrivalSeconds) adds the user's rests to it, and on the approach the route after it.
// Where a trail or a track followed from the user is entered (run G3: a 63.6 km trail passing 1 km away was approached
// by 85 km to its far start): at the point of its lines nearest to the user when the start of the line it follows is
// more than kEnterNearestRatio times as far and at least kEnterNearestMinGainMeters farther, straight; else at that
// start, as before. Chosen from the lines before anything is built, so a far approach that fails or times out does not
// decide it (review 9 P1-3). Not for a route the user built from A to B, a tapped point of a trail or a recovered line.
// Our choices: 3 times and 2 km (some 25 min more on foot to reach the start), so that a short trail whose start is a
// few hundred meters off is still walked whole. From the entry, a line that ends near its start (a loop, an
// out-and-back: Guidance's round) goes the whole way round in its own direction, back to the entry, entered on its way
// out where it passes as near (within kSameLegMeters) on its way back: never a loop cut to its rest (review 9 P0-1).
// Else the line followed goes on to its end, and another line of the trail (a trail of the map is often many lines:
// Marienpilgerweg 15, its longest 70 km from a park its other line passes at 190 m) the way with more of it ahead
// (21.4 km rather than 2.3 km; a line's own direction says little, Wörthersee Radweg's would leave 0.5 km).
double constexpr kEnterNearestRatio = 3;
double constexpr kEnterNearestMinGainMeters = 2000;
// The two ways of an out-and-back: one path, its two sides or a path beside it (our choice).
double constexpr kSameLegMeters = 50;

bool IsNearestEntryWorth(double startMeters, double nearestMeters);

struct LineToFollow
{
  // From its first point, with its heights: built with the approach to that point.
  kml::TrackGeometry m_track;
  // Entered at its point nearest to the user (the first of m_track) rather than at the start of the line.
  bool m_entersAtNearest = false;
};

// A track in the direction to go, from its first point unless entered at its nearest point.
LineToFollow ChooseTrackEntry(kml::TrackGeometry const & track, m2::PointD const & user, bool fromStart);
// A trail of these lines (none shorter than 2 points), with no tapped point: its longest line from its end nearer to
// the user (as RouteBuilder::BuildTrailRoute without an entry) unless entered at its nearest point; `isReversed`: the
// other way, asked by the user.
LineToFollow ChooseTrailEntry(std::vector<kml::TrackGeometry> lines, m2::PointD const & user, bool fromStart,
                              bool isReversed = false);

// "To here" of a trail: the point of its lines nearest to where the user comes from, straight; the router takes it to a
// road from there. Nearer than this the user is on the trail and no route is built, as a stop is reached.
double constexpr kOnTrailMeters = 25;

struct TrailPoint
{
  bool IsOnTrail() const { return m_meters < kOnTrailMeters; }

  m2::PointD m_point;
  double m_meters = 0;
};

// Of all the lines: the map has a trail in pieces, and those of the neighbour maps with it (RouteBuilder::BuildTrail).
// None without a line.
std::optional<TrailPoint> GetNearestTrailPoint(std::vector<kml::TrackGeometry> const & lines, m2::PointD const & user);

// A part of a way back whose walked way is not known (WayBack::m_breaks), from and to in meters along the route.
struct RouteBreak
{
  double m_fromMeters = 0;
  double m_toMeters = 0;

  bool operator==(RouteBreak const &) const = default;
};

class Guidance
{
public:
  Guidance(std::shared_ptr<routing::Route> route, routing::VehicleType type,
           std::shared_ptr<routing::Route> approach = nullptr);

  // In the first kQuietSeconds of a guidance (from its first position after a route or an approach was built or
  // rebuilt), after the first turn notice no other turn's first notice ("in 200 m…") is given, and a notice at a turn
  // the previous notice at a turn already told as its "then" is brief (State::m_isBrief: no voice, its side's tap): the
  // way back to a route often turns several times within a few meters, which made a burst of prompts after a reroute
  // (wearos-2 N3: four in 6 s). No turn goes untold (review 5, P2-1).
  static double constexpr kQuietSeconds = 10;

  // A navigation starts only from a position this recent (run G5: with the location turned off it started from the
  // last known one): an older one may be far from the user, and the start waits for the next. Our choice: 10 min, as a
  // walker standing at the trailhead gets no new position with the distance filter and must still start.
  static double constexpr kMaxStartPositionAgeSeconds = 600;
  static bool IsFreshForStart(double positionAgeSeconds)
  {
    return positionAgeSeconds >= 0 && positionAgeSeconds <= kMaxStartPositionAgeSeconds;
  }

  RouteFollower::State Update(location::GpsInfo const & info);

  // A new approach from where the user is, after leaving the last one; null: the route starts here. The positions
  // gathered to join the route stay (run G2: a rebuild while the user walked onto the route restarted the join).
  void SetApproach(std::shared_ptr<routing::Route> approach);
  // The result of RouteBuilder::BuildApproach from where the user is: a failed build keeps the last approach,
  // still the way to the start, rather than taking the user straight to the finish.
  void OnApproachBuilt(routing::RouterResultCode code, std::shared_ptr<routing::Route> approach);
  bool IsOnApproach() const { return m_approach.has_value(); }

  // The breaks of a way back (RouteBuilder::BuildWayBack), in their order. In one the route is only a proposal, as an
  // approach is: off it nothing is told, nor coming back to it, and a new way over it is asked for (State::m_rebuilds;
  // RouteBuilder::RebuildWayBack); the turns are told as on the rest of the route.
  void SetBreaks(std::vector<RouteBreak> breaks) { m_breaks = std::move(breaks); }
  std::vector<RouteBreak> const & GetBreaks() const { return m_breaks; }
  // The break the last position is in; none on the walked track.
  std::optional<size_t> const & GetCurrentBreak() const { return m_currentBreak; }
  routing::Route const * GetApproach() const { return m_approach ? &m_approach->GetRoute() : nullptr; }
  routing::Route const & GetRoute() const { return m_route.GetRoute(); }
  // Of the route, or of the approach while on it.
  uint32_t GetOffRouteCount() const;
  // Of the same, for the way built anew from there (RouteBuilder::Build).
  std::optional<double> GetOffRouteCourse() const;
  // On the route too: for the one without a stop the user skips and goes on, which should not turn them around.
  std::optional<double> GetLastCourse() const;

  // The user's pace on the route's grades: the route's time to its end is the user's, learned on the way.
  void SetPace(PersonalPace && pace) { m_pace = std::move(pace); }
  PersonalPace const * GetPace() const { return m_pace ? &*m_pace : nullptr; }
  // The user's seconds between two distances along the route; the router's without a pace.
  double GetSeconds(double fromMeters, double toMeters) const;

  // The user's rests over the moving time (RestRatio::Get) the arrival counts; 0 until set (the ruler).
  void SetRestRatio(double ratio) { m_restRatio = ratio; }
  double GetRestRatio() const { return m_restRatio; }
  // The way done along the line this one is the rest of, after a kill (WorkoutSession::GetDoneBeforeMeters):
  // State::m_completion goes on from it.
  void SetDoneMeters(double meters) { m_doneMeters = meters; }
  // The roads this route is another way than (RouteBuilder::GetRoads), empty for a usual one. The user refused them:
  // each route built anew on the outing takes them as this one did, else it turns back to them.
  void SetKnownRoads(std::string roads) { m_knownRoads = std::move(roads); }
  std::string const & GetKnownRoads() const { return m_knownRoads; }
  // The arrival (State::m_arrivalSeconds) of the last position with the rest ratio set since: while the user stands,
  // no position comes, and the pause under way, set as it grows, is counted second by second. At the next position the
  // same, less the way done: no jump when the user moves off.
  // Before the first position, the planned one.
  double GetArrivalSeconds() const
  {
    return m_toFinishSeconds ? *m_toFinishSeconds * (1 + m_restRatio) : GetPlannedArrivalSeconds();
  }
  // The arrival of the route before it is followed: its time at the user's pace and the approach's by the router's,
  // with the rests (the route's overview, the sunset at the start).
  double GetPlannedArrivalSeconds() const;
  // From the user to a place this far along the route: what is left (State::m_leftMeters, m_leftSeconds), the approach
  // or the way back to the route included, with the route up to the place, and the user's rests (Ahead, run 2 N6). From
  // the approach's beginning before the first position; 0 for a place passed.
  struct Way
  {
    double m_meters = 0;
    double m_seconds = 0;
  };
  Way GetWayTo(double routeMeters) const;

private:
  routing::VehicleType m_type;
  RouteFollower m_route;
  std::optional<RouteFollower> m_approach;
  // On the approach, the last positions within the route's corridor, the latest last.
  std::deque<m2::PointD> m_nearPositions;
  // Going against the approach where the route may be joined: told only if it lasts away from there.
  bool m_isTurnAroundHeld = false;
  // Where the route comes back to its start after leaving it, meters along it.
  std::vector<double> m_startReturns;
  // The route ends within kRoundMeters of its start and is kRoundLengthFactor times longer than that.
  bool m_isRound = false;

  // How near the route is to a position on the approach.
  struct NearRoute
  {
    // For a position within the route's corridor.
    std::optional<double> m_meters;
    // Of a part of the route that may be joined, not a way back to its start.
    bool m_isJoinable = false;
  };
  // Where this position, with the last ones, joins the route itself while on the approach.
  std::optional<routing::FollowedPolyline::Iter> JoinsRoute(location::GpsInfo const & info, m2::PointD const & position,
                                                            NearRoute & near);
  // Whether a point this far along the route is on a way back to its start: the second half of a part that ends back
  // there, or of a route that ends within kRoundMeters of it.
  bool IsWayBackToStart(double alongMeters) const;

  // Finds the break the position is in and keeps quiet about leaving it.
  void ApplyBreaks(RouteFollower::State & state);
  std::vector<RouteBreak> m_breaks;
  std::optional<size_t> m_currentBreak;
  // Off the route was told since the user left it: only then coming back is.
  bool m_isOffRouteTold = false;
  // Off the route since a break: not shown (RouteFollower::State::m_isOffRouteShown).
  bool m_isOffInBreak = false;

  std::optional<PersonalPace> m_pace;
  double m_restRatio = 0;
  double m_doneMeters = 0;
  std::string m_knownRoads;
  // Moving seconds to the finish at the last position, the route after the approach included; 0 once finished, none
  // before the first position.
  std::optional<double> m_toFinishSeconds;
  // What is left at the last position: to the route's start while on the approach, else to its end.
  std::optional<Way> m_left;

  std::optional<double> m_firstTime;
  bool m_quietNoticeGiven = false;
  // The "then" turn of the last turn notice, shown with it.
  std::optional<uint32_t> m_shownThenTurn;
  // When the next turn was last told for the screen (State::m_isTurnPanelDue): the first instruction, "in 250 m…", the
  // notice at the turn.
  std::optional<double> m_turnToldTime;

  RouteFollower::State Follow(location::GpsInfo const & info);
  // Learns the pace from a position on the route and tells the time to its end at it.
  void ApplyPace(location::GpsInfo const & info, RouteFollower::State & state);
  // What is left of the followed route (the approach or the route), with the way back when off it; the seconds
  // from a distance along it to its end.
  template <typename SecondsFrom>
  void SetLeft(routing::Route const & followed, SecondsFrom && secondsFrom, RouteFollower::State & state) const;
};
}  // namespace wearable
