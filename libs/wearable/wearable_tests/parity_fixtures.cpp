#include "wearable/wearable_tests/parity_fixtures.hpp"

#include "testing/testing.hpp"

#include "wearable/wearable_tests/gps_simulator.hpp"

#include "wearable/guidance.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_rebuild.hpp"
#include "wearable/wearable_framework.hpp"
#include "wearable/workout_energy.hpp"

#include "routing/routing_helpers.hpp"
#include "routing/routing_settings.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"
#include "geometry/point_with_altitude.hpp"

#include "base/assert.hpp"

#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

namespace parity
{
using namespace wearable;
using activity_journal::Fix;
using routing::VehicleType;

namespace
{
std::string const kFolder = "test_data/wearable/parity/";

// The wall clock a fixture starts at; the journal keeps times from its start and the wall time of its anchors.
int64_t constexpr kWallStart = 1'766'300'000'000;
// A snapshot is kept each this often.
int constexpr kProbeSeconds = 10;

// Klagenfurt, as the real-map walks; no map is needed, the positions are the simulator's.
m2::PointD const kBase = mercator::FromLatLon(46.62, 14.30);

m2::PointD At(double east, double north)
{
  double const perMeter = mercator::MetersToMercator(1) / std::cos(46.62 * M_PI / 180);
  return kBase + m2::PointD(east * perMeter, north * perMeter);
}

int64_t Wall(double seconds)
{
  return kWallStart + std::llround(seconds * 1000);
}

// To the journal's milliseconds, so that a replay sees the times the live run saw.
double Ms(double seconds)
{
  return std::round(seconds * 1000) / 1000;
}

std::optional<double> D(double value)
{
  return value;
}

Line MakeLine(std::string const & key, std::vector<std::optional<double>> values, std::string const & text = {})
{
  Line line;
  line.m_key = key;
  line.m_values = std::move(values);
  line.m_text = text;
  return line;
}

std::string Number(std::optional<double> const & value)
{
  if (!value)
    return "none";
  char buffer[40];
  std::snprintf(buffer, sizeof(buffer), "%.17g", *value);
  return buffer;
}

// What an outing feeds the workout, at seconds since its start.
struct Input
{
  enum class Kind
  {
    Fix,
    HeartRate,
    // m_value Pa.
    Pressure,
    // m_value meters under m_fix's position.
    Terrain,
    Plan,
    // The plan of a rest: coarse positions, none passed on.
    RestPlan,
    // m_value 1 still, 0 moving, negative not known any more.
    Motion,
    Pause,
    Resume,
    Lap,
    // At m_fix's position.
    Mark,
  };
  double m_seconds = 0;
  Kind m_kind = Kind::Fix;
  Fix m_fix;
  double m_value = 0;
};

// A stretch walked or ridden along the line from `startSeconds`, as the GPS simulator gives its positions; the height
// goes up by `grade` of the way.
double Move(std::vector<Input> & inputs, std::vector<m2::PointD> const & line, double speed, double startSeconds,
            wearable_tests::GpsSimulation const & simulation, double startAltitude, double grade)
{
  auto const fixes = wearable_tests::Simulate(line, speed, simulation);
  if (fixes.empty())
    return startSeconds;
  double const first = fixes.front().m_timestamp;
  for (auto const & info : fixes)
  {
    double const along = (info.m_timestamp - first) * speed;
    Fix fix;
    fix.m_lat = info.m_latitude;
    fix.m_lon = info.m_longitude;
    fix.m_horizontalAccuracy = info.m_horizontalAccuracy;
    fix.m_altitude = startAltitude + grade * along;
    fix.m_verticalAccuracy = 6;
    fix.m_speed = speed;
    fix.m_speedAccuracy = 0.4;
    fix.m_course = info.m_bearing;
    inputs.push_back({Ms(startSeconds + info.m_timestamp - first), Input::Kind::Fix, fix, 0});
  }
  double length = 0;
  for (size_t i = 1; i < line.size(); ++i)
    length += mercator::DistanceOnEarth(line[i - 1], line[i]);
  return startSeconds + length / speed;
}

// Standing at a point with the GPS's jitter: a position each `every` seconds within `jitter` meters.
void Stand(std::vector<Input> & inputs, m2::PointD const & point, double from, double to, double every, double jitter,
           double accuracy, double altitude)
{
  for (double t = from; t < to; t += every)
  {
    Fix fix;
    auto const latLon = mercator::ToLatLon(point + m2::PointD(mercator::MetersToMercator(jitter * std::sin(t * 0.37)),
                                                              mercator::MetersToMercator(jitter * std::cos(t * 0.53))));
    fix.m_lat = latLon.m_lat;
    fix.m_lon = latLon.m_lon;
    fix.m_horizontalAccuracy = accuracy;
    fix.m_altitude = altitude;
    fix.m_verticalAccuracy = 10;
    inputs.push_back({Ms(t), Input::Kind::Fix, fix, 0});
  }
}

void Heart(std::vector<Input> & inputs, double from, double to, double base)
{
  for (double t = std::ceil(from); t <= to; t += 5)
    inputs.push_back({t, Input::Kind::HeartRate, {}, base + 12 * std::sin(t / 90)});
}

void Sort(std::vector<Input> & inputs)
{
  std::stable_sort(inputs.begin(), inputs.end(),
                   [](Input const & a, Input const & b) { return a.m_seconds < b.m_seconds; });
}

WorkoutSession::Config WalkConfig(std::string const & routeId = {})
{
  WorkoutSession::Config config;
  config.m_kind = WorkoutKind::Walk;
  config.m_vehicle = VehicleType::Pedestrian;
  config.m_autoPause = true;
  config.m_isFree = routeId.empty();
  config.m_lapUnitMeters = 500;
  config.m_distanceFilterMeters = 5;
  config.m_routeId = routeId;
  return config;
}

activity_journal::Header ToHeader(WorkoutSession::Config const & config)
{
  activity_journal::Header header;
  header.m_kind = config.m_kind;
  header.m_vehicle = config.m_vehicle;
  header.m_autoPause = config.m_autoPause;
  header.m_isFree = config.m_isFree;
  header.m_wallStartMs = kWallStart;
  header.m_lapUnitMeters = config.m_lapUnitMeters;
  header.m_distanceFilterMeters = config.m_distanceFilterMeters;
  header.m_routeId = config.m_routeId;
  return header;
}

// The live run: the outing's inputs through the core's target, as the app calls it, with a tick and a snapshot each
// second; what it showed is kept as the expectation.
class Live
{
public:
  Live(WorkoutSession::Config const & config, std::string const & path) : m_target(MakeCoreTarget()), m_path(path)
  {
    m_target->Start(ToHeader(config), path, kMonoStart, kWallStart);
  }

  Target & GetTarget() { return *m_target; }
  Lines & GetLines() { return m_lines; }

