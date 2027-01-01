#pragma once

#include "routing/vehicle_mask.hpp"

#include "platform/location.hpp"

#include "geometry/latlon.hpp"
#include "geometry/point2d.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <utility>
#include <vector>

namespace wearable
{
// Where a recovered navigation goes on along its followed line (review 2 P1-6): searched only forward from where the
// journal's progress left it (passedMeters from the line's start), within max(1 km, twice the way from there to the
// user), the first point within 25 m of the user, else the nearest one, so that a loop or an out-and-back killed near
// its start or its turn does not snap to the finish or the way back, also when the way back passes a few meters
// nearer (review 2 R3-10). An index from 0 up to the line's size - 2: a line of one point is none.
// A step this long or longer is a gap of the GPS, not one of its steps.
double constexpr kGapSeconds = 10;
// The fastest the workout's way across a gap of the GPS goes on average: this share of the user's own moving speed over
// the window before the gap (review 7 P1-1: runners record as a walk, at 3.5-5 m/s), kept between the bounds of the way
// of travel, the upper one with less than kGapSpeedMinHistorySeconds of moving before it. Faster is a subway, a bus, a
// train or a car, even a city bus at 4-6 m/s after a walk: the gap is no part of the workout, neither its way nor its
// time (review 6 follow-up).
double constexpr kGapSpeedShare = 1.5;
double constexpr kGapSpeedWindowSeconds = 120;
double constexpr kGapSpeedMinHistorySeconds = 30;
struct GapSpeedBounds
{
  // A brisk jog on foot (3 m/s, 10.8 km/h), a fast ride by bicycle (15 m/s, 54 km/h).
  double m_min = 0;
  // A run (6 m/s, 21.6 km/h), a descent by bicycle (20 m/s, 72 km/h).
  double m_max = 0;
};
GapSpeedBounds GetGapSpeedBounds(routing::VehicleType type);
// Faster than this from the last position is a position fixed anew (a jump, another source), not a way done: 12 m/s on
// foot, 30 m/s by bicycle.
double GetPositionSpeed(routing::VehicleType type);

size_t GetResumeIndex(std::vector<ms::LatLon> const & line, double passedMeters, ms::LatLon const & user);
// The rest of the line a recovered navigation follows from there (C0-1), with no approach to a start behind: it
// begins at the point of the line nearest to the user around GetResumeIndex's vertex, so that a turn at that vertex,
// still ahead, stays a turn. At least two points for a line of two or more.
std::vector<ms::LatLon> GetResumeLine(std::vector<ms::LatLon> const & line, double passedMeters,
                                      ms::LatLon const & user);

// How a recovered navigation goes on, from the route it followed (both watches keep it as FollowedRoute: its line, by
// the roads or not, its stops not passed, its finish the line's end, whether it was still on the approach to its start)
// and the journal (its progress). Both watches only build what this says.
struct ResumeCourse
{
  // Built anew by the roads from the user to the finish through the stops left; else the line is followed.
  bool m_byRoads = false;
  // By the roads, killed on the approach: through the route's start first, the approach to it again (C7).
  std::optional<ms::LatLon> m_start;
  // Followed: from its first point, with the approach to it from the user or none.
  std::vector<ms::LatLon> m_line;
  bool m_hasApproach = false;
};
// A route by the roads is built again as a reroute (C1); killed on the approach, through its start. A trail or a track
// goes on from where the user is on it, searched forward from the progress (GetResumeLine), with no approach to a start
// behind (C0-1); killed on the approach, the whole line with the approach to its start again (or a join, Guidance).
// isOnApproach: until the start is reached or the line joined, whether the workout counts the approach or waits for the
// start. The journal tells only of one that waits: a route kept by an older version tells no more than that.
ResumeCourse GetResumeCourse(std::vector<ms::LatLon> const & line, bool byRoads, bool isOnApproach, double passedMeters,
                             ms::LatLon const & user);

// Which positions of a workout make its way: the route saved with the workout (to Health on watchOS, to
// Health Connect on Wear OS) and the distance done. A position is kept when it is accurate enough, later than the
// last kept one, far enough from it not to be the GPS's jitter (max(3 m, half the accuracy), V-10) and not a jump
// faster than the way of travel allows; after a jump that the next positions confirm, the way goes on from its
// first position, the jump not counted. Standing, the GPS's jitter makes steps longer than that gate: while the last
// positions zigzag (got less than 0.4 of their path away from where they were), no step is kept; once they go somewhere
// again, the way from the last kept position is. The last positions are the last 4, over 10 s at least (review 2 R3-3:
// a window of minutes judged a running track's lap, a block or switchbacks a zigzag); the last 3 alone are judged too,
// so that a straight way before the stop does not hide the jitter. The zigzag is judged only when nothing says the user
// moves: not with a trusted Doppler speed at or above the stop's, nor, without one, with the motion coprocessor moving
// (the GPS's own speed first: the motion's word comes late at a stop). With the motion still and no such speed no step
// is kept: the way from the last kept position counts once moving again. The first outlier after a stop is a step like
// any other: up to about half the filter is counted.
class WorkoutRouteFilter
{
public:
  explicit WorkoutRouteFilter(routing::VehicleType type);

