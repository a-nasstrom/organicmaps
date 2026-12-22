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

// Learned per way of travel and kept between outings: a first outing starts from the prior, the next from the outings
// before (long enough to tell), the recent ones counting as much.
UNIT_TEST(RestRatio_KeptBetweenOutings)
{
  RestRatio walks;
  TEST_ALMOST_EQUAL_ABS(walks.GetPrior(), RestRatio::kPrior, 1e-12, ("a first outing"));
  // A walk of 3 h moving with 36 min of rests (0.2).
  walks.SetOuting({1, 3 * kHour, 36 * kMinute});
  TEST_ALMOST_EQUAL_ABS(walks.GetPrior(), RestRatio::kPrior, 1e-12, ("under way: not its own prior"));
  TEST_ALMOST_EQUAL_ABS(walks.Get(), (0.1 * kHour + 36 * kMinute) / (4 * kHour), 1e-12, ());
  // The next outing: its prior is drawn to the last one.
  walks.SetOuting({2, 0, 0});
  double const prior = (0.1 * kHour + 36 * kMinute) / (4 * kHour);
  TEST_ALMOST_EQUAL_ABS(walks.GetPrior(), prior, 1e-12, ());
  TEST_ALMOST_EQUAL_ABS(walks.Get(), prior, 1e-12, ());
  // A short one (20 min) teaches nothing, whatever its stop.
  walks.SetOuting({3, 20 * kMinute, 15 * kMinute});
  walks.SetOuting({4, 0, 0});
  TEST_ALMOST_EQUAL_ABS(walks.GetPrior(), prior, 1e-12, ("outing 2 had no moving time, 3 was short"));

  // Many long outings: at most 10 h kept, the recent ones counting as much.
  for (int64_t id = 10; id < 20; ++id)
    walks.SetOuting({id, 3 * kHour, 0});
  walks.SetOuting({100, 0, 0});
  // 0.2 faded away: after 30 h without rests the kept ratio is close to 0, drawn to the prior's hour.
  TEST_LESS(walks.GetPrior(), 0.02, ());
  TEST_GREATER(walks.GetPrior(), 0.009, ());
}

// A ride with many red lights and short stops: its own ratio, kept apart from the walks' (the bridges keep one each).
UNIT_TEST(RestRatio_Ride)
{
  // 2 h riding, 24 red lights of 45 s and one stop of 20 min (counted 15).
  std::vector<std::pair<double, double>> pauses;
  double t = 0;
  for (int i = 0; i < 24; ++i, t += 345)
    pauses.emplace_back(t + 300, t + 345);
  pauses.emplace_back(t, t + 20 * kMinute);
  double const rests = RestRatio::GetRestSeconds(pauses);
  TEST_ALMOST_EQUAL_ABS(rests, 24 * 45 + RestRatio::kMaxRestSeconds, 1e-9, ());
  RestRatio rides;
  rides.SetOuting({7, 2 * kHour, rests});
  TEST_ALMOST_EQUAL_ABS(rides.Get(), (0.1 * kHour + rests) / (3 * kHour), 1e-12, ());
  RestRatio walks;
  auto const kept = FromKeptText(ToKeptText({}, rides));
  TEST(kept, ());
  rides = kept->second;
  rides.SetOuting({8, 0, 0});
  TEST_ALMOST_EQUAL_ABS(rides.GetPrior(), (0.1 * kHour + rests) / (3 * kHour), 1e-12, ());
  TEST_ALMOST_EQUAL_ABS(walks.GetPrior(), RestRatio::kPrior, 1e-12, ());
}