  // From `from` to `to`; `onFix` sees each position after the workout took it.
  void Feed(std::vector<Input> const & inputs, double from, double to,
            std::function<void(double, Fix const &)> const & onFix = {})
  {
    size_t i = 0;
    for (double t = from; t <= to; t += 1)
    {
      for (; i < inputs.size() && inputs[i].m_seconds <= t; ++i)
      {
        auto const & input = inputs[i];
        if (input.m_seconds < from)
          continue;
        double const mono = kMonoStart + input.m_seconds;
        switch (input.m_kind)
        {
        case Input::Kind::Fix:
          m_target->Fix(mono, input.m_fix);
          if (onFix)
            onFix(input.m_seconds, input.m_fix);
          break;
        case Input::Kind::HeartRate: m_target->HeartRate(mono, input.m_value); break;
        case Input::Kind::Pressure: m_target->Pressure(mono, input.m_value); break;
        case Input::Kind::Terrain: m_target->Terrain(mono, input.m_fix.m_lat, input.m_fix.m_lon, input.m_value); break;
        case Input::Kind::Plan:
        case Input::Kind::RestPlan: m_target->Plan(mono, {input.m_value, input.m_kind == Input::Kind::RestPlan}); break;
        case Input::Kind::Motion:
          m_target->Motion(mono, input.m_value < 0 ? std::nullopt : std::optional<bool>(input.m_value != 0));
          break;
        case Input::Kind::Pause: m_target->SetPaused(mono, true); break;
        case Input::Kind::Resume: m_target->SetPaused(mono, false); break;
        case Input::Kind::Lap: m_target->Lap(mono); break;
        case Input::Kind::Mark: m_target->Mark(mono, input.m_fix.m_lat, input.m_fix.m_lon); break;
        }
      }
      Second(t);
    }
  }

  void End(double seconds)
  {
    m_target->End(kMonoStart + seconds, Wall(seconds));
    TakeEvents();
  }
  void Kill(double seconds)
  {
    m_lines.insert(m_lines.begin(), MakeLine("kill", {D(seconds)}));
    m_target->Kill();
  }
  void Recover(double seconds) { m_target->Recover(m_path, kMonoStart + seconds, Wall(seconds)); }
  void Finish()
  {
    auto const final = m_target->Final();
    m_lines.insert(m_lines.end(), final.begin(), final.end());
  }

private:
  void Second(double t)
  {
    m_target->Tick(kMonoStart + t, Wall(t));
    auto const snapshot = m_target->Snapshot(t, kMonoStart + t);
    if (static_cast<int64_t>(t) % kProbeSeconds == 0)
    {
      m_lines.push_back(snapshot);
      m_lines.push_back(OutingLine(t, m_target->Outing(kMonoStart + t)));
    }
    TakeEvents();
  }
  void TakeEvents()
  {
    auto const events = m_target->TakeEvents();
    m_lines.insert(m_lines.end(), events.begin(), events.end());
  }

