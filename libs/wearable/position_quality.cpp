#include "wearable/position_quality.hpp"

#include "wearable/workout_events.hpp"
#include "wearable/workout_metrics.hpp"

#include <algorithm>
#include <cmath>

namespace wearable
{
namespace
{
// The Doppler speed counts when its accuracy is known and this good; smoothed over this time constant.
double constexpr kMaxSpeedAccuracy = 1;
double constexpr kSpeedTauOnFoot = 5;
double constexpr kSpeedTauOnWheels = 3;
// Without a position for max(this, 2 * filter / speed) the current speed is not known.
double constexpr kMinStaleSeconds = 3;
// The way over this time is the speed of a stop without Doppler: long enough for the steps of 3 m of a slow walk
// (0.7 m/s with a wandering error of 1.5 m was never paused in simulations, at 10 s it was), short enough to tell a
// stop in about 20 s.
double constexpr kMotionWindowSeconds = 20;
// The position is lost after this many times the silence of a stop, and not before this.
double constexpr kLostSilenceFactor = 2;
double constexpr kMinLostSeconds = 30;
// Not before this when the motion tells it, with a distance filter: Wear OS's significant motion says still 30-45 s
// after its last trigger, CoreMotion's stationary comes late too (our choice, to be tuned on a real watch).
double constexpr kMinLostByMotionSeconds = 60;
// The motion's "still" comes this late at most after the user stopped (as above): a stop told by it is dated back
// no further.
double constexpr kMotionLagSeconds = kMinLostByMotionSeconds;
// Without motion data, a trusted Doppler speed this fast at the last position: a vehicle or a fast bike, which
// rarely stops within the distance filter without slower positions first (our choice).
double constexpr kSurelyMovingSpeed = 3;
}  // namespace

PositionQuality::PositionQuality(routing::VehicleType vehicle, double distanceFilterMeters)
  : m_bicycle(vehicle == routing::VehicleType::Bicycle)
  , m_tau(vehicle == routing::VehicleType::Pedestrian ? kSpeedTauOnFoot : kSpeedTauOnWheels)
  , m_stop(m_bicycle, distanceFilterMeters)
  , m_distanceFilterMeters(distanceFilterMeters)
{}

// static
std::optional<double> PositionQuality::GetTrustedSpeed(std::optional<double> speed, std::optional<double> speedAccuracy)
{
  if (speed && speedAccuracy && *speedAccuracy <= kMaxSpeedAccuracy)
    return speed;
  return {};
}

workout_events::AutoPause::Result PositionQuality::OnFix(m2::PointD const & point, double seconds, double accuracy,
                                                         std::optional<double> speed,
                                                         std::optional<double> speedAccuracy, double wayMeters)
{
  bool const hasDoppler = GetTrustedSpeed(speed, speedAccuracy).has_value();
  if (hasDoppler)
  {
    if (!m_dopplerSpeed || !m_lastFixHasDoppler)
      m_dopplerSpeed = *speed;
    else
      *m_dopplerSpeed +=
          (1 - std::exp(-std::max(seconds - m_dopplerSeconds, 0.0) / m_tau)) * (*speed - *m_dopplerSpeed);
    m_dopplerSeconds = seconds;
  }
  m_lastFixHasDoppler = hasDoppler;
  m_lastDoppler = hasDoppler ? *speed : -1;
  m_lastFixSeconds = seconds;

  m_way.emplace_back(seconds, wayMeters);
  while (m_way.size() > 2 && m_way[1].first <= seconds - workout_metrics::kCurrentWindowSeconds)
    m_way.erase(m_way.begin());

  if (hasDoppler)
    m_motionSpeed = *speed;
  else
    m_motionSpeed = GetWaySpeed(seconds, kMotionWindowSeconds, wayMeters).value_or(-1);

  using Event = workout_events::AutoPause::Event;
  auto const result = m_stop.Update(point, seconds, m_motionSpeed, GetTrustedDoppler(), accuracy);
  if (result.m_event == Event::Paused)
  {
    m_hasMoved = false;
    m_isSlowStop = true;
  }
  else if (result.m_event == Event::Resumed ||
           (!m_stop.IsPaused() && m_motionSpeed >= workout_events::GetStopSpeed(m_bicycle)))
  {
    m_hasMoved = true;
  }
  return result;
}

void PositionQuality::SetMotion(std::optional<bool> isStill, std::optional<double> seconds)
{
  if (isStill == true && m_isStill == false)
    m_stillSince = seconds;
  m_isStill = isStill;
}

std::optional<double> PositionQuality::GetSilentDeadline() const
{
  // Walking or riding by the motion: the GPS is lost, the user did not stop (finding P-1).
  if (m_isStill == false)
    return {};
  return m_stop.GetSilentDeadline();
}

workout_events::AutoPause::Result PositionQuality::Tick(double seconds)
{
  auto const deadline = GetSilentDeadline();
  if (!deadline || seconds < *deadline)
    return {};
  m_hasMoved = false;
  m_isSlowStop = false;
  auto result = m_stop.Tick(seconds);
  // Still by the motion after a silence it said moving through: the user walked on that long, less its lag.
  if (m_stillSince)
    result.m_time = std::max(result.m_time, *m_stillSince - kMotionLagSeconds);
  return result;
}

bool PositionQuality::IsMoving(double seconds) const
{
  auto const deadline = GetSilentDeadline();
  return m_hasMoved && !m_stop.IsPaused() && !(deadline && seconds >= *deadline) && !IsLost(seconds);
}

void PositionQuality::SetPlan(double distanceFilterMeters, bool isResting, double seconds)
{
  m_distanceFilterMeters = distanceFilterMeters;
  m_stop.SetDistanceFilter(distanceFilterMeters, seconds);
  if (m_isResting && !isResting)
    m_armedAt = std::max(m_armedAt, seconds);
  m_isResting = isResting;
}

void PositionQuality::Restart(double seconds)
{
  m_dopplerSpeed.reset();
  m_lastFixHasDoppler = false;
  m_motionSpeed = -1;
  m_armedAt = std::max(m_armedAt, seconds);
  m_stop = workout_events::AutoPause(m_bicycle, m_distanceFilterMeters);
  m_stop.SetDistanceFilter(m_distanceFilterMeters, seconds);
  m_hasMoved = false;
  m_isSlowStop = false;
}

std::optional<double> PositionQuality::GetWaySpeed(double seconds, double windowSeconds, double wayMeters) const
{
  double const from = seconds - windowSeconds;
  auto const after = std::find_if(m_way.begin(), m_way.end(), [&](auto const & p) { return p.first > from; });
  if (after == m_way.begin())
    return {};
  auto const & before = *std::prev(after);
  double metersThen = before.second;
  if (after != m_way.end() && after->first > before.first)
    metersThen += (after->second - before.second) * (from - before.first) / (after->first - before.first);
  return std::max(wayMeters - metersThen, 0.0) / windowSeconds;
}

std::optional<double> PositionQuality::GetStaleAt() const
{
  if (!m_lastFixSeconds)
    return {};
  double speed = workout_events::GetStopSpeed(m_bicycle);
  if (m_lastFixHasDoppler && m_dopplerSpeed)
    speed = std::max(speed, *m_dopplerSpeed);
  else if (m_motionSpeed > 0)
    speed = std::max(speed, m_motionSpeed);
  return *m_lastFixSeconds + std::max(kMinStaleSeconds, 2 * m_distanceFilterMeters / speed);
}

std::optional<double> PositionQuality::GetCurrentSpeed(double seconds, double wayMeters) const
{
  auto const staleAt = GetStaleAt();
  if (!staleAt || seconds > *staleAt)
    return {};
  if (m_lastFixHasDoppler && m_dopplerSpeed)
    return *m_dopplerSpeed;
  // The way over the last half minute at the time now: it decays standing.
  return GetWaySpeed(seconds, workout_metrics::kCurrentWindowSeconds, wayMeters);
}

double PositionQuality::GetLostSeconds() const
{
  double const silence = kLostSilenceFactor * workout_events::GetSilentSeconds(m_bicycle, m_distanceFilterMeters);
  // Told by the motion, with a filter: its "still" comes late (30-45 s on Wear OS), so it comes first (R3-5).
  if (m_distanceFilterMeters > 0 && m_isStill)
    return std::max(kMinLostByMotionSeconds, silence);
  return std::max(kMinLostSeconds, silence);
}

bool PositionQuality::IsLost(double seconds) const
{
  if (m_isResting || (m_stop.IsPaused() && m_isSlowStop))
    return false;
  if (seconds < std::max(m_lastFixSeconds.value_or(0), m_armedAt) + GetLostSeconds())
    return false;
  // With no distance filter (the maximum GPS) positions come by the time: standing too, so the silence is a loss
  // whatever the motion says (review 2 R3-2).
  if (m_distanceFilterMeters <= 0)
    return true;
  // A known motion decides: a bike at a red light stops within the filter from 4 m/s (review 2 R3-1). Without it (no
  // sensor, no access) only a fast last position is a loss; otherwise a stop is far more often the silence's cause.
  if (m_isStill)
    return !*m_isStill;
  return GetTrustedDoppler() >= kSurelyMovingSpeed;
}

std::optional<double> PositionQuality::GetNextChange(double seconds) const
{
  std::optional<double> next;
  if (auto const deadline = GetSilentDeadline(); deadline && *deadline > seconds)
    next = *deadline;
  if (auto const staleAt = GetStaleAt(); staleAt && *staleAt > seconds)
    next = std::min(next.value_or(*staleAt), *staleAt);
  double const lostAt = std::max(m_lastFixSeconds.value_or(0), m_armedAt) + GetLostSeconds();
  if (!m_isResting && lostAt > seconds)
    next = std::min(next.value_or(lostAt), lostAt);
  return next;
}
}  // namespace wearable