// Saved each minute and read again after a relaunch in the middle of an outing: the outing counts once, as the one
// under way when the workout tells it again, as the last one before when another begins.
UNIT_TEST(RestRatio_KeptAcrossARelaunch)
{
  RestRatio rests;
  rests.SetOuting({1, 4 * kHour, kHour});
  rests.SetOuting({2, kHour, 0});
  double const prior = rests.GetPrior();
  for (int minute = 0; minute < 3; ++minute)
    rests.SetOuting({2, kHour + minute * kMinute, minute * kMinute});
  auto const text = rests.ToString();
  auto relaunched = RestRatio::FromString(text);
  TEST(relaunched, (text));
  // Before the workout tells it again the outing is among those before (the arrival of a route planned then).
  TEST_ALMOST_EQUAL_ABS(relaunched->GetPrior(), (0.1 * kHour + kHour + 2 * kMinute) / (kHour + 5 * kHour + 2 * kMinute),
                        1e-6, ());
  // Recovered: the same outing again, not twice.
  relaunched->SetOuting({2, kHour + 3 * kMinute, 3 * kMinute});
  TEST_ALMOST_EQUAL_ABS(relaunched->GetPrior(), prior, 1e-6, ());
  rests.SetOuting({2, kHour + 3 * kMinute, 3 * kMinute});
  TEST_ALMOST_EQUAL_ABS(relaunched->Get(), rests.Get(), 1e-6, ());
  TEST_EQUAL(relaunched->ToString(), rests.ToString(), ());
}

// Bounded: a recording left on at home (an hour of "moving" by the GPS's jitter, 40 pauses) gives at most rho 1 and
// teaches the next outings nothing; a hiker resting a third of the time is left as it is and learned from.
UNIT_TEST(RestRatio_Bounded)
{
  RestRatio rests;
  rests.SetOuting({1, kHour, 40 * RestRatio::kMaxRestSeconds});
  TEST_EQUAL(rests.Get(), RestRatio::kMaxRatio, ());
  rests.SetOuting({2, 0, 0});
  TEST_ALMOST_EQUAL_ABS(rests.GetPrior(), RestRatio::kPrior, 1e-12, ("not learned from"));

  // Resting a third of the time: 4 h moving, 2 h resting (rho 0.5 alone).
  rests.SetOuting({3, 4 * kHour, 2 * kHour});
  double const slow = (0.1 * kHour + 2 * kHour) / (5 * kHour);
  TEST_ALMOST_EQUAL_ABS(rests.Get(), slow, 1e-12, ());
  rests.SetOuting({4, 0, 0});
  TEST_ALMOST_EQUAL_ABS(rests.GetPrior(), slow, 1e-12, ("learned from"));

  // Just begun with a long stop: rests over the moving time for a while, bounded, then its own.
  rests.SetOuting({5, 5 * kMinute, RestRatio::kMaxRestSeconds});
  TEST_LESS_OR_EQUAL(rests.Get(), RestRatio::kMaxRatio, ());
}

// A kept text no outings give falls back to the prior; a last outing over the bound is read as none, the kept ones
// stay.
UNIT_TEST(RestRatio_AbsurdKeptText)
{
  for (auto const * text : {"3600.0,36000.0", "50000.0,100.0", "-1.0,0.0", "nan,0.0", "inf,0.0", "3600.0"})
  {
    TEST(!RestRatio::FromString(text), (text));
    auto const kept = FromKeptText(PersonalPace::ToString({}) + "|" + text);
    TEST(kept, (text));
    TEST_ALMOST_EQUAL_ABS(kept->second.Get(), RestRatio::kPrior, 1e-12, (text));
  }
  auto const rests = RestRatio::FromString("7200.0,1440.0;5,300.0,900.0");
  TEST(rests, ());
  TEST_EQUAL(rests->ToString(), "7200.0,1440.0", ());
  TEST_ALMOST_EQUAL_ABS(rests->GetPrior(), (0.1 * kHour + 1440) / (3 * kHour), 1e-12, ());
}

// A stop of 15 min 5 min into a walk: with the user's rests known from 10 h of outings the prior weighs 3 h, not 1, and
// the stop moves the ratio less (review 8). A first outing is as before.
UNIT_TEST(RestRatio_PriorWeighsTheOutingsKept)
{
  RestRatio first;
  first.SetOuting({1, 5 * kMinute, RestRatio::kMaxRestSeconds});
  TEST_ALMOST_EQUAL_ABS(first.Get(), (0.1 * kHour + 15 * kMinute) / (kHour + 5 * kMinute), 1e-12, ());

  RestRatio known;
  for (int64_t id = 10; id < 15; ++id)
    known.SetOuting({id, 2 * kHour, 12 * kMinute});
  known.SetOuting({20, 5 * kMinute, RestRatio::kMaxRestSeconds});
  double const prior = known.GetPrior();
  TEST_ALMOST_EQUAL_ABS(prior, (0.1 * kHour + 60 * kMinute) / (11 * kHour), 1e-9, ());
  double const weight = RestRatio::kMaxPriorWeightSeconds;
  TEST_ALMOST_EQUAL_ABS(known.Get(), (prior * weight + 15 * kMinute) / (weight + 5 * kMinute), 1e-9, ());
  TEST_LESS(known.Get(), first.Get() - 0.1, ());
}