  std::unique_ptr<Target> m_target;
  std::string m_path;
  Lines m_lines;
};

Lines Run(WorkoutSession::Config const & config, std::vector<Input> inputs, double endSeconds, std::string const & path,
          GuidedWalk * guided = nullptr)
{
  Sort(inputs);
  Live live(config, path);
  live.Feed(inputs, 0, endSeconds, [&](double seconds, Fix const & fix)
  {
    if (!guided)
      return;
    // The journal's own fix, as a replay sees it.
    auto const quantized = std::get<Fix>(activity_journal::Quantize({0, fix}).m_data);
    if (auto const progress = guided->OnFix(seconds, quantized, live.GetTarget().Outing(kMonoStart + seconds)))
      live.GetTarget().Progress(kMonoStart + seconds, *progress);
  });
  live.End(endSeconds);
  live.Finish();
  auto lines = live.GetLines();
  if (guided)
    lines.insert(lines.end(), guided->GetLines().begin(), guided->GetLines().end());
  return lines;
}

// A walk with stops and auto-pauses: east, a stop with the GPS silent, north with a pause by the user and a lap by
// hand, a wait at a crossing with the GPS's jitter, on again.
Lines WalkWithStops(std::string const & path)
{
  std::vector<Input> inputs;
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 3;
  simulation.m_noiseMeters = 3;
  double t = Move(inputs, {At(0, 0), At(840, 0)}, 1.4, 0, simulation, 450, 0.04);
  inputs.push_back({std::ceil(t) + 2, Input::Kind::Motion, {}, 1});
  double const resume = std::ceil(t) + 120;
  inputs.push_back({resume, Input::Kind::Motion, {}, 0});
  simulation.m_seed = 2;
  double const north = Move(inputs, {At(840, 0), At(840, 300)}, 1.3, resume, simulation, 483.6, 0.02);
  inputs.push_back({std::ceil(north), Input::Kind::Pause, {}, 0});
  inputs.push_back({std::ceil(north) + 60, Input::Kind::Resume, {}, 0});
  simulation.m_seed = 3;
  t = Move(inputs, {At(840, 300), At(840, 500)}, 1.3, std::ceil(north) + 60, simulation, 489.6, 0.02);
  inputs.push_back({std::ceil(t) - 40, Input::Kind::Lap, {}, 0});
  Stand(inputs, At(840, 500), t, t + 60, 5, 2, 5, 493.6);
  simulation.m_seed = 4;
  t = Move(inputs, {At(840, 500), At(500, 500)}, 1.4, t + 60, simulation, 493.6, -0.03);
  Heart(inputs, 0, t, 115);
  return Run(WalkConfig(), inputs, std::ceil(t) + 5, path);
}

// A ride: up a hill, a red light, down again; laps of a kilometer.
Lines Ride(std::string const & path)
{
  auto config = WalkConfig();
  config.m_kind = WorkoutKind::Ride;
  config.m_vehicle = VehicleType::Bicycle;
  config.m_lapUnitMeters = 1000;
  std::vector<Input> inputs;
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 8;
  simulation.m_noiseMeters = 2;
  double t = Move(inputs, {At(0, 0), At(1800, 600)}, 6, 0, simulation, 420, 0.05);
  inputs.push_back({std::ceil(t) + 1, Input::Kind::Motion, {}, 1});
  inputs.push_back({std::ceil(t) + 40, Input::Kind::Motion, {}, 0});
  simulation.m_seed = 5;
  t = Move(inputs, {At(1800, 600), At(4200, 600)}, 8, std::ceil(t) + 40, simulation, 514.9, -0.03);
  Heart(inputs, 0, t, 135);
  return Run(config, inputs, std::ceil(t) + 3, path);
}

// A walk that a kill stops in the middle: relaunched two minutes later, the user goes on.
Lines KilledAndRecovered(std::string const & path)
{
  std::vector<Input> before;
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 3;
  simulation.m_noiseMeters = 2;
  double const kill = std::floor(Move(before, {At(0, 0), At(700, 0)}, 1.4, 0, simulation, 460, 0.01));
  Heart(before, 0, kill, 118);
  Sort(before);
  Live live(WalkConfig(), path);
  live.Feed(before, 0, kill);
  live.Kill(kill);

  double const relaunch = kill + 120;
  live.Recover(relaunch);
  // The user chose Continue.
  double const resume = relaunch + 5;
  std::vector<Input> continued = {{resume, Input::Kind::Resume, {}, 0}};
  simulation.m_seed = 6;
  // Walked on 150 m during the gap.
  double const end = std::ceil(Move(continued, {At(850, 0), At(850, 500)}, 1.4, resume + 1, simulation, 467, 0.0));
  Heart(continued, resume, end, 118);
  Sort(continued);
  live.Feed(continued, relaunch, end + 3);
  live.End(end + 3);
  live.Finish();
  return live.GetLines();
}

Input MarkAt(double seconds, m2::PointD const & point)
{
  Input mark;
  mark.m_seconds = seconds;
  mark.m_kind = Input::Kind::Mark;
  auto const latLon = mercator::ToLatLon(point);
  mark.m_fix.m_lat = latLon.m_lat;
  mark.m_fix.m_lon = latLon.m_lon;
  return mark;
}

// A walk with marks to go back along: a mark, the GPS lost for five minutes on the way, a mark told twice at one spot,
// killed and continued 150 m on, a mark more. The marks are kept, the ways back break at the gap and at the kill.
Lines WalkWithMarks(std::string const & path)
{
  std::vector<Input> before;
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 3;
  simulation.m_noiseMeters = 2;
  double t = std::ceil(Move(before, {At(0, 0), At(0, 400)}, 1.4, 0, simulation, 460, 0.0));
  before.push_back(MarkAt(t, At(0, 400)));
  simulation.m_seed = 2;
  t = std::ceil(Move(before, {At(0, 400), At(300, 400)}, 1.4, t + 1, simulation, 460, 0.0));
  simulation.m_seed = 3;
  t = std::ceil(Move(before, {At(700, 400), At(700, 700)}, 1.4, t + 300, simulation, 460, 0.0));
  before.push_back(MarkAt(t, At(700, 700)));
  before.push_back(MarkAt(t + 4, At(705, 703)));
  Sort(before);
  double const kill = t + 10;
  Live live(WalkConfig(), path);
  live.Feed(before, 0, kill);
  live.Kill(kill);

  double const relaunch = kill + 120;
  live.Recover(relaunch);
  double const resume = relaunch + 5;
  std::vector<Input> continued = {{resume, Input::Kind::Resume, {}, 0}};
  simulation.m_seed = 4;
  t = std::ceil(Move(continued, {At(700, 850), At(700, 1000)}, 1.4, resume + 1, simulation, 460, 0.0));
  continued.push_back(MarkAt(t, At(700, 1000)));
  simulation.m_seed = 5;
  double const end = std::ceil(Move(continued, {At(700, 1000), At(500, 1100)}, 1.4, t + 1, simulation, 460, 0.0));
  Sort(continued);
  live.Feed(continued, relaunch, end + 3);
  live.End(end + 3);
  live.Finish();
  return live.GetLines();
}

// Killed while a position was written: the file ends in a torn record, which the reader drops; what the outing showed
// before that position is what the file replays to.
Lines TornTail(std::string const & path)
{
  std::vector<Input> inputs;
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 3;
  simulation.m_noiseMeters = 2;
  double const kill = std::floor(Move(inputs, {At(0, 0), At(300, 0)}, 1.4, 0, simulation, 460, 0.0));
  Heart(inputs, 0, kill, 110);
  Sort(inputs);
  Live live(WalkConfig(), path);
  live.Feed(inputs, 0, kill);
  live.Finish();
  auto lines = live.GetLines();
  lines.insert(lines.begin(), MakeLine("kill", {D(kill)}));
  Fix last = inputs.back().m_fix;
  last.m_lon += 0.00005;
  live.GetTarget().Fix(kMonoStart + kill + 0.4, last);
  live.GetTarget().Kill();
  // The last record cut in its middle.
  std::filesystem::resize_file(path, std::filesystem::file_size(path) - 5);
  return lines;
}

// Battery saving (positions each 20 m): a walk, a stand of ten minutes with the GPS's jitter, then its rest (coarse
// positions, none passed on), on again.
Lines SavingStand(std::string const & path)
{
  auto config = WalkConfig();
  config.m_distanceFilterMeters = 20;
  std::vector<Input> inputs = {{0, Input::Kind::Plan, {}, 20}, {0, Input::Kind::Motion, {}, 0}};
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 20;
  simulation.m_noiseMeters = 4;
  simulation.m_accuracyMeters = 10;
  double t = std::ceil(Move(inputs, {At(0, 0), At(0, 400)}, 1.2, 0, simulation, 470, 0.0));
  inputs.push_back({t + 5, Input::Kind::Motion, {}, 1});
  Stand(inputs, At(0, 400), t, t + 60, 10, 8, 15, 470);
  inputs.push_back({t + 60, Input::Kind::RestPlan, {}, 20});
  double const go = t + 600;
  inputs.push_back({go, Input::Kind::Motion, {}, 0});
  inputs.push_back({go, Input::Kind::Plan, {}, 20});
  simulation.m_seed = 7;
  t = Move(inputs, {At(0, 400), At(400, 400)}, 1.2, go + 2, simulation, 470, 0.0);
  return Run(config, inputs, std::ceil(t) + 5, path);
}

// The GPS lost for four minutes while the user walks on (the motion says moving), then back further on.
Lines GpsLost(std::string const & path)
{
  std::vector<Input> inputs = {{0, Input::Kind::Motion, {}, 0}};
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 3;
  simulation.m_noiseMeters = 2;
  double const lost = Move(inputs, {At(0, 0), At(560, 0)}, 1.4, 0, simulation, 455, 0.0);
  double const back = std::ceil(lost) + 240;
  simulation.m_seed = 8;
  double const end = Move(inputs, {At(896, 0), At(896, 400)}, 1.4, back, simulation, 455, 0.0);
  Heart(inputs, 0, end, 112);
  return Run(WalkConfig(), inputs, std::ceil(end) + 5, path);
}

std::shared_ptr<routing::Route> MakeTrack(std::vector<m2::PointD> const & points, m2::PointD const & user,
                                          double altitude = geometry::kDefaultAltitudeMeters)
{
  kml::TrackGeometry track;
  for (auto const & point : points)
    track.emplace_back(point, altitude);
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<routing::Route> route;
  CHECK_EQUAL(builder.BuildTrack(VehicleType::Pedestrian, user, track, route), routing::RouterResultCode::NoError, ());
  return route;
}

// A route by the roads without a map: its line, a turn at each bend, the router's time at a walk's 1.4 m/s. Followed,
// it is rebuilt off it, as a route the router built.
std::shared_ptr<routing::Route> MakeRoadRoute(std::vector<m2::PointD> const & points)
{
  using namespace routing;
  // The route drops its first point: it is given twice.
  std::vector<m2::PointD> geometry = {points.front()};
  geometry.insert(geometry.end(), points.begin(), points.end());
  std::vector<RouteSegment> segments;
  std::vector<double> times;
  double meters = 0;
  for (size_t i = 1; i < geometry.size(); ++i)
  {
    meters += mercator::DistanceOnEarth(geometry[i - 1], geometry[i]);
    times.push_back(meters / 1.4);
    turns::PedestrianDirection direction = turns::PedestrianDirection::None;
    if (i + 1 == geometry.size())
    {
      direction = turns::PedestrianDirection::ReachedYourDestination;
    }
    else if (i > 1)
    {
      m2::PointD const in = geometry[i] - geometry[i - 1], out = geometry[i + 1] - geometry[i];
      double const cross = in.x * out.y - in.y * out.x;
      direction = cross < 0 ? turns::PedestrianDirection::TurnRight : turns::PedestrianDirection::TurnLeft;
    }
    segments.emplace_back(Segment(0, 0, static_cast<uint32_t>(i - 1), true),
                          turns::TurnItem(static_cast<uint32_t>(i), direction),
                          geometry::PointWithAltitude(geometry[i], geometry::kDefaultAltitudeMeters),
                          RouteSegment::RoadNameInfo{"Way " + std::to_string(i)});
  }
  FillSegmentInfo(times, segments);
  auto route = std::make_shared<Route>();
  route->SetGeometry(geometry.begin(), geometry.end());
  route->SetRouteSegments(std::move(segments));
  route->SetRoutingSettings(GetRoutingSettings(VehicleType::Pedestrian));
  return route;
}

std::vector<m2::PointD> RoutePoints()
{
  return {At(0, 0), At(0, 900), At(600, 900), At(600, 1300)};
}

std::vector<m2::PointD> ApproachPoints()
{
  return {At(-250, -150), At(-250, 0), At(0, 0)};
}

enum class Guide
{
  // A track with the approach to it: off the approach a new approach is built; off the track its way back is shown.
  Approach,
  // A track entered at the user, as the Wear OS router follows one (WearRouter::FollowTrack without an approach).
  Track,
  // A route by the roads: rebuilt off it.
  Road,
};

class GuidedWalkImpl : public GuidedWalk
{
public:
  GuidedWalkImpl(Guide guide, OnState onState) : m_onState(std::move(onState))
  {
    if (guide == Guide::Approach)
    {
      m_guidance.emplace(MakeTrack(RoutePoints(), RoutePoints().front()), VehicleType::Pedestrian,
                         MakeTrack(ApproachPoints(), ApproachPoints().front()));
    }
    else if (guide == Guide::Road)
    {
      m_guidance.emplace(MakeRoadRoute(RoutePoints()), VehicleType::Pedestrian);
    }
  }