  // The motion coprocessor: still or moving, none when not known.
  void SetMotion(std::optional<bool> isStill) { m_isStill = isStill; }
  // The fastest way across a gap of the GPS that counts (kGapSpeedShare of the user's speed before it).
  void SetGapSpeed(double mps) { m_gapSpeedMps = mps; }

  // True when the position is kept for the way. While paused nothing is kept or added. The GPS's speed when it is
  // trusted (PositionQuality::GetTrustedSpeed), negative otherwise.
  bool Add(location::GpsInfo const & info, bool paused = false, double trustedSpeed = -1);
  // Accurate enough to be kept for the way.
  static bool IsAccurate(location::GpsInfo const & info);
  // Moving again after an auto-pause: the way from the stop added, the position kept when accurate enough (true).
  bool Resume(location::GpsInfo const & info, double awayMeters);
  // The way Resume would add, and when it began (the last position kept); none after a Restart.
  struct WayFromLast
  {
    double m_meters = 0;
    double m_since = 0;
  };
  std::optional<WayFromLast> GetWayFromLast(m2::PointD const & point) const;
  // Going on after the user's pause: the next position starts a new stretch, the gap not counted.
  void Restart();
  // While held, the way is set aside instead of counted: faster than the kind goes, it may be a vehicle's. Released, it
  // is counted after all (a sprint, a descent); dropped, it never is.
  // From the way counted at `fromMeters` (the fast stretch began then): that much is set aside too.
  void Hold(double fromMeters);
  void Release();
  void DropHeld();
  bool IsHolding() const { return m_isHolding; }
  // The way held aside, shown while it may still count.
  double GetHeldMeters() const { return m_heldMeters; }
  // Along the kept positions.
  double GetDistanceMeters() const { return m_distanceMeters; }
  // By the last position kept, 0 for the first one.
  double GetLastAddedMeters() const { return m_lastAddedMeters; }
  // The last position kept does not go on from the one before in the way: the first, after a gap faster than
  // the workout, a pause by hand or a resume without a way. The track breaks there (run report W3).
  bool StartsStretch() const { return m_startsStretch; }

  struct Fix
  {
    m2::PointD m_point;
    double m_time = 0;
  };
  // The last position kept confirmed a jump: where the way goes on from, the start of a stretch to it.
  std::optional<Fix> const & GetConfirmedJump() const { return m_confirmedJump; }
  // The last positions are a jump away, not confirmed yet.
  bool IsJumpPending() const { return m_jump.has_value(); }
  // The first and the last of these, none without a jump pending.
  std::optional<std::pair<Fix, Fix>> GetPendingJump() const
  {
    return m_jump ? std::make_optional(std::make_pair(*m_jumpStart, *m_jump)) : std::nullopt;
  }
  // The time of the last position before the last jump that went on with the way.
  double GetSeenBeforeJump() const { return m_seenBeforeJump; }

private:
  static bool IsReachable(Fix const & from, Fix const & to, double maxSpeedMps);
  // The positions of the last seconds zigzag: the GPS's jitter, not a way.
  bool IsJitter() const;
  void ClearRecent();

  double m_maxSpeedMps;
  // Across a gap of the GPS, a way faster than this is not counted (kGapSpeedShare): the session's, else the upper
  // bound.
  double m_gapSpeedMps;
  double const m_stopSpeedMps;
  std::optional<bool> m_isStill;
  std::optional<Fix> m_last;
  // Positions after a jump, each reachable from the one before: once enough, the way goes on from them.
  std::optional<Fix> m_jump;
  std::optional<Fix> m_jumpStart;
  // Much faster than the way of travel, not a descent at its edge.
  bool m_isFarJump = false;
  std::optional<Fix> m_confirmedJump;
  double m_seenBeforeJump = 0;
  uint32_t m_jumpCount = 0;
  // The reachable positions of the last seconds and one before them, kept or not, with the path along them.
  std::deque<Fix> m_recent;
  double m_recentPath = 0;
  double m_distanceMeters = 0;
  bool m_isHolding = false;
  bool m_startsStretch = true;
  double m_heldMeters = 0;
  double m_lastAddedMeters = 0;
};
}  // namespace wearable
