#include "testing/testing.hpp"

#include "wearable/guidance.hpp"
#include "wearable/personal_pace.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/wearable_framework.hpp"
#include "wearable/workout_session.hpp"

#include "routing/route.hpp"

#include "geometry/mercator.hpp"

#include "base/logging.hpp"

#include <cmath>
#include <filesystem>
#include <memory>
#include <vector>

namespace rest_ratio_tests
{
using namespace wearable;
using activity_journal::Fix;

double constexpr kLat = 46.62;
double constexpr kLon = 14.30;
int64_t constexpr kWallStart = 1'766'000'000'000;
double constexpr kMinute = 60;
double constexpr kHour = 3600;

Fix At(double east, double speed)
{
  Fix fix;
  fix.m_lat = kLat;
  fix.m_lon = kLon + east / (111'320.0 * std::cos(kLat * M_PI / 180));
  fix.m_horizontalAccuracy = 5;
  fix.m_speed = speed;
  fix.m_speedAccuracy = 0.3;
  return fix;
}

WorkoutSession::Config WalkConfig()
{
  WorkoutSession::Config config;
  config.m_autoPause = true;
  config.m_isFree = true;
  config.m_distanceFilterMeters = 5;
  return config;
}

std::string TempPath(std::string const & name)
{
  auto const path = std::filesystem::temp_directory_path() / ("wearable_rest_" + name + ".journal");
  std::filesystem::remove(path);
  return path.string();
}

// A walk at 1.4 m/s, a fix each second, paused by hand in [from, to) of each pause (session seconds).
class Walker
{
public:
  explicit Walker(std::string const & path = {}) : m_session(WalkConfig(), path, 0, kWallStart) {}

  void WalkTo(double seconds)
  {
    for (; m_t < seconds; m_t += 1)
    {
      m_east += 1.4;
      m_session.OnFix(m_t, At(m_east, 1.4));
    }
  }
  void RestFor(double seconds)
  {
    m_session.SetPaused(m_t, true);
    m_t += seconds;
    m_session.Tick(m_t, kWallStart + static_cast<int64_t>(m_t * 1000));
    m_session.SetPaused(m_t, false);
  }
  RestRatio::Outing Outing() const { return RestRatio::GetOuting(m_session, m_t); }
  WorkoutSession & Session() { return m_session; }
  double Now() const { return m_t; }

private:
  WorkoutSession m_session;
  double m_t = 0;
  double m_east = 0;
};

double Ratio(RestRatio::Outing const & outing)
{
  RestRatio ratio;
  ratio.SetOuting(outing);
  return ratio.Get();
}

// Without rests the ratio is the prior, then goes to 0 as the moving time grows.
UNIT_TEST(RestRatio_SteadyWalker)
{
  TEST_ALMOST_EQUAL_ABS(RestRatio().Get(), RestRatio::kPrior, 1e-12, ());
  TEST_ALMOST_EQUAL_ABS(Ratio({1, 0, 0}), 0.10, 1e-12, ());
  TEST_ALMOST_EQUAL_ABS(Ratio({1, kHour, 0}), 0.05, 1e-12, ());
  TEST_ALMOST_EQUAL_ABS(Ratio({1, 4 * kHour, 0}), 0.02, 1e-12, ());
  TEST_ALMOST_EQUAL_ABS(Ratio({1, 9 * kHour, 0}), 0.01, 1e-12, ());

  // Through a workout: an hour's walk with no pause.
  Walker walker;
  walker.WalkTo(kHour);
  auto const outing = walker.Outing();
  TEST_EQUAL(outing.m_id, kWallStart, ());
  TEST_ALMOST_EQUAL_ABS(outing.m_movingSeconds, kHour, 2.0, ());
  TEST_EQUAL(outing.m_restSeconds, 0.0, ());
  TEST_ALMOST_EQUAL_ABS(Ratio(outing), 0.05, 1e-3, ());
}

// A walker resting 10 min after each 50 min of walking (rho = 0.2), 4 h of walking in all: the arrival told with the
// rests comes to the true one, the moving time alone stays short by the rests to come.
UNIT_TEST(RestRatio_RegularRestsConverge)
{
  double constexpr kWalk = 50 * kMinute, kRest = 10 * kMinute, kTotalMoving = 4 * kHour;
  Walker walker;
  // The arrival's error at a probe: told (moving time left * (1 + rho)) less the true time left.
  auto const error = [&](double clock)
  {
    auto const outing = walker.Outing();
    TEST_ALMOST_EQUAL_ABS(walker.Now(), clock, 1e-9, ());
    double const left = kTotalMoving - outing.m_movingSeconds;
    // Rests still to come: one after each 50 min of walking, none at the finish.
    double const restsLeft = std::ceil(kTotalMoving / kWalk - 1) - std::floor(outing.m_movingSeconds / kWalk + 1e-6);
    double const truth = left + restsLeft * kRest;
    double const told = left * (1 + Ratio(outing));
    LOG(LINFO, ("At", clock / kMinute, "min: told", told / kMinute, "min, true", truth / kMinute, "min, error",
                (told - truth) / kMinute, "min; moving time alone", (left - truth) / kMinute, "min"));
    return told - truth;
  };
  // At 30 min: no rest yet, the prior.
  walker.WalkTo(30 * kMinute);
  double const at30 = error(30 * kMinute);
  walker.WalkTo(kWalk);
  walker.RestFor(kRest);
  double const at60 = error(kHour);
  walker.WalkTo(kHour + kWalk);
  walker.RestFor(kRest);
  double const at120 = error(2 * kHour);
  // Our numbers: about -26, -2.4 and +2.8 min against -40, -30 and -20 min by the moving time alone.
  TEST_ALMOST_EQUAL_ABS(at30, -26 * kMinute, kMinute, ());
  TEST_LESS(std::abs(at60), 3 * kMinute, ());
  TEST_LESS(std::abs(at120), 3 * kMinute, ());
  // Later the ratio is the walker's own.
  for (int i = 0; i < 8; ++i)
  {
    walker.WalkTo(walker.Now() + kWalk);
    walker.RestFor(kRest);
  }
  TEST_ALMOST_EQUAL_ABS(Ratio(walker.Outing()), 0.2, 0.02, ());
}

// One long lunch counts as a long rest, not as an hour: the arrival is not stretched by it all the way.
UNIT_TEST(RestRatio_LongLunch)
{
  TEST_ALMOST_EQUAL_ABS(RestRatio::GetRestSeconds({{0, 600}, {1000, 1000 + kHour}, {9000, 9300}}), 30 * kMinute, 1e-9,
                        ());
  Walker walker;
  walker.WalkTo(kHour);
  walker.RestFor(10 * kMinute);
  walker.WalkTo(walker.Now() + kHour);
  walker.RestFor(kHour);
  // While it lasts too.
  walker.Session().SetPaused(walker.Now(), true);
  auto lunch = RestRatio::GetOuting(walker.Session(), walker.Now() + 2 * kHour);
  TEST_ALMOST_EQUAL_ABS(lunch.m_restSeconds, 10 * kMinute + 2 * RestRatio::kMaxRestSeconds, 2.0, ());
  walker.Session().SetPaused(walker.Now(), false);
  auto const outing = walker.Outing();
  TEST_ALMOST_EQUAL_ABS(outing.m_movingSeconds, 2 * kHour, 2.0, ());
  TEST_ALMOST_EQUAL_ABS(outing.m_restSeconds, 10 * kMinute + RestRatio::kMaxRestSeconds, 2.0, ());
  // 0.17 instead of 0.42 had the lunch counted whole.
  TEST_ALMOST_EQUAL_ABS(Ratio(outing), (0.1 * kHour + 25 * kMinute) / (3 * kHour), 1e-3, ());
}

// A stop the GPS's silence began while the motion says moving is not a rest until it is settled, nor once withdrawn.
UNIT_TEST(RestRatio_LostGpsIsNoRest)
{
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  session.OnMotion(0, false);
  for (int t = 0; t <= 60; ++t)
    session.OnFix(t, At(1.4 * t, 1.4));
  for (int t = 61; t < 180; ++t)
    session.Tick(t, kWallStart + t * 1000);
  TEST(session.IsPauseProvisional(), ());
  TEST_EQUAL(RestRatio::GetOuting(session, 179).m_restSeconds, 0.0, ());
  // Withdrawn: the gap was walked.
  session.OnFix(180, At(1.4 * 180, 1.4));
  auto const outing = RestRatio::GetOuting(session, 180);
  TEST_EQUAL(outing.m_restSeconds, 0.0, ());
  TEST_ALMOST_EQUAL_ABS(outing.m_movingSeconds, 180.0, 1.0, ());

  // Still by the motion: a stop for sure, a rest from its start.
  WorkoutSession still(WalkConfig(), "", 0, kWallStart);
  still.OnMotion(0, false);
  for (int t = 0; t <= 60; ++t)
    still.OnFix(t, At(1.4 * t, 1.4));
  for (int t = 61; t < 90; ++t)
    still.Tick(t, kWallStart + t * 1000);
  still.OnMotion(90, true);
  TEST(!still.IsPauseProvisional(), ());
  TEST_ALMOST_EQUAL_ABS(RestRatio::GetOuting(still, 120).m_restSeconds, 60.0, 1.0, ());
}

// A workout killed in the middle of an outing with rests and recovered from its journal: the same outing, the time of
// the kill a pause as the core counts it (kRelaunchGapIsPause), up to a rest's cap.
UNIT_TEST(RestRatio_Recovery)
{
  auto const path = TempPath("recovery");
  RestRatio::Outing before;
  {
    Walker walker(path);
    walker.WalkTo(30 * kMinute);
    walker.RestFor(5 * kMinute);
    walker.WalkTo(walker.Now() + 20 * kMinute);
    before = walker.Outing();
    walker.Session().Tick(walker.Now(), kWallStart + static_cast<int64_t>(walker.Now() * 1000));
  }
  double const kill = 55 * kMinute;
  {
    auto recovered = WorkoutSession::Recover(path, kill, kWallStart + static_cast<int64_t>(kill * 1000));
    TEST(recovered, ());
    auto const outing = RestRatio::GetOuting(*recovered, kill);
    TEST_EQUAL(outing.m_id, before.m_id, ());
    TEST_ALMOST_EQUAL_ABS(outing.m_movingSeconds, before.m_movingSeconds, 1.0, ());
    // The second between the last record and the kill.
    TEST_ALMOST_EQUAL_ABS(outing.m_restSeconds, before.m_restSeconds, 2.0, ());
  }
  {
    // Relaunched 20 min later: the gap a pause, counted up to the cap.
    double const relaunch = kill + 20 * kMinute;
    auto recovered = WorkoutSession::Recover(path, relaunch, kWallStart + static_cast<int64_t>(relaunch * 1000));
    TEST(recovered, ());
    auto const outing = RestRatio::GetOuting(*recovered, relaunch);
    TEST_ALMOST_EQUAL_ABS(outing.m_movingSeconds, before.m_movingSeconds, 1.0, ());
    TEST_ALMOST_EQUAL_ABS(outing.m_restSeconds, before.m_restSeconds + RestRatio::kMaxRestSeconds, 2.0, ());
  }
  std::filesystem::remove(path);
}

std::shared_ptr<routing::Route> MakeTrack(std::vector<m2::PointD> const & points)
{
  kml::TrackGeometry track;
  for (auto const & point : points)
    track.emplace_back(point, geometry::kDefaultAltitudeMeters);
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<routing::Route> route;
  CHECK_EQUAL(builder.BuildTrack(routing::VehicleType::Pedestrian, points.front(), track, route),
              routing::RouterResultCode::NoError, ());
  return route;
}

m2::PointD Point(double east, double north)
{
  return mercator::FromLatLon(kLat + north / 111'320.0, kLon + east / (111'320.0 * std::cos(kLat * M_PI / 180)));
}

location::GpsInfo Info(m2::PointD const & point, double seconds)
{
  location::GpsInfo info;
  auto const latLon = mercator::ToLatLon(point);
  info.m_latitude = latLon.m_lat;
  info.m_longitude = latLon.m_lon;
  info.m_timestamp = seconds;
  info.m_horizontalAccuracy = 5;
  info.m_speed = 1.4;
  return info;
}

// The guidance's arrival: the moving time left with the rests, on the approach with the route after it; the time
// left itself stays the moving time.
UNIT_TEST(RestRatio_GuidanceArrival)
{
  auto const route = MakeTrack({Point(0, 0), Point(0, 1000)});
  auto const approach = MakeTrack({Point(-300, 0), Point(0, 0)});
  Guidance guidance(route, routing::VehicleType::Pedestrian, approach);
  double const routeSeconds = guidance.GetSeconds(0, route->GetTotalDistanceMeters());
  TEST_GREATER(routeSeconds, 0, ());

  auto state = guidance.Update(Info(Point(-300, 0), 0));
  TEST(state.m_onApproach, ());
  // Without a ratio (the ruler): no rests.
  TEST_ALMOST_EQUAL_ABS(state.m_arrivalSeconds, state.m_leftSeconds + routeSeconds, 1e-6, ());
  guidance.SetRestRatio(0.2);
  state = guidance.Update(Info(Point(-290, 0), 7));
  TEST(state.m_onApproach, ());
  TEST_ALMOST_EQUAL_ABS(state.m_arrivalSeconds, (state.m_leftSeconds + routeSeconds) * 1.2, 1e-6, ());

  double t = 10;
  for (double north = 0; north <= 500; north += 10, t += 7)
    state = guidance.Update(Info(Point(0, north), t));
  TEST(!state.m_onApproach, ());
  TEST_GREATER(state.m_leftSeconds, 0, ());
  TEST_ALMOST_EQUAL_ABS(state.m_arrivalSeconds, state.m_leftSeconds * 1.2, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(guidance.GetSecondsWithRests(500, 800), guidance.GetSeconds(500, 800) * 1.2, 1e-9, ());
}
}  // namespace rest_ratio_tests