  std::optional<double> OnFix(double seconds, Fix const & fix, std::optional<RestRatio::Outing> const & outing) override
  {
    m2::PointD const user = mercator::FromLatLon(fix.m_lat, fix.m_lon);
    // As the Wear OS router: the track from the user's first position, without heights (kInvalidAltitude).
    if (!m_guidance)
      m_guidance.emplace(MakeTrack(TrackWalkPoints(), user, geometry::kInvalidAltitude), VehicleType::Pedestrian);
    // What both apps give the guidance (MWMWatchRouter's update, WearRouterJni's nativeUpdate): the time, the
    // position, its accuracy, the speed and the course when known.
    location::GpsInfo info;
    info.m_timestamp = seconds;
    info.m_latitude = fix.m_lat;
    info.m_longitude = fix.m_lon;
    info.m_horizontalAccuracy = fix.m_horizontalAccuracy.value_or(-1);
    if (fix.m_speed)
      info.m_speed = *fix.m_speed;
    if (fix.m_course)
      info.m_bearing = *fix.m_course;
    if (m_buildAt && seconds >= *m_buildAt)
      Rebuild(seconds, user);
    // As both routers: the outing before the position, its ratio to the guidance (a route rebuilt included).
    if (outing)
    {
      m_rests.SetOuting(*outing);
      m_guidance->SetRestRatio(m_rests.Get());
    }
    auto const state = m_guidance->Update(info);
    m_last = state;
    m_lines.push_back(NavLine(seconds, state));
    if (outing)
      m_lines.push_back(ArrivalLine(seconds, state.m_arrivalSeconds));
    if (m_onState)
      m_onState(seconds, state);
    if (!m_buildAt)
    {
      auto const action = m_rebuild.OnPosition(seconds, ms::LatLon(fix.m_lat, fix.m_lon), state.m_rebuilds);
      if (action != RouteRebuild::Action::None)
        m_lines.push_back(MakeLine("guidance", {D(seconds), D(static_cast<double>(action))}, "rebuild"));
      if (action == RouteRebuild::Action::Build)
        m_buildAt = seconds + 3;
    }
    if (state.m_onApproach || state.m_offRoute)
      return {};
    // As the watches tell it: with each position on the line.
    return m_guidance->GetRoute().GetTotalDistanceMeters() - state.m_distanceToEndMeters;
  }

  Lines const & GetLines() const override { return m_lines; }

private:
  // Off the approach a new approach to the route's start; off a route by the roads a new route to the rest of it.
  void Rebuild(double seconds, m2::PointD const & user)
  {
    if (m_last.m_onApproach)
    {
      auto const & start = m_guidance->GetRoute().GetPoly().GetPoints().front();
      m_guidance->OnApproachBuilt(routing::RouterResultCode::NoError, MakeTrack({user, start}, user));
      m_lines.push_back(
          MakeLine("guidance", {D(seconds), D(1), D(m_guidance->GetApproach()->GetTotalDistanceMeters())}, "rebuilt"));
    }
    else
    {
      std::vector<m2::PointD> line = {user, m_last.m_rejoinPoint};
      auto const & points = m_guidance->GetRoute().GetPoly().GetPoints();
      double along = 0;
      for (size_t i = 1; i < points.size(); ++i)
      {
        along += mercator::DistanceOnEarth(points[i - 1], points[i]);
        if (along > m_last.m_rejoinRouteMeters + 1)
          line.push_back(points[i]);
      }
      m_guidance.emplace(MakeRoadRoute(line), VehicleType::Pedestrian);
      m_lines.push_back(
          MakeLine("guidance", {D(seconds), D(0), D(m_guidance->GetRoute().GetTotalDistanceMeters())}, "rebuilt"));
    }
    m_rebuild.OnBuilt(seconds, true);
    m_rebuild.Reset();
    m_buildAt.reset();
  }

