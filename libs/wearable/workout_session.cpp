#include "wearable/workout_session.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"

#include "base/assert.hpp"
#include "base/logging.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <utility>

namespace wearable
{
namespace
{
using namespace activity_journal;

// A sample for the charts and the splits each 5 s or 25 m, as the apps recorded them; of a long workout every other
// one is dropped past this many.
double constexpr kSampleSeconds = 5;
double constexpr kSampleMeters = 25;
size_t constexpr kMaxSamples = 2000;
// The progress along a followed line is journaled each this many meters.
double constexpr kProgressStepMeters = 25;
// The average speed once the workout moved this long.
double constexpr kMinAverageSeconds = 1;
// The last position kept is at most this many times farther than the stop is, or it is not at the stop.
double constexpr kMaxDetour = 2;

Header ToHeader(WorkoutSession::Config const & config, int64_t wallNowMs)
{
  Header header;
  header.m_kind = config.m_kind;
  header.m_vehicle = config.m_vehicle;
  header.m_autoPause = config.m_autoPause;
  header.m_isFree = config.m_isFree;
  header.m_wallStartMs = wallNowMs;
  header.m_lapUnitMeters = config.m_lapUnitMeters;
  header.m_distanceFilterMeters = config.m_distanceFilterMeters;
  header.m_routeId = config.m_routeId;
  return header;
}

// Without the barometer: the GPS's height when it measures it well, otherwise the map's.
std::optional<double> GetAltitude(Fix const & fix)
{
  if (fix.m_altitude && fix.m_verticalAccuracy && *fix.m_verticalAccuracy <= Barometer::kMaxVerticalAccuracy)
    return fix.m_altitude;
  return fix.m_demAltitude;
}

uint32_t ClampToTimeMs(double ms)
{
  return static_cast<uint32_t>(std::clamp(ms, 0.0, static_cast<double>(std::numeric_limits<uint32_t>::max())));
}
}  // namespace

namespace workout_session
{
WorkoutKind GetKind(routing::VehicleType vehicle)
{
  return vehicle == routing::VehicleType::Bicycle ? WorkoutKind::Ride : WorkoutKind::Walk;
}

WorkoutKind GetStartKind(int lastChosen)
{
  return lastChosen == static_cast<int>(WorkoutKind::Ride) ? WorkoutKind::Ride : WorkoutKind::Walk;
}
}  // namespace workout_session

WorkoutSession::WorkoutSession(Header const & header)
  : m_header(header)
  , m_wallMs(header.m_wallStartMs)
  , m_anchors({{0, header.m_wallStartMs}})
  , m_distanceFilterMeters(header.m_distanceFilterMeters)
  , m_route(header.m_vehicle)
  , m_laps(header.m_lapUnitMeters)
  , m_barometer(header.m_vehicle == routing::VehicleType::Bicycle)
  , m_quality(header.m_vehicle, header.m_distanceFilterMeters)
{}

WorkoutSession::WorkoutSession(Config const & config, std::string const & journalPath, double monoNow,
                               int64_t wallNowMs)
  : WorkoutSession(ToHeader(config, wallNowMs))
{
  m_monoOffset = monoNow;
  if (!journalPath.empty())
    m_writer = Writer::Create(journalPath, m_header);
}

WorkoutSession::~WorkoutSession() = default;

std::unique_ptr<WorkoutSession> WorkoutSession::Replay(Contents const & contents, std::vector<Event> * events)
{
  std::unique_ptr<WorkoutSession> session(new WorkoutSession(contents.m_header));
  for (auto const & record : contents.m_records)
  {
    session->Apply(record);
    // Shown then as now: a stop told late, dated back, took seconds off the moving time but not off the time shown.
    session->GetSnapshotAt(record.m_timeMs / 1000.0, true /* isNow */);
  }
  if (events)
    *events = std::move(session->m_events);
  session->m_events.clear();
  return session;
}

std::unique_ptr<WorkoutSession> WorkoutSession::Recover(std::string const & journalPath, double monoNow,
                                                        int64_t wallNowMs)
{
  auto const contents = Read(journalPath);
  if (!contents)
    return nullptr;
  auto session = Replay(*contents);
  // Killed while saving: the summary is whole.
  if (session->m_state == State::Ended)
    return session;
  session->m_writer = Writer::Reopen(journalPath, contents->m_validBytes);
  // The relaunch is as late after the last record as the wall clock went on since the last anchor, beyond the
  // record time since it: the monotonic clock may have restarted with the watch.
  auto const [anchorMs, anchorWallMs] = session->m_anchors.back();
  int64_t const lastMs = session->m_lastTimeMs;
  int64_t const gapMs = std::max<int64_t>(0, (wallNowMs - anchorWallMs) - (lastMs - anchorMs));
  uint32_t const relaunchMs = ClampToTimeMs(static_cast<double>(lastMs + gapMs));
  session->m_monoOffset = monoNow - relaunchMs / 1000.0;
  session->m_wallSeconds = relaunchMs / 1000.0;
  session->m_wallMs = wallNowMs;
  // The relaunch's pause is told to the app (finding R-2); the replay's own events were not.
  session->Input(relaunchMs, Anchor{wallNowMs, true /* isRelaunch */});
  return session;
}

bool WorkoutSession::JournalWaiting(Config const & config, std::string const & journalPath, int64_t wallNowMs)
{
  auto header = ToHeader(config, wallNowMs);
  header.m_waitsForRoute = true;
  return Writer::Create(journalPath, header) != nullptr;
}

uint32_t WorkoutSession::ToTimeMs(double mono) const
{
  return std::max(m_floorMs, ClampToTimeMs(std::round((mono - m_monoOffset) * 1000)));
}

double WorkoutSession::ToSessionSeconds(double mono) const
{
  return mono - m_monoOffset;
}

double WorkoutSession::GetSessionSecondsAtMoving(double movingSeconds) const
{
  double paused = 0;
  auto const add = [&](double from, double to)
  {
    if (movingSeconds <= from - paused)
      return false;
    paused += to - from;
    return true;
  };
  for (auto const & [from, to] : m_pauses)
    if (!add(from, to))
      return movingSeconds + paused;
  // A pause that goes on holds the moving time at its start.
  if (m_pauseStart && movingSeconds > *m_pauseStart - paused)
    return *m_pauseStart;
  return movingSeconds + paused;
}

int64_t WorkoutSession::EstimateWallMs(double seconds) const
{
  return m_wallMs + std::llround((seconds - m_wallSeconds) * 1000);
}

void WorkoutSession::JournalShownIfBehind(uint32_t timeMs)
{
  if (!m_writer || m_shownMovingSeconds <= m_journaledShownSeconds ||
      GetMovingSeconds(timeMs / 1000.0) >= m_shownMovingSeconds)
    return;
  m_journaledShownSeconds = m_shownMovingSeconds;
  Apply(m_writer->Append({timeMs, Shown{m_shownMovingSeconds}}));
}

void WorkoutSession::Input(uint32_t timeMs, Record::Data const & data)
{
  Record record{timeMs, data};
  record = m_writer ? m_writer->Append(record) : Quantize(record);
  Apply(record);
  // A stop it told, dated back, took seconds off the moving time: what was shown is journaled after it.
  JournalShownIfBehind(timeMs);
  if (!m_writer || !m_writer->IsFlushDue(record))
    return;
  // A periodic flush carries the wall time with it, for Health and for the gap of a relaunch.
  if (!std::holds_alternative<UserAction>(record.m_data) && !std::holds_alternative<Anchor>(record.m_data))
    Apply(m_writer->Append({timeMs, Anchor{EstimateWallMs(timeMs / 1000.0), false}}));
  m_writer->Flush();
}

void WorkoutSession::OnFix(double mono, Fix const & fix, bool isEarlier)
{
  if (m_state == State::Ended)
    return;
  double const seconds = ToSessionSeconds(mono);
  // Older than the last position taken (another source, times going back): dropped before the records' floor would
  // date it anew (run report P1-1).
  bool const isOld = m_lastFixMs && ClampToTimeMs(std::round(seconds * 1000)) < *m_lastFixMs;
  bool const isOutside =
      isEarlier && (seconds < m_floorMs / 1000.0 || (!m_pauses.empty() && seconds < m_pauses.back().second));
  if (!isOld && !isOutside)
    Input(ToTimeMs(mono), fix);
  if (isEarlier)
    ++m_earlierInBatch;
  else if (m_earlierInBatch > 0)
    Input(ToTimeMs(mono), activity_journal::Batch{std::exchange(m_earlierInBatch, 0) + 1});
}

void WorkoutSession::OnHeartRate(double mono, double bpm)
{
  if (m_state != State::Ended && bpm > 0)
    Input(ToTimeMs(mono), HeartRate{bpm});
}

void WorkoutSession::OnPressure(double mono, double pascals, std::optional<double> celsius)
{
  if (m_state == State::Ended || !(pascals > 0))
    return;
  uint32_t const timeMs = ToTimeMs(mono);
  if (m_lastPressureMs && timeMs < *m_lastPressureMs + kPressureIntervalMs)
    return;
  Input(timeMs, Pressure{pascals, celsius});
}

void WorkoutSession::OnTerrain(double mono, double lat, double lon, double meters)
{
  if (m_state != State::Ended)
    Input(ToTimeMs(mono), Terrain{lat, lon, meters});
}

void WorkoutSession::OnPowerPlan(double mono, PowerPlan const & plan)
{
  // As the file keeps it: the same plan again is not written. Only a rest asks for coarse positions.
  Plan const asked{plan.m_distanceFilterMeters, plan.m_location == LocationAccuracy::Coarse};
  auto const quantized = std::get<Plan>(Quantize({0, asked}).m_data);
  if (m_state != State::Ended &&
      (quantized.m_distanceFilterMeters != m_distanceFilterMeters || quantized.m_isResting != m_isGpsResting))
    Input(ToTimeMs(mono), quantized);
}

void WorkoutSession::OnMotion(double mono, std::optional<bool> isStill)
{
  if (m_state != State::Ended && m_isStill != isStill)
    Input(ToTimeMs(mono), Motion{isStill});
}

void WorkoutSession::OnProgress(double mono, double passedMeters)
{
  if (m_state == State::Ended)
    return;
  // Not each wobble of the meters left while standing (review 2 R3-14); a new line's 0 always.
  if (m_passedMeters && std::abs(passedMeters - *m_passedMeters) < kProgressStepMeters &&
      (passedMeters != 0 || *m_passedMeters == 0))
    return;
  Input(ToTimeMs(mono), Progress{passedMeters});
}

bool WorkoutSession::OnArrival(double mono, std::optional<int> backMark)
{
  if (m_state == State::Ended || backMark.value_or(0) == 0)
    return true;
  Input(ToTimeMs(mono), Progress{});
  return false;
}

void WorkoutSession::SetPaused(double mono, bool paused)
{
  if (paused && (m_state == State::Running || m_state == State::AutoPaused))
    Input(ToTimeMs(mono), UserAction::ManualPause);
  else if (!paused && m_state == State::ManuallyPaused)
    Input(ToTimeMs(mono), UserAction::ManualResume);
}

workout_events::Lap WorkoutSession::MarkLap(double mono)
{
  if (m_state == State::Ended)
    return {};
  Input(ToTimeMs(mono), UserAction::Lap);
  return m_handLaps.back();
}

std::optional<WorkoutSession::Marked> WorkoutSession::DropMark(double mono, std::optional<ms::LatLon> const & position)
{
  if (m_state == State::Ended)
    return {};
  uint32_t const timeMs = ToTimeMs(mono);
  bool const isLost = !position || m_wasLost || m_quality.IsLost(timeMs / 1000.0);
  bool const isSame = m_waitingMark || (!isLost && !m_marks.empty() &&
                                        ms::DistanceOnEarth(m_marks.back().m_position, *position) <= kSameMarkMeters);
  if (!isSame)
  {
    auto const shown = position.value_or(ms::LatLon(0, 0));
    Input(timeMs, activity_journal::Mark{shown.m_lat, shown.m_lon, static_cast<int>(m_marks.size()) + 1, !position});
  }
  Marked const marked{m_waitingMark ? *m_waitingMark : m_marks.back(), !isSame, m_waitingMark.has_value()};
  m_markToTell = marked.m_mark.m_number;
  // Told already: for its time from this press.
  if (m_markToldFrom)
    m_markToldFrom = mono;
  return marked;
}

std::optional<double> WorkoutSession::OnMarkTold(double mono, bool isTold)
{
  if (!m_markToTell || !isTold)
  {
    m_markToldFrom.reset();
    return {};
  }
  if (!m_markToldFrom)
    m_markToldFrom = mono;
  double const left = *m_markToldFrom + kMarkToldSeconds - mono;
  if (left > 0)
    return left;
  m_markToTell.reset();
  m_markToldFrom.reset();
  return {};
}

void WorkoutSession::End(double mono, int64_t wallNowMs)
{
  if (m_state == State::Ended)
    return;
  uint32_t const timeMs = ToTimeMs(mono);
  m_wallSeconds = timeMs / 1000.0;
  m_wallMs = wallNowMs;
  Input(timeMs, Anchor{wallNowMs, false});
  Input(timeMs, UserAction::End);
  // The summary is saved from it next: on the disk before.
  if (m_writer)
    m_writer->Flush(true /* waits */);
  // The journal goes with the summary saved: this stays to be read on a real watch (PWR-19).
  LOG(LINFO, ("Batches of positions:", m_batchCount, "with", m_batchPositions, "positions"));
}

void WorkoutSession::Tick(double monoNow, int64_t wallNowMs)
{
  if (m_state == State::Ended)
    return;
  uint32_t const timeMs = ToTimeMs(monoNow);
  m_wallSeconds = timeMs / 1000.0;
  m_wallMs = wallNowMs;
  // Journaled with an anchor, for a replay to see the stop here too, also the quality's own without auto-pause (moving
  // and lost, review 2 R3-7): the positions of a batch that come next are dated before it.
  bool const isStopTold = CheckSilence(timeMs / 1000.0);
  JournalShownIfBehind(timeMs);
  if (!m_writer)
    return;
  // Standing with the GPS silent nothing else writes: the buffered records go to the disk with an anchor. Running, an
  // anchor each kAliveSeconds, so that a kill loses little of the moving time: written, not synced (the page cache
  // outlives a killed app; only a power loss needs the sync, still each kFlushSeconds).
  if (isStopTold || m_writer->IsIntervalDue(timeMs))
    Input(timeMs, Anchor{wallNowMs, false});
  else if (m_state == State::Running && timeMs >= m_lastTimeMs + kAliveSeconds * 1000)
    Apply(m_writer->Append({timeMs, Anchor{wallNowMs, false}}));
}

void WorkoutSession::Apply(Record const & record)
{
  double const seconds = record.m_timeMs / 1000.0;
  if (m_state != State::Ended)
    CheckSilence(seconds);
  m_wasLost = m_wasLost || m_quality.IsLost(seconds);
  uint32_t const previousMs = m_lastTimeMs;
  m_lastTimeMs = std::max(m_lastTimeMs, record.m_timeMs);
  std::visit([&](auto const & data)
  {
    using T = std::decay_t<decltype(data)>;
    if constexpr (std::is_same_v<T, Fix>)
    {
      ApplyFix(seconds, data);
    }
    else if constexpr (std::is_same_v<T, HeartRate>)
    {
      if (m_state == State::Ended)
        return;
      m_heartRate = data.m_bpm;
      m_maxHeartRate = std::max(m_maxHeartRate.value_or(0), data.m_bpm);
      if (m_state == State::Running)
      {
        m_heartRateSum += data.m_bpm;
        ++m_heartRateCount;
      }
      else if (m_silencePause)
      {
        m_silencePause->m_heartRateSum += data.m_bpm;
        ++m_silencePause->m_heartRateCount;
      }
    }
    else if constexpr (std::is_same_v<T, Pressure>)
    {
      m_lastPressureMs = record.m_timeMs;
      if (m_state == State::Ended)
        return;
      // The weather moves the pressure of a user who stands: no climb then.
      auto moves = Barometer::Moves::Standing;
      if (m_state == State::ManuallyPaused || m_isInVehicle)
        moves = Barometer::Moves::Carried;
      else if (m_state == State::Running && !m_quality.IsStopped())
        moves = Barometer::Moves::ByUser;
      m_barometer.AddPressure(seconds, data.m_pascals, data.m_celsius, moves);
      m_altitude = GetShownAltitude(seconds);
      // Should the barometer stop, the GPS's or the map's heights count from here, not from when it is seen stopped.
      if (m_fixAltitude)
        m_climbs.Rebase(*m_fixAltitude);
    }
    else if constexpr (std::is_same_v<T, UserAction>)
    {
      ApplyUser(seconds, data);
    }
    else if constexpr (std::is_same_v<T, Plan>)
    {
      m_distanceFilterMeters = data.m_distanceFilterMeters;
      m_isGpsResting = data.m_isResting;
      m_quality.SetPlan(m_distanceFilterMeters, m_isGpsResting, seconds);
    }
    else if constexpr (std::is_same_v<T, Motion>)
    {
      m_isStill = data.m_isStill;
      if (m_silencePause && data.m_isStill != false)
        m_silencePause->m_isMovingThroughout = false;
      m_quality.SetMotion(data.m_isStill);
      m_route.SetMotion(data.m_isStill);
    }
    else if constexpr (std::is_same_v<T, Progress>)
    {
      if (!data.m_passedMeters)
        m_doneBeforeMeters = 0;
      else if (*data.m_passedMeters == 0)
        m_doneBeforeMeters = m_isLineCut ? m_doneBeforeMeters + m_passedMeters.value_or(0) : 0;
      m_isLineCut = false;
      m_isRouteOver = !data.m_passedMeters;
      m_passedMeters = data.m_passedMeters;
    }
    else if constexpr (std::is_same_v<T, Terrain>)
    {
      // Read for a position since followed by another: another place's.
      if (m_state != State::Ended && m_lastFixLatLon && m_lastFixLatLon->m_lat == data.m_lat &&
          m_lastFixLatLon->m_lon == data.m_lon)
      {
        m_barometer.AddTerrain(seconds, data.m_meters, m_lastFixAccuracy);
      }
    }
    else if constexpr (std::is_same_v<T, activity_journal::Mark>)
    {
      Mark const mark{data.m_number, ms::LatLon(data.m_lat, data.m_lon), seconds};
      if (m_wasLost || data.m_isWaiting)
        m_waitingMark = mark;
      else
        m_marks.push_back(mark);
    }
    else if constexpr (std::is_same_v<T, Shown>)
    {
      m_shownMovingSeconds = std::max(m_shownMovingSeconds, data.m_movingSeconds);
      m_journaledShownSeconds = std::max(m_journaledShownSeconds, data.m_movingSeconds);
    }
    else if constexpr (std::is_same_v<T, activity_journal::Batch>)
    {
      ++m_batchCount;
      m_batchPositions += data.m_positions;
    }
    else
    {
      m_anchors.emplace_back(record.m_timeMs, data.m_wallMs);
      if (!data.m_isRelaunch)
        return;
      m_floorMs = std::max(m_floorMs, record.m_timeMs);
      m_isLineCut = true;
      if (!kRelaunchGapIsPause || m_state == State::Ended || m_state == State::ManuallyPaused)
        return;
      // From the last record before the kill: the user decides whether to go on. Told, as any pause (finding R-2).
      if (m_state == State::Running)
      {
        BeginPause(previousMs / 1000.0);
        m_events.push_back({Event::Type::Paused, *m_pauseStart, false, {}, {}});
      }
      m_state = State::ManuallyPaused;
      m_isPausedByUser = false;
      if (!m_carriedFrom)
        m_carriedFrom = m_climbs.GetMark(m_fixAltitude);
    }
  }, record.m_data);
}

void WorkoutSession::PlaceWaitingMark(ms::LatLon const & position)
{
  if (!m_waitingMark)
    return;
  m_waitingMark->m_position = position;
  m_marks.push_back(*m_waitingMark);
  m_waitingMark.reset();
}

void WorkoutSession::ApplyFix(double seconds, Fix const & fix)
{
  if (m_state == State::Ended)
    return;
  // A repeated or late position.
  if (m_lastFixSeconds && seconds < *m_lastFixSeconds)
    return;
  m_wasLost = false;
  PlaceWaitingMark({fix.m_lat, fix.m_lon});
  auto const point = mercator::FromLatLon(fix.m_lat, fix.m_lon);
  location::GpsInfo info;
  info.m_latitude = fix.m_lat;
  info.m_longitude = fix.m_lon;
  info.m_timestamp = seconds;
  info.m_horizontalAccuracy = fix.m_horizontalAccuracy.value_or(-1);

  // Across a gap of the GPS the gap's own rule holds (PauseTheGap, SettleSilencePause). Not in a vehicle: with a filter
  // of 20 m a walk's positions come 14 s apart, and it would never go on after the ride.
  if (!m_isInVehicle && !m_recentFixes.empty() && seconds - m_recentFixes.back().m_seconds >= kGapSeconds)
    m_recentFixes.clear();
  m_recentFixes.push_back({seconds, point, m_route.GetDistanceMeters() + m_route.GetHeldMeters(),
                           m_barometer.GetClimbHeight(seconds), GetClimbMark()});
  while (m_recentFixes.size() > 2 && m_recentFixes[1].m_seconds <= seconds - kVehicleWindowSeconds)
    m_recentFixes.pop_front();
  BeginFastStretch(seconds);

  // The way first: a stop is told by the speed along it, which the GPS's jitter standing does not make.
  double const gapSpeed = GetGapSpeed();
  m_route.SetGapSpeed(gapSpeed);
  // Ended by this position's resume, a provisional pause was a stop after all.
  bool const wasProvisional = IsPauseProvisional();
  bool kept = false;
  bool isSettled = SettleSilencePause(seconds, point, info, kept);
  // Across a gap of the GPS faster than the workout goes, auto-pause on or off: the gap is a pause after all.
  if (!isSettled && m_state == State::Running && m_lastFixSeconds && seconds - *m_lastFixSeconds >= kGapSeconds &&
      mercator::DistanceOnEarth(m_lastFixPoint, point) > gapSpeed * (seconds - *m_lastFixSeconds))
  {
    PauseTheGap(*m_lastFixSeconds, seconds);
    m_quality.Restart(seconds);
    kept = m_route.Resume(info, 0);
    isSettled = true;
  }
  if (!isSettled)
  {
    auto const way = m_route.GetWayFromLast(point);
    kept = m_route.Add(info, m_state != State::Running,
                       PositionQuality::GetTrustedSpeed(fix.m_speed, fix.m_speedAccuracy).value_or(-1));
    // The same across positions too inaccurate for the way, and across the gap a confirmed jump came after.
    auto const & jump = m_route.GetConfirmedJump();
    if (kept && way && m_route.StartsStretch())
      PauseTheGap(way->m_since, seconds);
    else if (jump && jump->m_time - m_route.GetSeenBeforeJump() >= kGapSeconds)
      PauseTheGap(m_route.GetSeenBeforeJump(), jump->m_time);
    // The way of a while catches up with this position alone: of positions too inaccurate for it, or a jump's.
    else if (jump || (kept && way && *m_lastFixSeconds - way->m_since >= kGapSeconds))
      m_quality.RestartSpeed();
  }
  // The stop is told whether the workout pauses by it or not: it also tells whether the user moves.
  // By the way held aside too: without the GPS's own speed it would be a stop (review 9 P1-C).
  auto const result = m_quality.OnFix(point, seconds, info.m_horizontalAccuracy, fix.m_speed, fix.m_speedAccuracy,
                                      m_route.GetDistanceMeters() + m_route.GetHeldMeters());
  if (m_header.m_autoPause && !isSettled)
  {
    if (result.m_event == workout_events::AutoPause::Event::Paused && m_state == State::Running)
    {
      BeginPause(result.m_time);
      m_state = State::AutoPaused;
      m_events.push_back({Event::Type::Paused, *m_pauseStart, false, {}, {}});
    }
    else if (result.m_event == workout_events::AutoPause::Event::Resumed && m_state == State::AutoPaused &&
             !m_isInVehicle)
    {
      auto const resumeTime = GetResumeTime(seconds, point, result);
      EndPause(resumeTime.value_or(seconds));
      m_resumedBy = seconds;
      m_state = State::Running;
      // Too inaccurate for the way: it goes on from the stop at the next accurate position.
      if (!resumeTime || WorkoutRouteFilter::IsAccurate(info))
        kept = m_route.Resume(info, resumeTime ? result.m_awayMeters : 0);
      Event resumed{Event::Type::Resumed, m_pauses.back().second, false, {}, {}};
      if (wasProvisional)
        resumed.m_settledSince = m_pauses.back().first;
      m_events.push_back(resumed);
    }
  }
  // With the step to it: a vehicle's way from here on is only what comes after (a gap's way before a bus went with it).
  m_recentFixes.back().m_meters = m_route.GetDistanceMeters() + m_route.GetHeldMeters();
  UpdateVehicle(seconds, point, info, kept);
  m_lastFixSeconds = seconds;
  m_lastFixMs = static_cast<uint32_t>(std::lround(seconds * 1000));
  m_lastFixPoint = point;
  m_lastFixAccuracy = info.m_horizontalAccuracy;
  m_fixAltitude = GetAltitude(fix);
  m_lastFixLatLon = ms::LatLon(fix.m_lat, fix.m_lon);
  m_barometer.AddGps(seconds, fix.m_altitude, fix.m_verticalAccuracy);
  m_altitude = GetShownAltitude(m_lastTimeMs / 1000.0);
  if (m_carriedFrom && m_fixAltitude && m_state == State::Running)
  {
    m_climbs.GoBack(*m_carriedFrom, m_fixAltitude);
    m_carriedFrom.reset();
  }
  m_lastFixClimb = GetClimbMark();
  if (kept)
  {
    if (auto const & jump = m_route.GetConfirmedJump())
    {
      auto const latLon = mercator::ToLatLon(jump->m_point);
      m_track.push_back({latLon.m_lat, latLon.m_lon, GetShownAltitude(jump->m_time), jump->m_time, true});
    }
    m_track.push_back(
        {fix.m_lat, fix.m_lon, GetShownAltitude(seconds), seconds, m_track.empty() || m_route.StartsStretch()});
    if (m_header.m_isFree && !m_backAtStart)
      m_backAtStart.emplace(point);
  }

  if (m_state != State::Running)
    return;
  double const meters = m_route.GetDistanceMeters();
  double const moving = GetMovingSeconds(seconds);
  m_speedHistory.emplace_back(moving, meters);
  while (m_speedHistory.size() > 2 && m_speedHistory[1].first <= moving - kGapSpeedWindowSeconds)
    m_speedHistory.pop_front();
  if (m_header.m_lapUnitMeters > 0)
    while (auto const lap = m_laps.Update(meters, moving))
      m_events.push_back({Event::Type::Lap, seconds, false, *lap, {}});
  if (m_backAtStart && m_backAtStart->Update(point, moving))
    m_events.push_back({Event::Type::BackAtStart, seconds, false, {}, {}});
  Sample(seconds, GetShownAltitude(seconds), false /* force */);
  m_lastFixClimb = GetClimbMark();
}

void WorkoutSession::ApplyUser(double seconds, UserAction action)
{
  if (m_state == State::Ended)
    return;
  // The positions of a pause by hand are no part of the user's speed.
  if (action == UserAction::ManualPause || action == UserAction::ManualResume)
    m_recentFixes.clear();
  switch (action)
  {
  case UserAction::ManualPause:
    if (m_state == State::ManuallyPaused)
      return;
    if (m_state == State::Running)
      BeginPause(seconds);
    m_state = State::ManuallyPaused;
    m_isPausedByUser = true;
    if (!m_carriedFrom)
      m_carriedFrom = m_climbs.GetMark(m_fixAltitude);
    m_events.push_back({Event::Type::Paused, seconds, true, {}, {}});
    return;
  case UserAction::ManualResume:
    if (m_state != State::ManuallyPaused)
      return;
    EndPause(seconds);
    m_state = State::Running;
    m_isPausedByUser = false;
    // As from a new start: the stop told again, the way going on from the next position, a new speed.
    m_route.Restart();
    // Standing on with the GPS silent is a stop here too, not moving time without a way.
    if (m_lastFixSeconds)
      m_quality.RestartFrom(m_lastFixPoint, m_lastFixAccuracy, seconds);
    else
      m_quality.Restart(seconds);
    m_events.push_back({Event::Type::Resumed, seconds, true, {}, {}});
    return;
  case UserAction::Lap:
  {
    // As shown, a held part of the way in it: taken out of the summary's lap if it was a vehicle's.
    double const meters = m_route.GetDistanceMeters() + m_route.GetHeldMeters();
    auto const lap = m_laps.Mark(meters, GetMovingSeconds(seconds));
    m_handLaps.push_back(lap);
    m_handLapSeconds.push_back(seconds);
    m_handLapMeters.push_back(meters);
    m_events.push_back({Event::Type::Lap, seconds, true, lap, {}});
    return;
  }
  case UserAction::End:
    // No position came any more: at the last one known.
    if (m_waitingMark && m_lastFixLatLon)
      PlaceWaitingMark(*m_lastFixLatLon);
    m_waitingMark.reset();
    // Ended while paused, it ends where the pause began: a recovered workout saved the next morning is not a day long
    // in Health (review 2: Save of a recovered workout ended it at the relaunch), nor is any other trailing pause part
    // of it.
    std::optional<double> altitude;
    if (m_pauseStart)
    {
      m_endSeconds = *m_pauseStart;
      altitude = m_pauseAltitude;
      // As at a resume: carried since the pause, not climbed.
      if (m_carriedFrom && m_fixAltitude)
        m_climbs.GoBack(*m_carriedFrom, m_fixAltitude);
      m_pauseStart.reset();
    }
    else
    {
      m_endSeconds = std::max(seconds, m_lastTimeMs / 1000.0);
      altitude = GetShownAltitude(*m_endSeconds);
    }
    Sample(*m_endSeconds, altitude, true /* force */);
    m_state = State::Ended;
    return;
  }
}

std::optional<double> WorkoutSession::GetSilentDeadlineSeconds() const
{
  if (m_state != State::Running || !m_header.m_autoPause)
    return {};
  return m_quality.GetSilentDeadline();
}

bool WorkoutSession::CheckSilence(double seconds)
{
  auto const deadline = m_quality.GetSilentDeadline();
  auto const result = m_quality.Tick(seconds);
  if (result.m_event != workout_events::AutoPause::Event::Paused)
    return false;
  if (!m_header.m_autoPause || m_state != State::Running)
    return true;
  BeginPause(result.m_time);
  m_state = State::AutoPaused;
  m_events.push_back({Event::Type::Paused, *m_pauseStart, false, {}, {}});
  if (m_lastFixSeconds)
    m_silencePause = SilencePause{m_lastFixPoint, m_lastFixAccuracy, *deadline, m_isStill == false, 0, 0};
  return true;
}

bool WorkoutSession::SettleSilencePause(double seconds, m2::PointD const & point, location::GpsInfo const & info,
                                        bool & kept)
{
  if (!m_silencePause || m_state != State::AutoPaused || !m_pauseStart)
  {
    m_silencePause.reset();
    return false;
  }
  // Not a position the way could go on from: the next one tells.
  if (!WorkoutRouteFilter::IsAccurate(info))
    return false;
  auto const pause = *m_silencePause;
  m_silencePause.reset();
  if (seconds < pause.m_deadline)
  {
    // It waited with others or came late (PWR-19): there was no silence. The position is taken as if none was told.
    WithdrawPause(pause);
    m_quality.Restart(seconds);
    return false;
  }
  double const gap = seconds - *m_pauseStart;
  double const straight = mercator::DistanceOnEarth(pause.m_point, point);
  bool const isBicycle = m_header.m_vehicle == routing::VehicleType::Bicycle;
  // Moved for real across the gap: farther than a stop's speed takes in that time and than the GPS's error.
  bool const hasMoved = straight > workout_events::GetStopSpeed(isBicycle) * gap &&
                        straight > std::max(pause.m_accuracy, info.m_horizontalAccuracy);
  if (!hasMoved)
    return false;
  double away = 0;
  // After a pause by hand or an unconfirmed jump the way goes on from no position at the stop: it is not counted.
  auto const way = m_route.GetWayFromLast(point);
  if (straight > GetGapSpeed() * gap || (pause.m_isMovingThroughout && (!way || way->m_meters > kMaxDetour * straight)))
  {
    // Faster than the workout goes: a bus, a train, a car. The gap stays a pause and its way is not counted; the
    // workout goes on from here. Provisional until now (the motion said moving), it is settled at its resume.
    EndPause(seconds);
    GoBackClimb(m_lastFixClimb);
    if (pause.m_isMovingThroughout)
      m_events.push_back({Event::Type::Resumed, seconds, false, {}, m_pauses.back().first});
  }
  else if (pause.m_isMovingThroughout)
  {
    // The motion said moving all through the silence: the GPS was lost, the user went on. No stop: withdrawn, told so
    // after its Paused (live and in a replay alike), and the moving time and the way take the gap in.
    WithdrawPause(pause);
    away = straight;
  }
  else
  {
    return false;
  }
  m_state = State::Running;
  m_quality.Restart(seconds);
  kept = m_route.Resume(info, away);
  return true;
}

void WorkoutSession::WithdrawPause(SilencePause const & pause)
{
  m_events.push_back({Event::Type::Withdrawn, *m_pauseStart, false, {}, {}});
  m_pauseStart.reset();
  m_state = State::Running;
  m_heartRateSum += pause.m_heartRateSum;
  m_heartRateCount += pause.m_heartRateCount;
}

void WorkoutSession::GoBackClimb(ClimbMark const & mark)
{
  m_barometer.GoBackClimb(mark.m_byPressure);
  m_climbs.GoBack(mark.m_byFixes, m_fixAltitude);
  m_carriedFrom = mark.m_byFixes;
}

double WorkoutSession::GetVehicleSpeed() const
{
  return m_header.m_vehicle == routing::VehicleType::Bicycle ? kVehicleSpeedByBicycle : kVehicleSpeedOnFoot;
}

bool WorkoutSession::IsDescending(double speed) const
{
  if (m_header.m_vehicle != routing::VehicleType::Bicycle)
    return false;
  auto const & from = m_recentFixes.front();
  auto const & to = m_recentFixes.back();
  double const span = to.m_seconds - from.m_seconds;
  if (!from.m_height || !to.m_height || span <= 0)
    return false;
  return (*from.m_height - *to.m_height) / span >= kDescentShare * speed;
}

double WorkoutSession::GetWindowSpeed() const
{
  double const span = m_recentFixes.back().m_seconds - m_recentFixes.front().m_seconds;
  if (span < kVehicleWindowSeconds / 2)
    return -1;
  return mercator::DistanceOnEarth(m_recentFixes.front().m_point, m_recentFixes.back().m_point) / span;
}

void WorkoutSession::BeginFastStretch(double seconds)
{
  if (m_isInVehicle)
    return;
  double const speed = GetWindowSpeed();
  bool const isFast = m_state == State::Running && speed > GetVehicleSpeed() && !IsDescending(speed);
  if (isFast && !m_fastSince)
  {
    // From the window's start: its way goes aside too.
    m_fastSince = m_recentFixes.front().m_seconds;
    m_fastClimb = m_recentFixes.front().m_climb;
    m_route.Hold(m_recentFixes.front().m_meters);
  }
  else if (!isFast && m_fastSince)
  {
    // A sprint, a descent: counted after all.
    m_fastSince.reset();
    m_route.Release();
  }
}

bool WorkoutSession::UpdateVehicle(double seconds, m2::PointD const & point, location::GpsInfo const & info,
                                   bool & kept)
{
  if (m_fastSince && !m_isInVehicle && seconds - *m_fastSince >= kVehicleSeconds)
  {
    m_isInVehicle = true;
    m_kindSpeedSince.reset();
    m_route.DropHeld();
    m_route.Restart();
    m_quality.TakeBackWay(m_route.GetDistanceMeters());
    GoBackClimb(m_fastClimb);
    // This position is the vehicle's too (review 9 P1-B: a line of 600 m to it in the track).
    kept = false;
    // The position that ended the stop before was the vehicle's: the way from the stop goes, and its time.
    double const since = m_resumedBy > *m_fastSince ? std::min(*m_fastSince, m_pauses.back().second) : *m_fastSince;
    // Nothing of it in the way, the samples or the track.
    double const movingAtStart = GetMovingSeconds(since);
    TakeBackLaps(since, m_route.GetDistanceMeters(), movingAtStart);
    std::erase_if(m_track, [since](TrackPoint const & p) { return p.m_seconds > since; });
    std::erase_if(m_samples, [movingAtStart](WorkoutPoint const & p) { return p.m_time > movingAtStart; });
    if (m_state == State::Running)
    {
      BeginPause(since);
      m_state = State::AutoPaused;
      m_events.push_back({Event::Type::Paused, since, false, {}, {}});
      // Back with the way, in the same step.
      m_shownMovingSeconds = std::min(m_shownMovingSeconds, movingAtStart);
      m_journaledShownSeconds = std::min(m_journaledShownSeconds, movingAtStart);
    }
    return false;
  }
  if (!m_isInVehicle)
    return false;
  // The walk goes on from accurate positions only.
  if (!WorkoutRouteFilter::IsAccurate(info))
    return false;
  double const speed = GetWindowSpeed();
  bool const isBicycle = m_header.m_vehicle == routing::VehicleType::Bicycle;
  if (speed < workout_events::GetStopSpeed(isBicycle) || speed > GetVehicleSpeed())
  {
    m_kindSpeedSince.reset();
    return false;
  }
  if (!m_kindSpeedSince)
    m_kindSpeedSince = RecentFix{seconds, point, 0, {}, {}};
  if (seconds - m_kindSpeedSince->m_seconds < kVehicleEndSeconds)
    return false;
  m_isInVehicle = false;
  m_fastSince.reset();
  // The stops told of the vehicle's positions are not the user's.
  m_quality.Restart(seconds);
  if (m_state == State::AutoPaused)
  {
    // From where the kind's speed came back, a new stretch of the way, with the way since.
    double const since = m_kindSpeedSince->m_seconds;
    EndPause(since);
    m_state = State::Running;
    location::GpsInfo from = info;
    auto const latLon = mercator::ToLatLon(m_kindSpeedSince->m_point);
    from.m_latitude = latLon.m_lat;
    from.m_longitude = latLon.m_lon;
    from.m_timestamp = since;
    if (m_route.Resume(from, 0))
      m_track.push_back({latLon.m_lat, latLon.m_lon, GetShownAltitude(since), since, true});
    kept = m_route.Add(info, false);
    m_events.push_back({Event::Type::Resumed, since, false, {}, {}});
  }
  m_kindSpeedSince.reset();
  return true;
}

std::optional<double> WorkoutSession::GetResumeTime(double seconds, m2::PointD const & point,
                                                    workout_events::AutoPause::Result const & result) const
{
  auto const way = m_route.GetWayFromLast(point);
  // The last position kept is not at the stop: none after a pause by hand, one before a jump, or before positions too
  // inaccurate for the way, whose way and time count too.
  bool const isFromStop = way && way->m_meters <= kMaxDetour * result.m_awayMeters;
  if (!way || (!isFromStop && m_route.IsJumpPending()))
    return {};
  // Not gone since the last position at the stop: a jump, another source (run report P1-1: two sources in turn added
  // their distance at each switch).
  if (result.m_awayMeters > GetPositionSpeed(m_header.m_vehicle) * std::max(seconds - result.m_time, 1.0))
    return {};
  bool const isBicycle = m_header.m_vehicle == routing::VehicleType::Bicycle;
  double const stopSpeed = workout_events::GetStopSpeed(isBicycle);
  double const speed = std::max({GetUsualSpeed().value_or(2 * stopSpeed), m_quality.GetMotionSpeed(), stopSpeed});
  // Not from when the stop's radius was left (run report wearos-2, P2-2: positions stuck at the stop, then 100 m on,
  // counted with 10 s).
  double const pauseStart = *m_pauseStart;
  double const since = std::max(way->m_since, m_pauses.empty() ? 0 : m_pauses.back().second);
  double const runBefore = isFromStop ? 0 : std::max(pauseStart - since, 0.0);
  double const time = std::min(seconds - way->m_meters / speed + runBefore, seconds);
  if (time >= pauseStart)
    return time;
  // More than the pause: faster than usual, up to the workout's.
  if (way->m_meters > GetGapSpeed() * (seconds - std::min(since, pauseStart)))
    return {};
  return pauseStart;
}

double WorkoutSession::GetGapSpeed() const
{
  auto const bounds = GetGapSpeedBounds(m_header.m_vehicle);
  auto const usual = GetUsualSpeed();
  return usual ? std::clamp(kGapSpeedShare * *usual, bounds.m_min, bounds.m_max) : bounds.m_max;
}

std::optional<double> WorkoutSession::GetUsualSpeed() const
{
  if (m_speedHistory.size() < 2)
    return {};
  auto const & [fromSeconds, fromMeters] = m_speedHistory.front();
  auto const & [toSeconds, toMeters] = m_speedHistory.back();
  double const seconds = toSeconds - fromSeconds;
  if (seconds < kGapSpeedMinHistorySeconds)
    return {};
  return (toMeters - fromMeters) / seconds;
}

void WorkoutSession::PauseTheGap(double from, double to)
{
  // The last position may have come in a pause by hand: its time is not taken off twice (run report wearos-2, P2-2: the
  // time stood for 45 s of the walk after it).
  if (!m_pauses.empty())
    from = std::max(from, m_pauses.back().second);
  if (from >= to)
    return;
  double const movingAtFrom = GetMovingSeconds(from);
  m_pauses.emplace_back(from, to);
  m_pausedSeconds += to - from;
  m_quality.RestartSpeed();
  m_events.push_back({Event::Type::Paused, from, false, {}, {}});
  m_events.push_back({Event::Type::Resumed, to, false, {}, {}});
  GoBackClimb(m_lastFixClimb);
  TakeBackLaps(from, m_route.GetDistanceMeters(), movingAtFrom);
  std::erase_if(m_samples, [movingAtFrom](WorkoutPoint const & p) { return p.m_time > movingAtFrom; });
  std::erase_if(m_speedHistory, [movingAtFrom](auto const & p) { return p.first > movingAtFrom; });
  double const moving = GetMovingSeconds(std::max(to, m_lastTimeMs / 1000.0));
  m_shownMovingSeconds = std::min(m_shownMovingSeconds, moving);
  m_journaledShownSeconds = std::min(m_journaledShownSeconds, moving);
}

void WorkoutSession::TakeBackLaps(double from, double meters, double moving)
{
  // Each lap counted its time and its way past `from`, less the lap's before it there.
  double countedSeconds = 0;
  double countedMeters = 0;
  for (size_t i = 0; i < m_handLaps.size(); ++i)
  {
    if (m_handLapSeconds[i] <= from)
      continue;
    double const secondsPast = m_handLapSeconds[i] - from;
    double const metersPast = std::max(m_handLapMeters[i] - meters, 0.0);
    m_handLaps[i].m_seconds -= secondsPast - countedSeconds;
    m_handLaps[i].m_meters -= metersPast - countedMeters;
    countedSeconds = secondsPast;
    countedMeters = metersPast;
  }
  m_laps.Rewind(meters, moving);
}

void WorkoutSession::BeginPause(double seconds)
{
  ASSERT(!m_pauseStart, ());
  // Not before the last pause ended: dated back, two pauses would overlap.
  m_pauseStart = m_pauses.empty() ? seconds : std::max(seconds, m_pauses.back().second);
  m_pauseAltitude = GetShownAltitude(*m_pauseStart);
}

void WorkoutSession::EndPause(double seconds)
{
  if (!m_pauseStart)
    return;
  double const end = std::max(seconds, *m_pauseStart);
  m_pauses.emplace_back(*m_pauseStart, end);
  m_pausedSeconds += end - *m_pauseStart;
  m_pauseStart.reset();
}

double WorkoutSession::GetMovingSeconds(double seconds) const
{
  double paused = m_pausedSeconds;
  if (m_pauseStart)
    paused += std::max(seconds - *m_pauseStart, 0.0);
  return std::max(seconds - paused, 0.0);
}

void WorkoutSession::Sample(double seconds, std::optional<double> altitude, bool force)
{
  // A held way shown too: taken back with the samples if it was a vehicle's.
  WorkoutPoint const point{GetMovingSeconds(seconds), m_route.GetDistanceMeters() + m_route.GetHeldMeters(), altitude,
                           m_heartRate};
  if (!m_samples.empty())
  {
    auto const & last = m_samples.back();
    bool const due =
        point.m_time - last.m_time >= kSampleSeconds || point.m_distance - last.m_distance >= kSampleMeters;
    bool const changed = point.m_time != last.m_time || point.m_distance != last.m_distance;
    if (!(force ? changed : due))
      return;
  }
  m_samples.push_back(point);
  // The barometer counts its own while it gives pressure.
  if (m_fixAltitude && !m_barometer.IsLive(seconds))
    m_climbs.Add(*m_fixAltitude);
  if (m_samples.size() <= kMaxSamples)
    return;
  std::vector<WorkoutPoint> thinned;
  thinned.reserve(m_samples.size() / 2 + 1);
  for (size_t i = 0; i < m_samples.size(); ++i)
    if (i % 2 == 0 || i + 1 == m_samples.size())
      thinned.push_back(m_samples[i]);
  m_samples = std::move(thinned);
}

WorkoutSession::Snapshot WorkoutSession::GetSnapshot(double monoNow, bool isNow) const
{
  return GetSnapshotAt(std::max(ToSessionSeconds(monoNow), m_lastTimeMs / 1000.0), isNow);
}

WorkoutSession::Snapshot WorkoutSession::GetSnapshotAt(double seconds, bool isNow) const
{
  if (m_endSeconds)
    seconds = *m_endSeconds;
  Snapshot snapshot;
  snapshot.m_state = m_state;
  snapshot.m_totalSeconds = seconds;
  snapshot.m_movingSeconds = GetMovingSeconds(seconds);
  // A stop due but not told yet, as Tick or the next record will tell it.
  if (auto const deadline = GetSilentDeadlineSeconds(); deadline && seconds >= *deadline)
  {
    snapshot.m_state = State::AutoPaused;
    double const pausedAt = m_pauses.empty() ? *m_lastFixSeconds : std::max(*m_lastFixSeconds, m_pauses.back().second);
    snapshot.m_movingSeconds = GetMovingSeconds(pausedAt);
  }
  // A held way runs on the screen until it is known whether it counts (review 9 P1-1).
  snapshot.m_meters = m_route.GetDistanceMeters() + m_route.GetHeldMeters();
  if (snapshot.m_state == State::Running || snapshot.m_state == State::AutoPaused)
  {
    snapshot.m_currentSpeed = m_quality.GetCurrentSpeed(seconds, snapshot.m_meters);
    snapshot.m_positionLost = m_quality.IsLost(seconds);
    snapshot.m_isMoving = m_quality.IsMoving(seconds);
  }
  snapshot.m_shownMovingSeconds = std::max(m_shownMovingSeconds, snapshot.m_movingSeconds);
  if (isNow)
    m_shownMovingSeconds = snapshot.m_shownMovingSeconds;
  if (snapshot.m_movingSeconds >= kMinAverageSeconds)
    snapshot.m_averageSpeed = snapshot.m_meters / snapshot.m_movingSeconds;
  snapshot.m_altitude = m_altitude;
  if (auto const climbs = GetClimbs())
  {
    snapshot.m_ascent = climbs->m_ascent;
    snapshot.m_descent = climbs->m_descent;
  }
  snapshot.m_heartRate = m_heartRate;
  snapshot.m_lapCount = m_laps.GetCount();
  return snapshot;
}

bool WorkoutSession::WantsTerrain(double monoNow) const
{
  return m_barometer.IsLive(std::max(ToSessionSeconds(monoNow), m_lastTimeMs / 1000.0));
}

std::optional<double> WorkoutSession::GetShownAltitude(double seconds) const
{
  return m_barometer.IsLive(seconds) ? m_barometer.GetAltitude(seconds) : m_fixAltitude;
}

std::optional<workout_metrics::Climbs> WorkoutSession::GetClimbs() const
{
  auto const byFixes = m_climbs.Get();
  auto const byPressure = m_barometer.GetClimbs();
  if (!byFixes && !byPressure)
    return {};
  workout_metrics::Climbs climbs;
  for (auto const & part : {byFixes, byPressure})
  {
    if (part)
    {
      climbs.m_ascent += part->m_ascent;
      climbs.m_descent += part->m_descent;
    }
  }
  return climbs;
}

std::vector<WorkoutSession::Event> WorkoutSession::TakeEvents()
{
  return std::move(m_events);
}

double WorkoutSession::GetTickDelay(double monoNow) const
{
  // Past the deadline, so that the Tick finds it due.
  double constexpr kSlackSeconds = 0.05;
  double const longest = m_state == State::Running ? kAliveSeconds : kFlushSeconds;
  auto const deadline = GetNextDeadline(monoNow);
  if (!deadline)
    return longest;
  return std::min(std::max(*deadline - monoNow, 0.0) + kSlackSeconds, longest);
}

std::optional<double> WorkoutSession::GetNextDeadline(double monoNow) const
{
  auto deadline = GetSilentDeadlineSeconds();
  if (m_state == State::Running || m_state == State::AutoPaused)
  {
    double const seconds = std::max(ToSessionSeconds(monoNow), m_lastTimeMs / 1000.0);
    if (auto const change = m_quality.GetNextChange(seconds))
      deadline = std::min(deadline.value_or(*change), *change);
  }
  if (!deadline)
    return {};
  return *deadline + m_monoOffset;
}

std::vector<WorkoutSession::TrackPoint> WorkoutSession::GetPendingTrack() const
{
  auto const jump = m_route.GetPendingJump();
  if (!jump)
    return {};
  auto const toPoint = [this](WorkoutRouteFilter::Fix const & fix, bool startsStretch)
  {
    auto const latLon = mercator::ToLatLon(fix.m_point);
    return TrackPoint{latLon.m_lat, latLon.m_lon, GetShownAltitude(fix.m_time), fix.m_time, startsStretch};
  };
  std::vector<TrackPoint> track = {toPoint(jump->first, true)};
  if (jump->second.m_time > jump->first.m_time)
    track.push_back(toPoint(jump->second, false));
  return track;
}

WorkoutSession::Summary WorkoutSession::GetSummary() const
{
  double const end = m_endSeconds.value_or(m_lastTimeMs / 1000.0);
  Summary summary;
  summary.m_wallStartMs = m_header.m_wallStartMs;
  summary.m_wallEndMs = ToWallMs(end);
  summary.m_movingSeconds = GetMovingSeconds(end);
  summary.m_totalSeconds = end;
  summary.m_meters = m_route.GetDistanceMeters();
  if (auto const climbs = GetClimbs())
  {
    summary.m_ascent = climbs->m_ascent;
    summary.m_descent = climbs->m_descent;
  }
  if (m_heartRateCount > 0)
    summary.m_averageHeartRate = m_heartRateSum / m_heartRateCount;
  summary.m_maxHeartRate = m_maxHeartRate;
  summary.m_samples = m_samples;
  summary.m_track = m_track;
  summary.m_handLaps = m_handLaps;
  summary.m_pauses = m_pauses;
  if (m_pauseStart)
    summary.m_pauses.emplace_back(*m_pauseStart, std::max(end, *m_pauseStart));
  return summary;
}

int64_t WorkoutSession::ToWallMs(double sessionSeconds) const
{
  double const ms = sessionSeconds * 1000;
  auto it = std::find_if(m_anchors.rbegin(), m_anchors.rend(), [&](auto const & a) { return a.first <= ms; });
  auto const & anchor = it == m_anchors.rend() ? m_anchors.front() : *it;
  return anchor.second + std::llround(ms - anchor.first);
}

std::string DebugPrint(WorkoutSession::State state)
{
  switch (state)
  {
  case WorkoutSession::State::Running: return "Running";
  case WorkoutSession::State::AutoPaused: return "AutoPaused";
  case WorkoutSession::State::ManuallyPaused: return "ManuallyPaused";
  case WorkoutSession::State::Ended: return "Ended";
  }
  UNREACHABLE();
}

std::string DebugPrint(WorkoutSession::Event::Type type)
{
  switch (type)
  {
  case WorkoutSession::Event::Type::Paused: return "Paused";
  case WorkoutSession::Event::Type::Resumed: return "Resumed";
  case WorkoutSession::Event::Type::Lap: return "Lap";
  case WorkoutSession::Event::Type::BackAtStart: return "BackAtStart";
  case WorkoutSession::Event::Type::Withdrawn: return "Withdrawn";
  }
  UNREACHABLE();
}

std::string DebugPrint(WorkoutSession::Event const & event)
{
  std::ostringstream out;
  out << "Event(";
  switch (event.m_type)
  {
  case WorkoutSession::Event::Type::Paused: out << "Paused"; break;
  case WorkoutSession::Event::Type::Resumed: out << "Resumed"; break;
  case WorkoutSession::Event::Type::Lap: out << "Lap " << event.m_lap.m_number; break;
  case WorkoutSession::Event::Type::BackAtStart: out << "BackAtStart"; break;
  case WorkoutSession::Event::Type::Withdrawn: out << "Withdrawn"; break;
  }
  out << " at " << event.m_seconds << (event.m_byUser ? " by user" : "");
  if (event.m_settledSince)
    out << ", settled since " << *event.m_settledSince;
  out << ")";
  return out.str();
}

std::string DebugPrint(WorkoutSession::Mark const & mark)
{
  std::ostringstream out;
  out << "Mark(" << mark.m_number << ", " << DebugPrint(mark.m_position) << ", " << mark.m_seconds << " s)";
  return out.str();
}

std::string DebugPrint(WorkoutSession::Snapshot const & snapshot)
{
  std::ostringstream out;
  out << "Snapshot(" << DebugPrint(snapshot.m_state) << ", moving " << snapshot.m_movingSeconds << " s of "
      << snapshot.m_totalSeconds << " s, " << snapshot.m_meters << " m, laps " << snapshot.m_lapCount << ")";
  return out.str();
}

std::string DebugPrint(WorkoutSession::Summary const & summary)
{
  std::ostringstream out;
  out << "Summary(moving " << summary.m_movingSeconds << " s of " << summary.m_totalSeconds << " s, "
      << summary.m_meters << " m, " << summary.m_samples.size() << " samples, " << summary.m_track.size()
      << " positions, " << summary.m_pauses.size() << " pauses, " << summary.m_handLaps.size() << " hand laps)";
  return out.str();
}
}  // namespace wearable
