#pragma once

#include "wearable/activity_journal.hpp"
#include "wearable/barometer.hpp"
#include "wearable/position_quality.hpp"
#include "wearable/power_policy.hpp"
#include "wearable/workout_analysis.hpp"
#include "wearable/workout_events.hpp"
#include "wearable/workout_metrics.hpp"
#include "wearable/workout_route.hpp"

#include "geometry/latlon.hpp"

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace wearable
{
// The owner's open questions (docs/wearables_review/12_journal_session_design.md §6), each answered here by the
// simplest safe default until the owner decides:
// 1. The time between a kill and the relaunch is a pause, not moving time.
bool constexpr kRelaunchGapIsPause = true;
// 2. The distance shown and saved is the session's own on both watches; Health keeps its own figure inside Health.
// 3. After a reboot, with no Health session to recover, the outing is saved to the app's history only.
// 4. A finished journal is deleted when its summary is saved.
// 5. After a relaunch the user is always asked: Resume, Save or Discard.
// (2-5 are the platforms': Navigator.swift and Navigator.kt with their recovery notes.)

namespace workout_session
{
// The kind is the way of travel the user chose, never the map's style (C0-7) nor a trail or a track followed: by
// bicycle a ride, on foot a walk.
WorkoutKind GetKind(routing::VehicleType vehicle);
// What a hardware button starts a recording as (Wear OS's STEM button, the Ultra's Action button): the kind last chosen
// in the recording menu, kept by the platform as its number; a walk before any, for the retired hike's number, or for
// a number not known.
WorkoutKind GetStartKind(int lastChosen);
}  // namespace workout_session

// A workout's state from its inputs: the time moving and paused, the way, the laps, the samples for the charts and
// the live values. Every input becomes a journal record first, quantized as the file keeps it, and only that record
// changes the state: replaying the file gives the same state, which is how a workout killed with its app is
// recovered. Times are seconds of the platform's monotonic clock that counts in sleep; wall time is only for the
// start, the anchors and Health. Not thread-safe: the platform calls it on one queue.
class WorkoutSession
{
public:
  struct Config
  {
    WorkoutKind m_kind = WorkoutKind::Walk;
    routing::VehicleType m_vehicle = routing::VehicleType::Pedestrian;
    // The user's setting, for a walk and a ride alike.
    bool m_autoPause = false;
    // Without a route: back at the start is told.
    bool m_isFree = false;
    // 0: no laps by distance.
    double m_lapUnitMeters = 0;
    double m_distanceFilterMeters = 0;
    std::string m_routeId;
  };

  enum class State : uint8_t
  {
    Running,
    AutoPaused,
    ManuallyPaused,
    Ended,
  };

  struct Event
  {
    enum class Type : uint8_t
    {
      Paused,
      Resumed,
      Lap,
      BackAtStart,
      // A pause the GPS's silence began, taken back when positions came back far enough away while the motion said
      // moving: no stop after all (its Paused told before). The watches go on, the Health session too, with no tap.
      Withdrawn,
    };

    Type m_type = Type::Paused;
    // The effective session time, not the time it was noticed.
    double m_seconds = 0;
    // A pause or a resume by the user, a lap by hand.
    bool m_byUser = false;
    workout_events::Lap m_lap;
    // A Resumed that ends a pause provisional until then (IsPauseProvisional): it was a stop after all, from this
    // session time. A watch that held Health's pause back adds the pause and the resume then (review 7 P2).
    std::optional<double> m_settledSince;

    bool operator==(Event const &) const = default;
  };

  struct Snapshot
  {
    State m_state = State::Running;
    double m_movingSeconds = 0;
    // What the screens show of the moving time (C0-8): never less than shown before. A stop told late is dated back
    // to its start, which takes seconds off the moving time; the shown one holds until the moving time catches up,
    // rather than running backwards. But for a vehicle and a gap of the GPS faster than the workout: their time
    // goes back in one step (review 9 P2), or it would stand for as long while the way goes on (run report wearos-2).
    // The moving time itself, for the numbers, is m_movingSeconds.
    double m_shownMovingSeconds = 0;
    double m_totalSeconds = 0;
    double m_meters = 0;
    // m/s; the pace is 1000 / v on the platform's label, none below workout_metrics::kMinPaceSpeed.
    std::optional<double> m_currentSpeed;
    // No position for PositionQuality::GetLostSeconds while running or auto-paused: the values and the guidance are
    // not current, and the stop may be the GPS's, not the user's (V-17).
    bool m_positionLost = false;
    // Moving by the same stop as auto-pause's (also when it is off), and not lost: the position's arrow (Review 2
    // P1-10).
    bool m_isMoving = false;
    std::optional<double> m_averageSpeed;
    std::optional<double> m_altitude;
    std::optional<double> m_ascent;
    std::optional<double> m_descent;
    std::optional<double> m_heartRate;
    int m_lapCount = 0;

    bool operator==(Snapshot const &) const = default;
  };

  struct TrackPoint
  {
    double m_lat = 0;
    double m_lon = 0;
    std::optional<double> m_altitude;
    // Session seconds, moving or not: ToWallMs gives the time of day.
    double m_seconds = 0;
    // The way from the point before is not counted (a jump, a vehicle, a pause by hand): the track breaks here, and its
    // length within the stretches is the distance (run report W3).
    bool m_startsStretch = false;

    bool operator==(TrackPoint const &) const = default;
  };

  // A place the user marked, numbered from 1 within the outing.
  struct Mark
  {
    int m_number = 0;
    ms::LatLon m_position;
    // Session seconds: where on the track it is, also where the track passes it twice.
    double m_seconds = 0;

    bool operator==(Mark const &) const = default;
  };

  struct Summary
  {
    int64_t m_wallStartMs = 0;
    int64_t m_wallEndMs = 0;
    double m_movingSeconds = 0;
    double m_totalSeconds = 0;
    double m_meters = 0;
    std::optional<double> m_ascent;
    std::optional<double> m_descent;
    std::optional<double> m_averageHeartRate;
    std::optional<double> m_maxHeartRate;
    // For workout_analysis: splits, zones, terrain.
    std::vector<WorkoutPoint> m_samples;
    // The positions WorkoutRouteFilter kept.
    std::vector<TrackPoint> m_track;
    std::vector<workout_events::Lap> m_handLaps;
    // Session seconds, auto and manual.
    std::vector<std::pair<double, double>> m_pauses;

    bool operator==(Summary const &) const = default;
  };

  // An empty journalPath: nothing is written (tests). A journal that cannot be made leaves the workout unrecorded.
  WorkoutSession(Config const & config, std::string const & journalPath, double monoNow, int64_t wallNowMs);
  ~WorkoutSession();

  // The state the records lead to; writes nothing. The events it went through, for tests, when asked.
  static std::unique_ptr<WorkoutSession> Replay(activity_journal::Contents const & contents,
                                                std::vector<Event> * events = nullptr);
  // Reads the journal, cuts its torn tail, replays it, appends a relaunch anchor and goes on writing. The time since
  // the last record is a pause (kRelaunchGapIsPause): the session is ManuallyPaused unless it had ended. None
  // without a usable journal.
  static std::unique_ptr<WorkoutSession> Recover(std::string const & journalPath, double monoNow, int64_t wallNowMs);
  // A navigation on the approach to its route's start, not counted: the journal of its header alone, marked so, for a
  // kill on the approach to keep the outing (C7). The session itself begins at the route's start, writing anew.
  static bool JournalWaiting(Config const & config, std::string const & journalPath, int64_t wallNowMs);
  // Recovered from such a journal: still on the approach, to be led on to the route's start.
  bool IsWaitingForRoute() const { return m_header.m_waitsForRoute; }

  // `isEarlier`: it came in one batch with later ones, which follow in their order: for the way only, dropped when from
  // before the start, the relaunch or the end of the last pause. The newest one of the batch ends it, without the flag.
  void OnFix(double mono, activity_journal::Fix const & fix, bool isEarlier = false);
  void OnHeartRate(double mono, double bpm);
  // The barometer's air pressure, Pa, at the rate the watch gives it, and the air's temperature when the watch
  // measures one: at most one each activity_journal::kPressureIntervalMs is journaled.
  void OnPressure(double mono, double pascals, std::optional<double> celsius = {});
  // Only the distance filter and a rest of the GPS (coarse positions) are used and journaled, when they change. Told
  // with each position and whenever the plan changes: on a rest no position comes to tell it.
  void OnPowerPlan(double mono, PowerPlan const & plan);
  // The motion coprocessor's still or moving, when it changes, none once its updates stop (review 2 R3-6): a GPS
  // silent while the user moves is lost, while the user stands it is a stop.
  void OnMotion(double mono, std::optional<bool> isStill);
  // How far along the followed route's line, in meters from its start; zero for a new line. Journaled when it comes
  // on or goes back by 25 m, or goes back to 0: a recovered navigation goes on from there (review 2 P1-6).
  void OnProgress(double mono, double passedMeters);
  // The barometer gives the heights now: the platform reads the terrain's height under each position for its offset and
  // tells it by OnTerrain. Without it, the heights are as before (D-C).
  bool WantsTerrain(double monoNow) const;
  // The terrain's height under the position at these coordinates, read for it: taken only for the last position.
  void OnTerrain(double mono, double lat, double lon, double meters);
  // The last progress journaled; none without a route followed.
  std::optional<double> GetPassedMeters() const { return m_passedMeters; }
  // Along the line followed when the app was killed, up to there: a recovered navigation follows the rest of it as a
  // new line, and the way done on it goes on from this (Guidance::SetDoneMeters). After more kills their sum; 0 once
  // another line is followed.
  double GetDoneBeforeMeters() const { return m_doneBeforeMeters; }
  // The guidance reached the end of its route: whether the outing ends there, as at any finish and back at the start.
  // Back at a mark it goes on, without the route. `backMark`: BackChoice::m_mark of a way back, none for another route.
  bool OnArrival(double mono, std::optional<int> backMark);
  // Not a recording: begun with a route, and not going on without one since a mark (OnArrival). For the recovery's
  // question, and to tell a route that could not be read back.
  bool IsNavigation() const { return !m_header.m_isFree && !m_isRouteOver; }
  // By the user, journaled: the auto-pause never resumes it, only the user's resume does; a recovery keeps it.
  void SetPaused(double mono, bool paused);
  // ManuallyPaused by the user's SetPaused, not by a relaunch's gap (the recovery's question).
  bool IsPausedByUser() const { return m_state == State::ManuallyPaused && m_isPausedByUser; }
  // AutoPaused by the GPS's silence while the motion says moving, not settled yet: it may be withdrawn when positions
  // come back (no stop after all). The watches hold Health's pause back meanwhile and apply it, dated at
  // GetPauseStartSeconds, once settled as a stop.
  bool IsPauseProvisional() const
  {
    return m_state == State::AutoPaused && m_silencePause && m_silencePause->m_isMovingThroughout;
  }
  // The session seconds the pause under way began at (dated back as the core dates it); none while going on.
  std::optional<double> GetPauseStartSeconds() const { return m_pauseStart; }
  // The pauses ended, from and to in session seconds, auto and by hand (a withdrawn one is not among them).
  std::vector<std::pair<double, double>> const & GetPauses() const { return m_pauses; }
  workout_events::Lap MarkLap(double mono);
  // The user marks the position the watch shows, also while paused. Within kSameMarkMeters of the last mark it is that
  // mark again (pressed twice): nothing is journaled, m_isNew is false. None once ended.
  // While the position is lost the one shown is of a place left behind: the mark waits and is placed at the next
  // position (at the last one known when the outing ends first), until then it is not among GetMarks and any press is
  // that mark again. So does one without a position: none shown yet, at the start or after a relaunch. It is dropped
  // when the outing ends without any.
  struct Marked
  {
    Mark m_mark;
    bool m_isNew = false;
    bool m_isWaiting = false;
  };
  std::optional<Marked> DropMark(double mono, std::optional<ms::LatLon> const & position);
  // Our choice: two positions of a watch standing at one place lie 5-10 m apart under trees, rarely 15.
  static double constexpr kSameMarkMeters = 15;
  // In their order, a recovery's too.
  std::vector<Mark> const & GetMarks() const { return m_marks; }
  // Dropped while the position is lost or not known, not placed yet.
  bool IsMarkWaiting() const { return m_waitingMark.has_value(); }
  std::optional<Mark> const & GetWaitingMark() const { return m_waitingMark; }
  // The number of the mark the user is still to be told of, the answer to the press: the last one pressed for, new or
  // not, until the screen has told it for kMarkToldSeconds in a row. What matters more only puts it off.
  static double constexpr kMarkToldSeconds = 4;
  std::optional<int> const & GetMarkToTell() const { return m_markToTell; }
  // Whether the screen tells it now (screen::TellsMark): each time what is told changes, and again after the seconds
  // returned; none when there is nothing to end.
  std::optional<double> OnMarkTold(double mono, bool isTold);
  // The last position taken, kept for the way or not; none before the first.
  std::optional<ms::LatLon> const & GetLastPosition() const { return m_lastFixLatLon; }
  // Writes End and flushes; the platform deletes the file once the summary is saved.
  void End(double mono, int64_t wallNowMs);
  // Each second with the screen on, otherwise at GetNextDeadline: a stop told by the GPS's silence.
  void Tick(double monoNow, int64_t wallNowMs);

  // `isNow`: the time is the present, and what is shown then is latched (Snapshot::m_shownMovingSeconds); a time
  // ahead (a screen drawn in advance) only shows it.
  Snapshot GetSnapshot(double monoNow, bool isNow = true) const;
  std::vector<Event> TakeEvents();
  // Monotonic seconds of the next change without an input, for a Tick and a new snapshot: a stop by the silence (due
  // until told), the current speed going, the position lost. None when nothing changes.
  std::optional<double> GetNextDeadline(double monoNow) const;
  // The auto-pause ticker of both watches: seconds until the next Tick, a little after the next deadline, at most
  // kFlushSeconds, so that the journal is on the disk at least that often.
  static double constexpr kFlushSeconds = 30;
  // While running, an anchor each this often, also with nothing else written (standing, the GPS silent): a kill loses
  // no more of the moving time than this (watchos-2 N2: 2:28 before the kill, 1:45 after Continue).
  static double constexpr kAliveSeconds = 5;
  double GetTickDelay(double monoNow) const;
  Summary GetSummary() const;
  // So far, for the live charts and the energy estimate.
  std::vector<WorkoutPoint> const & GetSamples() const { return m_samples; }
  std::vector<TrackPoint> const & GetTrack() const { return m_track; }
  // Since a jump of the position that the next ones have not confirmed yet: what the track goes on with once they do.
  std::vector<TrackPoint> GetPendingTrack() const;
  // By the latest anchor at or before the time, for Health's pause events and the track's times.
  int64_t ToWallMs(double sessionSeconds) const;
  // The session seconds of a monotonic time.
  double ToSessionSeconds(double mono) const;
  // The session seconds when the moving time reached this, as the samples are dated: for Health's times of them.
  double GetSessionSecondsAtMoving(double movingSeconds) const;

  // A fast stretch's way is held aside, shown but not yet counted (a vehicle or not): watchOS keeps its positions out
  // of Health's route until it is settled.
  bool IsHoldingWay() const { return m_route.IsHolding(); }

  // Some way counted: a workout without one may begin anew (run report W7: not while the start's access questions are
  // up).
  bool HasCountedWay() const { return m_route.GetDistanceMeters() > 0; }

  State GetState() const { return m_state; }
  activity_journal::Header const & GetHeader() const { return m_header; }

private:
  explicit WorkoutSession(activity_journal::Header const & header);

  void Input(uint32_t timeMs, activity_journal::Record::Data const & data);
  void Apply(activity_journal::Record const & record);
  void ApplyFix(double seconds, activity_journal::Fix const & fix);
  void ApplyUser(double seconds, activity_journal::UserAction action);
  void ApplyAnchor(uint32_t timeMs, activity_journal::Anchor const & anchor);
  uint32_t ToTimeMs(double mono) const;
  int64_t EstimateWallMs(double seconds) const;

  // The silent stop due by the time, dated at the last position; true when the quality told one, auto-pause or not.
  bool CheckSilence(double seconds);
  std::optional<double> GetSilentDeadlineSeconds() const;
  void BeginPause(double seconds);
  void EndPause(double seconds);
  double GetMovingSeconds(double seconds) const;

  void Sample(double seconds, std::optional<double> altitude, bool force);

  activity_journal::Header m_header;
  std::unique_ptr<activity_journal::Writer> m_writer;
  // Monotonic seconds at t = 0.
  double m_monoOffset = 0;
  // Records are not dated before this: the relaunch.
  uint32_t m_floorMs = 0;
  uint32_t m_lastTimeMs = 0;
  // The moving time shown last (Snapshot::m_shownMovingSeconds); after a recovery as it was shown at each record
  // replayed, so that it does not step back.
  // The pause by hand is the user's (SetPaused), not a relaunch's.
  bool m_isPausedByUser = false;
  mutable double m_shownMovingSeconds = 0;
  Snapshot GetSnapshotAt(double seconds, bool isNow) const;
  // A stop told late, dated back, took seconds off the moving time: the moving time shown until then is journaled
  // (activity_journal::Shown), once, so that a replay or a recovery shows what was shown (finding R-1).
  void JournalShownIfBehind(uint32_t timeMs);
  double m_journaledShownSeconds = 0;
  // The wall clock last told, for the periodic anchors.
  double m_wallSeconds = 0;
  int64_t m_wallMs = 0;
  // (t, wall ms), the start's first.
  std::vector<std::pair<uint32_t, int64_t>> m_anchors;

  State m_state = State::Running;
  std::optional<double> m_pauseStart;
  // The height there, for an end in this pause: hours later it is another place's or not kept any more.
  std::optional<double> m_pauseAltitude;
  std::vector<std::pair<double, double>> m_pauses;
  double m_pausedSeconds = 0;
  std::optional<double> m_endSeconds;

  double m_distanceFilterMeters = 0;
  bool m_isGpsResting = false;
  std::optional<bool> m_isStill;
  std::optional<double> m_passedMeters;
  bool m_isRouteOver = false;
  double m_doneBeforeMeters = 0;
  // Relaunched, and no progress since: the next new line is the rest of the last one.
  bool m_isLineCut = false;
  WorkoutRouteFilter m_route;
  workout_events::Laps m_laps;
  std::optional<workout_events::BackAtStart> m_backAtStart;
  std::vector<workout_events::Lap> m_handLaps;
  // When each lap by hand was taken, session seconds.
  std::vector<double> m_handLapSeconds;
  // The way shown then, a held part in it.
  std::vector<double> m_handLapMeters;
  // From `from` it was a pause after all, the way and the moving time as given there: laps by hand taken since lose
  // their part of it, and the next lap begins there.
  void TakeBackLaps(double from, double meters, double moving);
  // A gap of the GPS crossed faster than the workout goes: a pause from its last position to the next.
  void PauseTheGap(double from, double to);
  // Where the climbs of both sources stand (review 9 P1-D: what carries the user is not climbed).
  struct ClimbMark
  {
    workout_metrics::ClimbCounter::Mark m_byFixes;
    workout_metrics::ClimbCounter::Mark m_byPressure;
  };
  ClimbMark GetClimbMark() const { return {m_climbs.GetMark(m_fixAltitude), m_barometer.GetClimbMark()}; }
  // A vehicle told after the fact: the climb as at its start.
  void GoBackClimb(ClimbMark const & mark);
  // A pause by hand or a vehicle under way: the climb by the positions goes on from this at the next one after it.
  std::optional<workout_metrics::ClimbCounter::Mark> m_carriedFrom;
  // At the last position: a gap of the GPS after it may be a vehicle's.
  ClimbMark m_lastFixClimb;
  // A vehicle with the GPS on (run report W2, review 9 P1-1): a speed the kind cannot hold, over kVehicleWindowSeconds
  // of positions, for kVehicleSeconds: on foot above 8 m/s (a sprint at that speed ends within 30-40 s, a bus leg lasts
  // minutes), by bicycle above 28 m/s (100 km/h). Below these never a vehicle by speed. By bicycle a fast stretch whose
  // barometric height falls faster than kDescentShare of its speed (a 5% grade; 28 m/s needs some 10% on a bicycle) is
  // a descent and counts at any speed. Meanwhile the way is held aside but shown and nothing is told; a vehicle is told
  // once, a pause dated at the stretch's start, its way taken back in one step. It ends where the kind's speed (from
  // its stop speed up) came back for kVehicleEndSeconds, with the way since.
  static double constexpr kVehicleWindowSeconds = 5;
  static double constexpr kVehicleSeconds = 60;
  static double constexpr kVehicleEndSeconds = 20;
  static double constexpr kVehicleSpeedOnFoot = 8;
  static double constexpr kVehicleSpeedByBicycle = 28;
  static double constexpr kDescentShare = 0.05;
  double GetVehicleSpeed() const;
  struct RecentFix
  {
    double m_seconds = 0;
    m2::PointD m_point;
    double m_meters = 0;
    // The barometer's height, while it measures.
    std::optional<double> m_height;
    ClimbMark m_climb;
  };
  std::deque<RecentFix> m_recentFixes;
  std::optional<double> m_fastSince;
  // The time of the position that ended the last auto-pause; the pause ended earlier.
  double m_resumedBy = -1;
  ClimbMark m_fastClimb;
  bool m_isInVehicle = false;
  std::optional<RecentFix> m_kindSpeedSince;
  // m/s of the positions over kVehicleWindowSeconds; negative over less than half of it.
  double GetWindowSpeed() const;
  // By bicycle, the barometer tells a descent at this speed over the window.
  bool IsDescending(double speed) const;
  void BeginFastStretch(double seconds);
  // True when a vehicle ended at this position.
  bool UpdateVehicle(double seconds, m2::PointD const & point, location::GpsInfo const & info, bool & kept);
  // The moving seconds and the way at each position while running, over kGapSpeedWindowSeconds and one before.
  std::deque<std::pair<double, double>> m_speedHistory;
  // The way and the moving time go together: a way from a stop or across a gap counts with its time, or neither.
  // When the way to this position from the last one kept, across the auto-pause under way, was gone at the user's
  // speed: its resume; none when it is no way of the workout's (a jump, another source, a bus).
  std::optional<double> GetResumeTime(double seconds, m2::PointD const & point,
                                      workout_events::AutoPause::Result const & result) const;
  // The user's mean speed over the moving time in m_speedHistory; none with less than kGapSpeedMinHistorySeconds of it.
  std::optional<double> GetUsualSpeed() const;
  // The fastest way across a gap of the GPS that is the workout's: kGapSpeedShare of the moving speed before it.
  double GetGapSpeed() const;

  std::optional<double> m_lastFixSeconds;
  // The record time of the last position taken: an older one is dropped.
  std::optional<uint32_t> m_lastFixMs;
  // Of the batch under way.
  int m_earlierInBatch = 0;
  int m_batchCount = 0;
  int m_batchPositions = 0;
  m2::PointD m_lastFixPoint;
  double m_lastFixAccuracy = -1;
  // A stop told by the GPS's silence, from its last position: withdrawn by the next position if it was no stop (the
  // motion said moving all through it and the way across the gap is a real one), ended there if the gap was crossed
  // faster than the workout goes (a bus, a train).
  struct SilencePause
  {
    m2::PointD m_point;
    double m_accuracy = -1;
    // A position from before it: there was no silence.
    double m_deadline = 0;
    bool m_isMovingThroughout = false;
    // The heart rates measured meanwhile: the average's, if it is withdrawn.
    double m_heartRateSum = 0;
    int m_heartRateCount = 0;
  };
  std::optional<SilencePause> m_silencePause;
  // Whether the next position came after a silence pause that is no stop: withdraws it or ends it; true when it did.
  bool SettleSilencePause(double seconds, m2::PointD const & point, location::GpsInfo const & info, bool & kept);
  void WithdrawPause(SilencePause const & pause);
  std::optional<double> m_altitude;
  std::optional<double> m_heartRate;
  double m_heartRateSum = 0;
  int m_heartRateCount = 0;
  std::optional<double> m_maxHeartRate;
  // The last pressure journaled, for the rate.
  std::optional<uint32_t> m_lastPressureMs;
  // The heights of the barometer while it gives pressure, else the GPS's or the map's of the last position
  // (m_fixAltitude) as before, the climb counted on them by m_climbs: never both in one series.
  Barometer m_barometer;
  std::optional<double> m_fixAltitude;
  // The last position's coordinates as journaled, for the terrain read for it.
  std::optional<ms::LatLon> m_lastFixLatLon;
  std::optional<double> GetShownAltitude(double seconds) const;
  std::optional<workout_metrics::Climbs> GetClimbs() const;

  PositionQuality m_quality;

  std::vector<WorkoutPoint> m_samples;
  workout_metrics::ClimbCounter m_climbs;
  std::vector<TrackPoint> m_track;
  std::vector<Mark> m_marks;
  std::optional<Mark> m_waitingMark;
  std::optional<int> m_markToTell;
  std::optional<double> m_markToldFrom;
  void PlaceWaitingMark(ms::LatLon const & position);
  // The position was lost at some record since the last one: also when the user, who walked on, has stopped to mark.
  bool m_wasLost = false;
  std::vector<Event> m_events;
};

std::string DebugPrint(WorkoutSession::State state);
std::string DebugPrint(WorkoutSession::Event::Type type);
std::string DebugPrint(WorkoutSession::Event const & event);
std::string DebugPrint(WorkoutSession::Mark const & mark);
std::string DebugPrint(WorkoutSession::Snapshot const & snapshot);
std::string DebugPrint(WorkoutSession::Summary const & summary);
}  // namespace wearable