  OnState m_onState;
  std::optional<Guidance> m_guidance;
  RestRatio m_rests;
  RouteRebuild m_rebuild;
  RouteFollower::State m_last;
  std::optional<double> m_buildAt;
  Lines m_lines;
};

Lines Guided(Guide guide, std::vector<m2::PointD> const & way, std::string const & routeId, std::string const & path)
{
  std::vector<Input> inputs;
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 5;
  simulation.m_noiseMeters = 2;
  double const end = Move(inputs, way, 1.4, 0, simulation, 440, 0.01);
  Heart(inputs, 0, end, 116);
  GuidedWalkImpl walk(guide, {});
  auto config = WalkConfig(routeId);
  config.m_lapUnitMeters = 0;
  return Run(config, inputs, std::ceil(end) + 5, path, &walk);
}

// A walk along a route by the roads with rests: a pause by hand of 5 min, a stop of 4 min at a corner the motion tells
// still (auto-paused), a lunch of 20 min by hand (a rest of 15), on to the finish. Its arrival counts them.
Lines WalkRests(std::string const & path)
{
  std::vector<Input> inputs;
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 5;
  simulation.m_noiseMeters = 2;
  double t = Move(inputs, {At(0, 0), At(0, 300)}, 1.4, 0, simulation, 440, 0.01);
  double resume = std::ceil(t) + 300;
  inputs.push_back({std::ceil(t), Input::Kind::Pause, {}, 0});
  inputs.push_back({resume, Input::Kind::Resume, {}, 0});
  simulation.m_seed = 2;
  t = Move(inputs, {At(0, 300), At(0, 900)}, 1.4, resume, simulation, 443, 0.01);
  inputs.push_back({std::ceil(t) + 1, Input::Kind::Motion, {}, 1});
  Stand(inputs, At(0, 900), t, t + 240, 5, 2, 5, 449);
  inputs.push_back({std::ceil(t) + 240, Input::Kind::Motion, {}, 0});
  simulation.m_seed = 3;
  t = Move(inputs, {At(0, 900), At(600, 900)}, 1.4, t + 240, simulation, 449, 0);
  resume = std::ceil(t) + 1200;
  inputs.push_back({std::ceil(t), Input::Kind::Pause, {}, 0});
  inputs.push_back({resume, Input::Kind::Resume, {}, 0});
  simulation.m_seed = 4;
  t = Move(inputs, {At(600, 900), At(600, 1300)}, 1.4, resume, simulation, 449, 0.02);
  Heart(inputs, 0, t, 112);
  GuidedWalkImpl walk(Guide::Road, {});
  auto config = WalkConfig("walk_rests");
  config.m_lapUnitMeters = 0;
  return Run(config, inputs, std::ceil(t) + 5, path, &walk);
}

// Off the approach to the east, so that a new approach is built, straight to the start; 400 m along the route, a
// detour of 200 m beside it to the east (a track: its way back shown, not rebuilt), back and on to the finish.
Lines RouteWalk(std::string const & path)
{
  return Guided(Guide::Approach,
                {At(-250, -150), At(-250, -70), At(-160, -70), At(0, 0), At(0, 400), At(70, 430), At(70, 650),
                 At(0, 700), At(0, 900), At(600, 900), At(600, 1300)},
                "route_walk", path);
}

// A route by the roads: off it 250 m along, rebuilt from the user to its rest, followed to the finish.
Lines RoadReroute(std::string const & path)
{
  return Guided(Guide::Road,
                {At(0, 0), At(0, 250), At(80, 300), At(80, 500), At(0, 560), At(0, 900), At(600, 900), At(600, 1300)},
                "road_reroute", path);
}

// A track entered at the user's first position, a detour of 200 m beside it, back and on to its end.
Lines TrackWalk(std::string const & path)
{
  return Guided(Guide::Track,
                {At(0, 0), At(0, 300), At(60, 330), At(60, 530), At(0, 560), At(0, 700), At(400, 700), At(400, 900)},
                "track_walk", path);
}

class CoreTarget : public Target
{
public:
  void Start(activity_journal::Header const & header, std::string const & path, double mono, int64_t wallMs) override
  {
    WorkoutSession::Config config;
    config.m_kind = header.m_kind;
    config.m_vehicle = header.m_vehicle;
    config.m_autoPause = header.m_autoPause;
    config.m_isFree = header.m_isFree;
    config.m_lapUnitMeters = header.m_lapUnitMeters;
    config.m_distanceFilterMeters = header.m_distanceFilterMeters;
    config.m_routeId = header.m_routeId;
    m_session = std::make_unique<WorkoutSession>(config, path, mono, wallMs);
  }
  void Kill() override { m_session.reset(); }
  void Recover(std::string const & path, double mono, int64_t wallMs) override
  {
    m_session = WorkoutSession::Recover(path, mono, wallMs);
    TEST(m_session, (path));
  }
  void Fix(double mono, activity_journal::Fix const & fix) override { m_session->OnFix(mono, fix); }
  void HeartRate(double mono, double bpm) override { m_session->OnHeartRate(mono, bpm); }
  void Pressure(double mono, double pascals) override { m_session->OnPressure(mono, pascals); }
  void Terrain(double mono, double lat, double lon, double meters) override
  {
    m_session->OnTerrain(mono, lat, lon, meters);
  }
  void Plan(double mono, activity_journal::Plan const & plan) override
  {
    PowerPlan power;
    power.m_distanceFilterMeters = plan.m_distanceFilterMeters;
    power.m_location = plan.m_isResting ? LocationAccuracy::Coarse : LocationAccuracy::Precise;
    m_session->OnPowerPlan(mono, power);
  }
  void Motion(double mono, std::optional<bool> isStill) override { m_session->OnMotion(mono, isStill); }
  void Progress(double mono, double passedMeters) override { m_session->OnProgress(mono, passedMeters); }
  void SetPaused(double mono, bool paused) override { m_session->SetPaused(mono, paused); }
  void Lap(double mono) override { m_session->MarkLap(mono); }
  void Mark(double mono, double lat, double lon) override { m_session->DropMark(mono, ms::LatLon(lat, lon)); }
  void End(double mono, int64_t wallMs) override { m_session->End(mono, wallMs); }
  void Tick(double mono, int64_t wallMs) override { m_session->Tick(mono, wallMs); }
  Line Snapshot(double seconds, double mono) override { return SnapshotLine(seconds, m_session->GetSnapshot(mono)); }
  Lines TakeEvents() override
  {
    Lines lines;
    for (auto const & event : m_session->TakeEvents())
      lines.push_back(EventLine(event));
    return lines;
  }
  RestRatio::Outing Outing(double mono) override { return RestRatio::GetOuting(*m_session, mono); }
  Lines Final() override { return FinalLines(*m_session); }

private:
  std::unique_ptr<WorkoutSession> m_session;
};
}  // namespace

std::vector<m2::PointD> TrackWalkPoints()
{
  // In lat, lon of floats, as the Wear OS app passes a line through its JNI.
  std::vector<m2::PointD> points;
  for (auto const & point : {At(0, 0), At(0, 700), At(400, 700), At(400, 900)})
  {
    auto const latLon = mercator::ToLatLon(point);
    points.push_back(mercator::FromLatLon(static_cast<float>(latLon.m_lat), static_cast<float>(latLon.m_lon)));
  }
  return points;
}

std::unique_ptr<GuidedWalk> GuidedWalk::Make(std::string const & name, OnState onState)
{
  if (name == "route_walk")
    return std::make_unique<GuidedWalkImpl>(Guide::Approach, std::move(onState));
  if (name == "road_reroute")
    return std::make_unique<GuidedWalkImpl>(Guide::Road, std::move(onState));
  if (name == "track_walk")
    return std::make_unique<GuidedWalkImpl>(Guide::Track, std::move(onState));
  if (name == "walk_rests")
    return std::make_unique<GuidedWalkImpl>(Guide::Road, std::move(onState));
  return nullptr;
}

Line NavLine(double seconds, RouteFollower::State const & s)
{
  auto const b = [](bool value) { return D(value ? 1.0 : 0.0); };
  return MakeLine("nav", {D(seconds),
                          D(static_cast<double>(s.m_notice)),
                          b(s.m_onRoute),
                          b(s.m_finished),
                          b(s.m_stopReached),
                          b(s.m_wrongWay),
                          b(s.m_snapped),
                          b(s.m_isOffRouteShown),
                          b(s.m_onApproach),
                          b(s.m_routeStarted),
                          b(s.m_rebuilds),
                          b(s.m_isBrief),
                          b(s.m_isTurnPanelDue),
                          D(s.m_distanceToTurnMeters),
                          D(s.m_leftMeters),
                          D(s.m_leftSeconds),
                          D(s.m_distanceToEndMeters),
                          D(s.m_completion),
                          D(s.m_rejoinDistanceMeters),
                          D(s.m_rejoinBearing)});
}

Line ArrivalLine(double seconds, double arrivalSeconds)
{
  return MakeLine("arrival", {D(seconds), D(arrivalSeconds)});
}

Line OutingLine(double seconds, RestRatio::Outing const & outing)
{
  return MakeLine("outing", {D(seconds), D(outing.m_movingSeconds), D(outing.m_restSeconds)});
}

// A walk with the barometer (D-C): up a hill, a stand of ten minutes in a front (2 hPa an hour), down again with the
// sensor silent for 150 s on the way. The terrain's height is read for each position, as both watches read it.
Lines BaroWalk(std::string const & path)
{
  std::vector<Input> inputs = {{0, Input::Kind::Motion, {}, 0}};
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 4;
  simulation.m_noiseMeters = 2;
  double t = Move(inputs, {At(0, 0), At(600, 0)}, 1.3, 0, simulation, 610, 0.08);
  double const stand = std::ceil(t);
  inputs.push_back({stand + 2, Input::Kind::Motion, {}, 1});
  Stand(inputs, At(600, 0), stand, stand + 600, 5, 2, 5, 658);
  double const go = stand + 600;
  inputs.push_back({go, Input::Kind::Motion, {}, 0});
  simulation.m_seed = 9;
  double const end = Move(inputs, {At(600, 0), At(600, 500)}, 1.3, go, simulation, 658, -0.06);
  Sort(inputs);
  // The true height each second between the positions' heights; the terrain's with its error, to the meter.
  std::vector<std::pair<double, double>> heights;
  std::vector<Input> terrain;
  for (auto const & input : inputs)
  {
    if (input.m_kind != Input::Kind::Fix)
      continue;
    heights.emplace_back(input.m_seconds, *input.m_fix.m_altitude);
    // Read for the position a moment after it, as both watches read it.
    terrain.push_back({input.m_seconds, Input::Kind::Terrain, input.m_fix,
                       std::round(*input.m_fix.m_altitude + 3 * std::sin(input.m_seconds / 200))});
  }
  inputs.insert(inputs.end(), terrain.begin(), terrain.end());
  auto const heightAt = [&](double seconds)
  {
    auto const next = std::lower_bound(heights.begin(), heights.end(), std::make_pair(seconds, -1e9));
    if (next == heights.begin())
      return next->second;
    if (next == heights.end())
      return heights.back().second;
    auto const prev = std::prev(next);
    return std::lerp(prev->second, next->second, (seconds - prev->first) / (next->first - prev->first));
  };
  for (double second = 0; second <= end; second += 1)
  {
    if (second > go + 60 && second < go + 210)
      continue;
    // A front's 2 hPa an hour during the stand.
    double const sea = 101'325 - 200 * std::clamp(second - stand, 0.0, 600.0) / 3600;
    // The standard atmosphere, with the sensor's noise of a few pascals.
    double const pascals = sea * std::pow(1 - 0.0065 * heightAt(second) / 288.15, 5.2559) + 3 * std::sin(second * 1.3);
    inputs.push_back({second, Input::Kind::Pressure, {}, pascals});
  }
  return Run(WalkConfig(), inputs, std::ceil(end) + 5, path);
}

std::vector<std::string> const & FixtureNames()
{
  static std::vector<std::string> const kNames = {"walk_stops", "ride",         "route_walk", "road_reroute",
                                                  "track_walk", "kill_recover", "torn_tail",  "saving_stand",
                                                  "gps_lost",   "walk_rests",   "baro_walk",  "back_walk"};
  return kNames;
}

std::string FixturePath(std::string const & name, std::string const & extension)
{
  return GetPlatform().TestsDataPathForFile(kFolder + name + extension);
}

std::string TempPath(std::string const & name)
{
  static std::atomic<int> counter = 0;
  return (std::filesystem::temp_directory_path() /
          ("wearable_" + std::to_string(getpid()) + "_" + std::to_string(counter++) + "_" + name))
      .string();
}

std::optional<std::string> RegenerationFolder()
{
  char const * root = std::getenv("WEARABLE_REGENERATE_FIXTURE");
  if (!root)
    return {};
  auto const folder = std::filesystem::path(root) / "data" / kFolder;
  CHECK(std::filesystem::is_directory(folder), ("WEARABLE_REGENERATE_FIXTURE is the repository's root, with", folder));
  return folder.string();
}

std::optional<Lines> RunLive(std::string const & name, std::string const & path)
{
  using Outing = Lines (*)(std::string const &);
  static std::map<std::string, Outing> const kOutings = {
      {"walk_stops", WalkWithStops}, {"ride", Ride},
      {"route_walk", RouteWalk},     {"road_reroute", RoadReroute},
      {"track_walk", TrackWalk},     {"kill_recover", KilledAndRecovered},
      {"torn_tail", TornTail},       {"saving_stand", SavingStand},
      {"gps_lost", GpsLost},         {"walk_rests", WalkRests},
      {"baro_walk", BaroWalk},       {"back_walk", WalkWithMarks}};
  auto const outing = kOutings.find(name);
  if (outing == kOutings.end())
    return {};
  std::filesystem::remove(path);
  return outing->second(path);
}

std::string ToText(Lines const & lines)
{
  std::string text;
  for (auto const & line : lines)
  {
    text += line.m_key;
    if (!line.m_text.empty())
      text += " " + line.m_text;
    for (auto const & value : line.m_values)
      text += " " + Number(value);
    text += "\n";
  }
  return text;
}

Lines Parse(std::string const & text)
{
  Lines lines;
  std::istringstream in(text);
  std::string row;
  while (std::getline(in, row))
  {
    if (row.empty() || row[0] == '#')
      continue;
    std::istringstream words(row);
    Line line;
    words >> line.m_key;
    std::string word;
    while (words >> word)
    {
      if (word == "none")
      {
        line.m_values.emplace_back();
        continue;
      }
      char * end = nullptr;
      double const value = std::strtod(word.c_str(), &end);
      if (end && *end == '\0' && end != word.c_str())
      {
        TEST(std::isfinite(value), ("Not a number in an expectation:", row));
        line.m_values.emplace_back(value);
      }
      else
      {
        line.m_text = word;
      }
    }
    lines.push_back(std::move(line));
  }
  return lines;
}

std::string ReadFile(std::string const & path)
{
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void WriteFile(std::string const & path, std::string const & text)
{
  std::filesystem::create_directories(std::filesystem::path(path).parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

Lines Select(Lines const & lines, std::string const & key)
{
  Lines selected;
  std::copy_if(lines.begin(), lines.end(), std::back_inserter(selected),
               [&](Line const & line) { return line.m_key == key; });
  return selected;
}

Lines SessionLines(Lines const & lines)
{
  Lines result;
  std::copy_if(lines.begin(), lines.end(), std::back_inserter(result), [](Line const & line)
  { return line.m_key != "nav" && line.m_key != "guidance" && line.m_key != "arrival"; });
  return result;
}

namespace
{
Lines Told(Lines const & lines, Untold const & untold)
{
  Lines told;
  for (auto const & line : lines)
  {
    if (untold.m_keys.count(line.m_key))
      continue;
    auto copy = line;
    if (auto const it = untold.m_values.find(line.m_key); it != untold.m_values.end())
    {
      copy.m_values.clear();
      for (size_t i = 0; i < line.m_values.size(); ++i)
        if (!it->second.count(i))
          copy.m_values.push_back(line.m_values[i]);
    }
    told.push_back(std::move(copy));
  }
  return told;
}
}  // namespace

std::string Compare(Lines const & expectedLines, Lines const & actualLines, Untold const & untold)
{
  auto const expected = Told(expectedLines, untold);
  auto const actual = Told(actualLines, untold);
  for (size_t i = 0; i < std::max(expected.size(), actual.size()); ++i)
  {
    if (i >= expected.size() || i >= actual.size())
    {
      return "line " + std::to_string(i) + ": " + std::to_string(expected.size()) + " lines expected, " +
             std::to_string(actual.size()) + " given; the first one over:\n  " +
             ToText({i < expected.size() ? expected[i] : actual[i]});
    }
    auto const & e = expected[i];
    auto const & a = actual[i];
    std::string const where = "line " + std::to_string(i) + " (" + e.m_key + " " + e.m_text + ")";
    if (e.m_key != a.m_key || e.m_text != a.m_text || e.m_values.size() != a.m_values.size())
      return where + ": expected\n  " + ToText({e}) + "given\n  " + ToText({a});
    for (size_t j = 0; j < e.m_values.size(); ++j)
    {
      auto const & x = e.m_values[j];
      auto const & y = a.m_values[j];
      if ((x && !std::isfinite(*x)) || (y && !std::isfinite(*y)))
        return where + " value " + std::to_string(j) + ": not a number";
      if (x.has_value() != y.has_value())
        return where + " value " + std::to_string(j) + ": " + Number(x) + " expected, " + Number(y) + " given";
      if (!x)
        continue;
      // Wall times are whole milliseconds; the rest within the noise of the platforms' arithmetic.
      double const tolerance = std::abs(*x) > 1e9 ? 0.5 : 1e-6 * std::max(1.0, std::abs(*x));
      if (std::abs(*x - *y) > tolerance)
        return where + " value " + std::to_string(j) + ": " + Number(x) + " expected, " + Number(y) + " given";
    }
  }
  return {};
}

Line SnapshotLine(double seconds, WorkoutSession::Snapshot const & s)
{
  return MakeLine("snapshot",
                  {D(seconds), D(static_cast<double>(s.m_state)), D(s.m_movingSeconds), D(s.m_shownMovingSeconds),
                   D(s.m_totalSeconds), D(s.m_meters), s.m_currentSpeed, s.m_averageSpeed, s.m_altitude, s.m_ascent,
                   s.m_descent, s.m_heartRate, D(s.m_lapCount), D(s.m_positionLost), D(s.m_isMoving)});
}

Line EventLine(WorkoutSession::Event const & e)
{
  return MakeLine("event", {D(static_cast<double>(e.m_type)), D(e.m_seconds), D(e.m_byUser), D(e.m_lap.m_number),
                            D(e.m_lap.m_meters), D(e.m_lap.m_seconds)});
}

Lines FinalLines(WorkoutSession const & session)
{
  Lines lines;
  auto const & header = session.GetHeader();
  lines.push_back(MakeLine("header", {D(static_cast<double>(header.m_kind)), D(static_cast<double>(header.m_vehicle)),
                                      D(header.m_autoPause), D(header.m_isFree), D(header.m_waitsForRoute),
                                      D(header.m_lapUnitMeters), D(header.m_distanceFilterMeters)}));
  lines.push_back(MakeLine("route_id", {}, header.m_routeId.empty() ? "-" : header.m_routeId));
  auto const summary = session.GetSummary();
  lines.push_back(
      MakeLine("summary", {D(static_cast<double>(summary.m_wallStartMs)), D(static_cast<double>(summary.m_wallEndMs)),
                           D(summary.m_movingSeconds), D(summary.m_totalSeconds), D(summary.m_meters), summary.m_ascent,
                           summary.m_descent, summary.m_averageHeartRate, summary.m_maxHeartRate}));
  for (auto const & [from, to] : summary.m_pauses)
  {
    lines.push_back(MakeLine("pause", {D(from), D(to), D(static_cast<double>(session.ToWallMs(from))),
                                       D(static_cast<double>(session.ToWallMs(to)))}));
  }
  for (auto const & lap : summary.m_handLaps)
    lines.push_back(MakeLine("hand_lap", {D(lap.m_meters), D(lap.m_seconds)}));
  for (auto const & p : session.GetSamples())
  {
    lines.push_back(
        MakeLine("sample", {D(p.m_time), D(p.m_distance), p.m_altitude, p.m_heartRate,
                            D(static_cast<double>(session.ToWallMs(session.GetSessionSecondsAtMoving(p.m_time))))}));
  }
  for (auto const & p : session.GetTrack())
  {
    lines.push_back(
        MakeLine("track", {D(p.m_lat), D(p.m_lon), p.m_altitude, D(static_cast<double>(session.ToWallMs(p.m_seconds))),
                           D(p.m_startsStretch ? 1 : 0)}));
  }
  lines.push_back(MakeLine("passed", {session.GetPassedMeters()}));
  // The energy estimated from the samples: it follows the climb, so it shows a difference in the heights too.
  lines.push_back(MakeLine("energy", {GetEnergy(header.m_kind, session.GetSamples())}));
  auto const & marks = session.GetMarks();
  if (marks.empty())
    return lines;
  for (auto const & mark : marks)
  {
    lines.push_back(MakeLine("mark", {D(mark.m_number), D(mark.m_position.m_lat), D(mark.m_position.m_lon),
                                      D(static_cast<double>(session.ToWallMs(mark.m_seconds)))}));
  }
  auto const back = WayBackLines(static_cast<int>(marks.size()), [&](BackSetting setting)
  { return GetBackChoices(session, setting); }, [&](BackChoice const & choice) { return GetWayBack(session, choice); });
  lines.insert(lines.end(), back.begin(), back.end());
  return lines;
}

Lines WayBackLines(int marks, std::function<std::vector<BackChoice>(BackSetting)> const & choices,
                   std::function<std::optional<WayBack>(BackChoice const &)> const & wayBack)
{
  Lines lines;
  for (auto const setting : {BackSetting::Track, BackSetting::Shortest, BackSetting::Ask})
  {
    for (auto const & choice : choices(setting))
    {
      lines.push_back(MakeLine(
          "back_choice", {D(static_cast<double>(setting)), D(choice.m_mark), D(static_cast<double>(choice.m_mode))}));
    }
  }
  std::vector<BackChoice> ways = {{0, BackMode::Shortest}};
  for (int mark = 0; mark <= marks; ++mark)
    ways.push_back({mark, BackMode::Track});
  for (auto const & way : ways)
  {
    auto const back = wayBack(way);
    TEST(back, (way));
    lines.push_back(MakeLine("way_back", {D(way.m_mark), D(static_cast<double>(way.m_mode)), D(back->m_target.m_lat),
                                          D(back->m_target.m_lon)}));
    for (size_t i = 0; i < back->m_line.size(); ++i)
    {
      bool const isBreak = std::find(back->m_breaks.begin(), back->m_breaks.end(), i) != back->m_breaks.end();
      lines.push_back(MakeLine(
          "way_back_point", {D(way.m_mark), D(back->m_line[i].m_lat), D(back->m_line[i].m_lon), D(isBreak ? 1 : 0)}));
    }
  }
  return lines;
}

void TestCards(Target & target,
               std::function<std::vector<screen::CardItem>(BackSetting, bool countsLaps)> const & cards)
{
  using enum screen::Card;
  using Cards = std::vector<screen::CardItem>;
  target.Start(ToHeader(WalkConfig()), "", kMonoStart, kWallStart);
  double mono = kMonoStart;
  double north = 0;
  auto const goTo = [&](double meters)
  {
    for (; north <= meters; north += 1.4)
    {
      Fix fix;
      auto const latLon = mercator::ToLatLon(At(0, north));
      fix.m_lat = latLon.m_lat;
      fix.m_lon = latLon.m_lon;
      fix.m_horizontalAccuracy = 5;
      fix.m_speed = 1.4;
      target.Fix(++mono, fix);
    }
  };
  goTo(20);
  for (auto const setting : {BackSetting::Track, BackSetting::Shortest, BackSetting::Ask})
    TEST_EQUAL(cards(setting, false), (Cards{{Pause}, {Mark}, {Back, false}, {Stop}}), ());
  goTo(100);
  for (auto const setting : {BackSetting::Track, BackSetting::Shortest, BackSetting::Ask})
    TEST_EQUAL(cards(setting, false), (Cards{{Pause}, {Mark}, {Back}, {Stop}}), ());
  target.SetPaused(mono, true);
  TEST_EQUAL(cards(BackSetting::Ask, true), (Cards{{Continue}, {Mark}, {Back}, {Stop}, {Lap}}), ());
}

std::optional<double> GetEnergy(WorkoutKind kind, std::vector<WorkoutPoint> const & samples)
{
  // As the watchOS bridge makes the segments of the samples: a height not known climbs nothing.
  std::vector<WorkoutEnergy::Segment> segments;
  for (size_t i = 1; i < samples.size(); ++i)
  {
    auto const & from = samples[i - 1];
    auto const & to = samples[i];
    double const climb = from.m_altitude && to.m_altitude ? *to.m_altitude - *from.m_altitude : 0;
    segments.push_back({to.m_time - from.m_time, to.m_distance - from.m_distance, climb, to.m_heartRate.value_or(0)});
  }
  auto const activity = kind == WorkoutKind::Ride ? WorkoutEnergy::Activity::Cycling : WorkoutEnergy::Activity::OnFoot;
  return WorkoutEnergy::GetActiveKcal(activity, {kEnergyWeightKg, 0, WorkoutEnergy::Sex::Unknown}, segments);
}

std::unique_ptr<Target> MakeCoreTarget()
{
  return std::make_unique<CoreTarget>();
}

std::optional<double> KillSeconds(Lines const & expected)
{
  auto const kill = Select(expected, "kill");
  return kill.empty() ? std::nullopt : kill.front().m_values.front();
}

Lines Drive(Target & target, activity_journal::Contents const & journal, std::string const & path,
            std::optional<double> killSeconds, std::function<void(double, activity_journal::Fix const &)> const & onFix)
{
  using activity_journal::UserAction;
  auto const & records = journal.m_records;
  int64_t const wallStart = journal.m_header.m_wallStartMs;
  auto const wall = [&](double seconds) { return wallStart + std::llround(seconds * 1000); };
  auto const isEnd = [](activity_journal::Record const & record)
  {
    auto const * action = std::get_if<UserAction>(&record.m_data);
    return action && *action == UserAction::End;
  };
  auto const isRelaunch = [](activity_journal::Record const & record)
  {
    auto const * anchor = std::get_if<activity_journal::Anchor>(&record.m_data);
    return anchor && anchor->m_isRelaunch;
  };
  // Where the outing ends: its End, a kill not followed by a relaunch, else its last record.
  std::optional<double> endSeconds;
  bool relaunched = false;
  for (auto const & record : records)
  {
    relaunched |= isRelaunch(record);
    if (isEnd(record))
      endSeconds = record.m_timeMs / 1000.0;
  }
  if (!killSeconds && relaunched)
  {
    // A field log: killed after the last record before its relaunch.
    for (size_t i = 1; i < records.size(); ++i)
      if (isRelaunch(records[i]))
        killSeconds = std::floor(records[i - 1].m_timeMs / 1000.0);
  }
  double last = records.empty() ? 0 : std::ceil(records.back().m_timeMs / 1000.0);
  if (endSeconds)
    last = *endSeconds;
  else if (killSeconds && !relaunched)
    last = *killSeconds;

  Lines lines;
  if (killSeconds)
    lines.push_back(MakeLine("kill", {D(*killSeconds)}));
  auto const takeEvents = [&]
  {
    auto const events = target.TakeEvents();
    lines.insert(lines.end(), events.begin(), events.end());
  };
  target.Start(journal.m_header, path, kMonoStart, wallStart);
  bool alive = true;
  size_t i = 0;
  for (double t = 0; t <= last; t += 1)
  {
    for (; i < records.size() && records[i].m_timeMs / 1000.0 <= t; ++i)
    {
      auto const & record = records[i];
      double const mono = kMonoStart + record.m_timeMs / 1000.0;
      if (isRelaunch(record))
      {
        target.Recover(path, mono, std::get<activity_journal::Anchor>(record.m_data).m_wallMs);
        alive = true;
        continue;
      }
      if (!alive || isEnd(record))
        continue;
      std::visit([&](auto const & data)
      {
        using T = std::decay_t<decltype(data)>;
        if constexpr (std::is_same_v<T, activity_journal::Fix>)
        {
          target.Fix(mono, data);
          if (onFix)
            onFix(record.m_timeMs / 1000.0, data);
        }
        else if constexpr (std::is_same_v<T, activity_journal::HeartRate>)
        {
          target.HeartRate(mono, data.m_bpm);
        }
        else if constexpr (std::is_same_v<T, activity_journal::Pressure>)
        {
          target.Pressure(mono, data.m_pascals);
        }
        else if constexpr (std::is_same_v<T, activity_journal::Terrain>)
        {
          target.Terrain(mono, data.m_lat, data.m_lon, data.m_meters);
        }
        else if constexpr (std::is_same_v<T, activity_journal::Plan>)
        {
          target.Plan(mono, data);
        }
        else if constexpr (std::is_same_v<T, activity_journal::Motion>)
        {
          target.Motion(mono, data.m_isStill);
        }
        else if constexpr (std::is_same_v<T, activity_journal::Progress>)
        {
          target.Progress(mono, data.m_passedMeters.value_or(0));
        }
        else if constexpr (std::is_same_v<T, UserAction>)
        {
          if (data == UserAction::ManualPause || data == UserAction::ManualResume)
            target.SetPaused(mono, data == UserAction::ManualPause);
          else if (data == UserAction::Lap)
            target.Lap(mono);
        }
        else if constexpr (std::is_same_v<T, activity_journal::Mark>)
        {
          target.Mark(mono, data.m_lat, data.m_lon);
        }
        // Anchors are the session's own writing.
      }, record.m_data);
    }
    if (!alive)
      continue;
    target.Tick(kMonoStart + t, wall(t));
    auto const snapshot = target.Snapshot(t, kMonoStart + t);
    if (static_cast<int64_t>(t) % kProbeSeconds == 0)
    {
      lines.push_back(snapshot);
      lines.push_back(OutingLine(t, target.Outing(kMonoStart + t)));
    }
    takeEvents();
    if (killSeconds && t == *killSeconds)
    {
      if (!relaunched)
        break;
      target.Kill();
      alive = false;
    }
  }
  if (endSeconds)
  {
    target.End(kMonoStart + *endSeconds, wall(*endSeconds));
    takeEvents();
  }
  auto const final = target.Final();
  lines.insert(lines.end(), final.begin(), final.end());
  if (killSeconds && !relaunched)
    target.Kill();
  return lines;
}
}  // namespace parity