// The kept text: the pace's, then the rests'; a pace's text alone, kept before, has a first outing's rests.
UNIT_TEST(RestRatio_KeptText)
{
  PersonalPace::Bands bands;
  bands[3] = {600, 720};
  RestRatio rests;
  rests.SetOuting({1'766'000'000'000, 3 * kHour, 30 * kMinute});
  rests.SetOuting({1'766'100'000'000, 2 * kHour, 10 * kMinute});
  auto const text = ToKeptText(bands, rests);
  TEST_EQUAL(text, PersonalPace::ToString(bands) + "|10800.0,1800.0;1766100000000,7200.0,600.0", ());
  auto const kept = FromKeptText(text);
  TEST(kept, ());
  TEST_EQUAL(kept->first[3].m_seconds, 720.0, ());
  TEST_EQUAL(kept->second.ToString(), rests.ToString(), ());
  TEST_ALMOST_EQUAL_ABS(kept->second.GetPrior(), (0.1 * kHour + 40 * kMinute) / (6 * kHour), 1e-9, ());

  auto const old = FromKeptText(PersonalPace::ToString(bands));
  TEST(old, ());
  TEST_EQUAL(old->first[3].m_routeSeconds, 600.0, ());
  TEST_ALMOST_EQUAL_ABS(old->second.Get(), RestRatio::kPrior, 1e-12, ());
  // Rests not read: a first outing's, the pace kept.
  auto const broken = FromKeptText(PersonalPace::ToString(bands) + "|x");
  TEST(broken, ());
  TEST_ALMOST_EQUAL_ABS(broken->second.Get(), RestRatio::kPrior, 1e-12, ());
  TEST(!FromKeptText("x|10800.0,1800.0"), ());
  TEST(!RestRatio::FromString("1,-2"), ());
  TEST(!RestRatio::FromString("1,2;3,4"), ());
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

  // Before it is followed: the route's and the approach's time, with the rests (both bridges' route overview).
  double const approachSeconds = approach->GetTotalTimeSec();
  TEST_ALMOST_EQUAL_ABS(guidance.GetPlannedArrivalSeconds(), routeSeconds + approachSeconds, 1e-9, ());
  guidance.SetRestRatio(0.2);
  TEST_ALMOST_EQUAL_ABS(guidance.GetPlannedArrivalSeconds(), (routeSeconds + approachSeconds) * 1.2, 1e-9, ());
  guidance.SetRestRatio(0);

  // Before the first position: the planned one, not 0 (review 8: "now" on a relaunch indoors).
  TEST_ALMOST_EQUAL_ABS(guidance.GetArrivalSeconds(), routeSeconds + approachSeconds, 1e-9, ());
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
  // 500 m along: a place 300 m on, with the rests.
  TEST_ALMOST_EQUAL_ABS(guidance.GetWayTo(800).m_seconds, guidance.GetSeconds(500, 800) * 1.2, 1.0, ());
}
// The arrival shown through a rest of 10 min, second by second, after an hour's walk along a long route, as both
// watches refresh it each second while paused (the outing to the router, Guidance::GetArrivalSeconds) and at each
// position: it slides with the clock and with the rest counted as it grows, 1 + L / (T0 + T_moving) s each second
// (L the moving time left), and goes on from there when the user moves off. Refreshed only at positions, as before,
// it stood still and jumped by L * rest / (T0 + T_moving) at the first one.
UNIT_TEST(RestRatio_ArrivalThroughARest)
{
  auto const route = MakeTrack({Point(0, 0), Point(20'000, 0)});
  Guidance guidance(route, routing::VehicleType::Pedestrian);
  WorkoutSession session(WalkConfig(), "", 0, kWallStart);
  RestRatio rests;
  double east = 0;
  // The arrival as a time of day (session seconds) at each refresh.
  auto const refresh = [&](double t)
  {
    rests.SetOuting(RestRatio::GetOuting(session, t));
    guidance.SetRestRatio(rests.Get());
  };
  auto const walk = [&](double t)
  {
    east += 1.4;
    session.OnFix(t, At(east, 1.4));
    refresh(t);
    auto info = Info(Point(east, 0), t);
    return t + guidance.Update(info).m_arrivalSeconds;
  };
  double t = 0;
  double arrival = 0;
  // When the arrival was last refreshed: a step is weighed against the time since.
  double refreshed = 0;
  for (; t < kHour; t += 1)
  {
    arrival = walk(t);
    refreshed = t;
  }
  double const left = guidance.GetArrivalSeconds() / (1 + guidance.GetRestRatio());
  double const moving = RestRatio::GetOuting(session, t).m_movingSeconds;
  double const slope = 1 + left / (RestRatio::kPriorSeconds + moving);

  // Paused by hand for 10 min: refreshed each second.
  session.SetPaused(t, true);
  double const before = arrival;
  double maxStep = 0;
  for (double const end = t + 10 * kMinute; t < end;)
  {
    t += 1;
    session.Tick(t, kWallStart + static_cast<int64_t>(t * 1000));
    refresh(t);
    double const now = t + guidance.GetArrivalSeconds();
    // Seconds of arrival a second of the clock.
    double const step = (now - arrival) / (t - refreshed);
    maxStep = std::max(maxStep, step);
    TEST_GREATER_OR_EQUAL(step, 1 - 1e-6, (t));
    arrival = now;
    refreshed = t;
  }
  TEST_LESS_OR_EQUAL(maxStep, slope + 1e-3, ());
  LOG(LINFO, ("Through 10 min of rest with", left / kMinute, "min left after", moving / kMinute,
              "min moving: the arrival moved", (arrival - before) / kMinute, "min, at most", maxStep, "s a second;",
              "refreshed only at positions it jumped",
              left * 10 * kMinute / (RestRatio::kPriorSeconds + moving) / kMinute, "min at the first one"));
  TEST_ALMOST_EQUAL_ABS(arrival - before, 10 * kMinute * slope, 2.0, ());

  // On again: the first position goes on from the last value.
  session.SetPaused(t, false);
  t += 1;
  double const resumed = walk(t);
  TEST_LESS_OR_EQUAL(std::abs(resumed - arrival), slope + 2.0, ("no jump at the resume"));
  arrival = resumed;
  for (double const end = t + 5 * kMinute; t < end;)
  {
    t += 1;
    double const now = walk(t);
    TEST_LESS_OR_EQUAL(std::abs(now - arrival), 1.0, (t));
    arrival = now;
  }

  // A stop the auto-pause tells by the GPS's silence, dated back to the last position: when it is told, the seconds
  // already stood count at once, at most the silence (D / v_stop, under a minute) times L / (T0 + T_moving).
  double const silenceSlope = 1 + guidance.GetArrivalSeconds() / (1 + guidance.GetRestRatio()) /
                                      (RestRatio::kPriorSeconds + RestRatio::GetOuting(session, t).m_movingSeconds);
  maxStep = 0;
  for (double const end = t + 5 * kMinute; t < end;)
  {
    t += 1;
    session.Tick(t, kWallStart + static_cast<int64_t>(t * 1000));
    refresh(t);
    double const now = t + guidance.GetArrivalSeconds();
    maxStep = std::max(maxStep, now - arrival);
    arrival = now;
  }
  TEST_EQUAL(session.GetState(), WorkoutSession::State::AutoPaused, ());
  TEST_LESS_OR_EQUAL(maxStep, silenceSlope + kMinute * (silenceSlope - 1), ());
  LOG(LINFO, ("An auto-pause told after its silence: the arrival's largest step", maxStep, "s"));
}
}  // namespace rest_ratio_tests
