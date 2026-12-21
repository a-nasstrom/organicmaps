#include "wearable/wearable_tests/parity_fixtures.hpp"

#include "testing/testing.hpp"

#include "wearable/wearable_tests/gps_simulator.hpp"

#include "wearable/guidance.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_rebuild.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"
#include "geometry/point_with_altitude.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <sstream>

namespace parity
{
using namespace wearable;
using activity_journal::Fix;
using routing::VehicleType;

namespace
{
std::string const kFolder = "test_data/wearable/parity/";

// The clocks of a fixture: any, the journal keeps times from its start and the wall time of its anchors.
double constexpr kMonoStart = 10'000;
int64_t constexpr kWallStart = 1'766'300'000'000;

// Klagenfurt, as the real-map walks; no map is needed, the positions are the simulator's.
m2::PointD const kBase = mercator::FromLatLon(46.62, 14.30);

m2::PointD At(double east, double north)
{
  double const perMeter = mercator::MetersToMercator(1) / std::cos(46.62 * M_PI / 180);
  return kBase + m2::PointD(east * perMeter, north * perMeter);
}

// What an outing feeds the workout, at seconds since its start.
struct Input
{
  enum class Kind
  {
    Fix,
    HeartRate,
    Plan,
    // The plan of a rest: coarse positions, none passed on.
    RestPlan,
    // m_value 1 still, 0 moving, negative not known any more.
    Motion,
    Pause,
    Resume,
    Lap,
  };
  double m_seconds = 0;
  Kind m_kind = Kind::Fix;
  Fix m_fix;
  double m_value = 0;
};

// A stretch walked or ridden along the line from `startSeconds`, as the GPS simulator gives its positions; the height
// goes up by `grade` of the way.
double Move(std::vector<Input> & inputs, std::vector<m2::PointD> const & line, double speed, double startSeconds,
            wearable_tests::GpsSimulation const & simulation, double startAltitude, double grade, bool doppler = true)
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
    if (doppler)
    {
      fix.m_speed = speed;
      fix.m_speedAccuracy = 0.4;
      fix.m_course = info.m_bearing;
    }
    inputs.push_back({startSeconds + info.m_timestamp - first, Input::Kind::Fix, fix, 0});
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
    inputs.push_back({t, Input::Kind::Fix, fix, 0});
  }
}

void Heart(std::vector<Input> & inputs, double from, double to, double base)
{
  for (double t = from; t <= to; t += 5)
    inputs.push_back({t, Input::Kind::HeartRate, {}, base + 12 * std::sin(t / 90)});
}

void Sort(std::vector<Input> & inputs)
{
  std::stable_sort(inputs.begin(), inputs.end(),
                   [](Input const & a, Input const & b) { return a.m_seconds < b.m_seconds; });
}

int64_t Wall(double seconds)
{
  return kWallStart + std::llround(seconds * 1000);
}

// The inputs from `from` to `to` with a tick each second, as with the screen on; `onFix` sees each position after the
// workout took it (the guided walk's progress).
void Feed(WorkoutSession & session, std::vector<Input> const & inputs, double from, double to,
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
        session.OnFix(mono, input.m_fix);
        if (onFix)
          onFix(input.m_seconds, input.m_fix);
        break;
      case Input::Kind::HeartRate: session.OnHeartRate(mono, input.m_value); break;
      case Input::Kind::Plan:
      case Input::Kind::RestPlan:
      {
        PowerPlan plan;
        plan.m_distanceFilterMeters = input.m_value;
        plan.m_location = input.m_kind == Input::Kind::RestPlan ? LocationAccuracy::Coarse : LocationAccuracy::Precise;
        session.OnPowerPlan(mono, plan);
        break;
      }
      case Input::Kind::Motion:
        session.OnMotion(mono, input.m_value < 0 ? std::nullopt : std::optional<bool>(input.m_value != 0));
        break;
      case Input::Kind::Pause: session.SetPaused(mono, true); break;
      case Input::Kind::Resume: session.SetPaused(mono, false); break;
      case Input::Kind::Lap: session.MarkLap(mono); break;
      }
    }
    session.Tick(kMonoStart + t, Wall(t));
    session.TakeEvents();
  }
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

void Run(WorkoutSession::Config const & config, std::vector<Input> inputs, double endSeconds, std::string const & path,
         std::function<void(double, Fix const &)> const & onFix = {})
{
  Sort(inputs);
  WorkoutSession session(config, path, kMonoStart, kWallStart);
  Feed(session, inputs, 0, endSeconds, onFix);
  session.End(kMonoStart + endSeconds, Wall(endSeconds));
  // The file replays to what the outing was live.
  auto const contents = activity_journal::Read(path);
  TEST(contents, (path));
  TEST_EQUAL(WorkoutSession::Replay(*contents)->GetSummary(), session.GetSummary(), (path));
}

// A walk with stops and auto-pauses: east, a stop with the GPS silent, north with a pause by the user and a lap by
// hand, a wait at a crossing with the GPS's jitter, on again.
void WalkWithStops(std::string const & path)
{
  std::vector<Input> inputs;
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 3;
  simulation.m_noiseMeters = 3;
  double t = Move(inputs, {At(0, 0), At(840, 0)}, 1.4, 0, simulation, 450, 0.04);
  inputs.push_back({t + 2, Input::Kind::Motion, {}, 1});
  double const resume = t + 120;
  inputs.push_back({resume, Input::Kind::Motion, {}, 0});
  simulation.m_seed = 2;
  double const north = Move(inputs, {At(840, 0), At(840, 300)}, 1.3, resume, simulation, 483.6, 0.02);
  inputs.push_back({north, Input::Kind::Pause, {}, 0});
  inputs.push_back({north + 60, Input::Kind::Resume, {}, 0});
  simulation.m_seed = 3;
  t = Move(inputs, {At(840, 300), At(840, 500)}, 1.3, north + 60, simulation, 489.6, 0.02);
  inputs.push_back({t - 40, Input::Kind::Lap, {}, 0});
  Stand(inputs, At(840, 500), t, t + 60, 5, 2, 5, 493.6);
  simulation.m_seed = 4;
  t = Move(inputs, {At(840, 500), At(500, 500)}, 1.4, t + 60, simulation, 493.6, -0.03);
  Heart(inputs, 0, t, 115);
  Run(WalkConfig(), inputs, std::ceil(t) + 5, path);
}

// A ride: up a hill, a red light, down again; laps of a kilometer.
void Ride(std::string const & path)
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
  inputs.push_back({t + 1, Input::Kind::Motion, {}, 1});
  inputs.push_back({t + 40, Input::Kind::Motion, {}, 0});
  simulation.m_seed = 5;
  t = Move(inputs, {At(1800, 600), At(4200, 600)}, 8, t + 40, simulation, 514.9, -0.03);
  Heart(inputs, 0, t, 135);
  Run(config, inputs, std::ceil(t) + 3, path);
}

// A walk that a kill stops in the middle: relaunched two minutes later, the user goes on.
void KilledAndRecovered(std::string const & path)
{
  std::vector<Input> before, after;
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 3;
  simulation.m_noiseMeters = 2;
  double const kill = Move(before, {At(0, 0), At(700, 0)}, 1.4, 0, simulation, 460, 0.01);
  Heart(before, 0, kill, 118);
  Sort(before);
  auto session = std::make_unique<WorkoutSession>(WalkConfig(), path, kMonoStart, kWallStart);
  Feed(*session, before, 0, std::floor(kill));
  // Killed: no End, the file as the last flush and the records after it left it.
  session.reset();

  double const relaunch = std::floor(kill) + 120;
  session = WorkoutSession::Recover(path, kMonoStart + relaunch, Wall(relaunch));
  TEST(session, (path));
  // The user chose Continue.
  double const resume = relaunch + 5;
  std::vector<Input> continued = {{resume, Input::Kind::Resume, {}, 0}};
  simulation.m_seed = 6;
  // Walked on 150 m during the gap.
  double const end = Move(continued, {At(850, 0), At(850, 500)}, 1.4, resume + 1, simulation, 467, 0.0);
  Heart(continued, resume, end, 118);
  Sort(continued);
  Feed(*session, continued, relaunch, std::ceil(end) + 3);
  session->End(kMonoStart + std::ceil(end) + 3, Wall(std::ceil(end) + 3));
}

// Battery saving (positions each 20 m): a walk, a stand of ten minutes with the GPS's jitter, then its rest (coarse
// positions, none passed on), on again.
void SavingStand(std::string const & path)
{
  auto config = WalkConfig();
  config.m_distanceFilterMeters = 20;
  std::vector<Input> inputs = {{0, Input::Kind::Plan, {}, 20}, {0, Input::Kind::Motion, {}, 0}};
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 20;
  simulation.m_noiseMeters = 4;
  simulation.m_accuracyMeters = 10;
  double t = Move(inputs, {At(0, 0), At(0, 400)}, 1.2, 0, simulation, 470, 0.0);
  inputs.push_back({t + 5, Input::Kind::Motion, {}, 1});
  Stand(inputs, At(0, 400), t, t + 60, 10, 8, 15, 470);
  inputs.push_back({t + 60, Input::Kind::RestPlan, {}, 20});
  double const go = t + 600;
  inputs.push_back({go, Input::Kind::Motion, {}, 0});
  inputs.push_back({go, Input::Kind::Plan, {}, 20});
  simulation.m_seed = 7;
  t = Move(inputs, {At(0, 400), At(400, 400)}, 1.2, go + 2, simulation, 470, 0.0);
  Run(config, inputs, std::ceil(t) + 5, path);
}

// The GPS lost for four minutes while the user walks on (the motion says moving), then back further on.
void GpsLost(std::string const & path)
{
  std::vector<Input> inputs = {{0, Input::Kind::Motion, {}, 0}};
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 3;
  simulation.m_noiseMeters = 2;
  double const lost = Move(inputs, {At(0, 0), At(560, 0)}, 1.4, 0, simulation, 455, 0.0);
  double const back = lost + 240;
  simulation.m_seed = 8;
  double const end = Move(inputs, {At(896, 0), At(896, 400)}, 1.4, back, simulation, 455, 0.0);
  Heart(inputs, 0, end, 112);
  Run(WalkConfig(), inputs, std::ceil(end) + 5, path);
}

// The guided walk: its route and approach, as tracks (no map needed).
std::shared_ptr<routing::Route> MakeTrack(std::vector<m2::PointD> const & points)
{
  kml::TrackGeometry track;
  for (auto const & point : points)
    track.emplace_back(point, geometry::kDefaultAltitudeMeters);
  WearableFramework framework({});
  RouteBuilder builder(framework.GetDataSource());
  std::shared_ptr<routing::Route> route;
  CHECK_EQUAL(builder.BuildTrack(VehicleType::Pedestrian, points.front(), track, route),
              routing::RouterResultCode::NoError, ());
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

// Follows the guided walk's positions as both watches do: the guidance along the route with its approach; off it for
// sure, RouteRebuild's answer; a build that takes 3 s, the new route from the user to the rest of the old one, as the
// watches rebuild by the roads; the progress along the line followed for the journal.
class GuidedWalk
{
public:
  GuidedWalk() : m_guidance(MakeTrack(RoutePoints()), VehicleType::Pedestrian, MakeTrack(ApproachPoints())) {}

  // The progress to journal, when the user is on the route.
  std::optional<double> OnFix(double seconds, Fix const & fix)
  {
    location::GpsInfo info;
    info.m_source = location::EUser;
    info.m_timestamp = seconds;
    info.m_latitude = fix.m_lat;
    info.m_longitude = fix.m_lon;
    info.m_horizontalAccuracy = fix.m_horizontalAccuracy.value_or(-1);
    if (fix.m_speed)
      info.m_speed = *fix.m_speed;
    if (fix.m_course)
      info.m_bearing = *fix.m_course;
    if (m_buildAt && seconds >= *m_buildAt)
    {
      m2::PointD const user = mercator::FromLatLon(fix.m_lat, fix.m_lon);
      // Off the approach a new approach to the route's start; off a route by the roads a new route to the rest of it
      // (a track followed is not rebuilt: its way back is shown).
      if (m_last.m_onApproach)
      {
        auto const & start = m_guidance.GetRoute().GetPoly().GetPoints().front();
        m_guidance.OnApproachBuilt(routing::RouterResultCode::NoError, MakeTrack({user, start}));
        Add(seconds, "rebuilt", {1.0, m_guidance.GetApproach()->GetTotalDistanceMeters()});
      }
      else
      {
        std::vector<m2::PointD> line = {user, m_last.m_rejoinPoint};
        auto const & points = m_guidance.GetRoute().GetPoly().GetPoints();
        double along = 0;
        for (size_t i = 1; i < points.size(); ++i)
        {
          along += mercator::DistanceOnEarth(points[i - 1], points[i]);
          if (along > m_last.m_rejoinRouteMeters + 1)
            line.push_back(points[i]);
        }
        m_guidance = Guidance(MakeTrack(line), VehicleType::Pedestrian);
        Add(seconds, "rebuilt", {0.0, m_guidance.GetRoute().GetTotalDistanceMeters()});
      }
      m_rebuild.OnBuilt(seconds, true);
      m_rebuild.Reset();
      m_buildAt.reset();
    }
    auto const state = m_guidance.Update(info);
    m_last = state;
    if (state.m_notice != RouteFollower::Notice::None)
      Add(seconds, "notice", {static_cast<double>(state.m_notice)});
    if (state.m_offRoute != m_offRoute)
    {
      m_offRoute = state.m_offRoute;
      Add(seconds, "off_route", {m_offRoute ? 1.0 : 0.0, state.m_rejoinDistanceMeters});
    }
    if (state.m_finished && !m_finished)
    {
      m_finished = true;
      Add(seconds, "finished", {});
    }
    if (!m_buildAt)
    {
      auto const action = m_rebuild.OnPosition(seconds, ms::LatLon(fix.m_lat, fix.m_lon), state.m_rebuilds);
      if (action != RouteRebuild::Action::None)
        Add(seconds, "rebuild", {static_cast<double>(action)});
      if (action == RouteRebuild::Action::Build)
        m_buildAt = seconds + 3;
    }
    if (state.m_onApproach || state.m_offRoute)
      return {};
    double const passed = m_guidance.GetRoute().GetTotalDistanceMeters() - state.m_distanceToEndMeters;
    // As the watches tell it: with each position on the route.
    return passed;
  }

  // Left as the notices came: what is left and the arrival at the end of each minute are not kept.
  Lines const & GetLines() const { return m_lines; }

private:
  void Add(double seconds, std::string const & what, std::vector<double> values)
  {
    Line line;
    line.m_key = "guidance";
    line.m_text = what;
    line.m_values.push_back(seconds);
    for (double const value : values)
      line.m_values.push_back(value);
    m_lines.push_back(std::move(line));
  }

  Guidance m_guidance;
  RouteRebuild m_rebuild;
  RouteFollower::State m_last;
  std::optional<double> m_buildAt;
  bool m_offRoute = false;
  bool m_finished = false;
  Lines m_lines;
};

// Off the approach to the east, so that a new approach is built (the reroute), straight to the start; 400 m along the
// route, a detour of 200 m beside it to the east (a track: its way back shown, not rebuilt), back and on to the finish.
void GuidedWithDetour(std::string const & path)
{
  std::vector<Input> inputs;
  wearable_tests::GpsSimulation simulation;
  simulation.m_stepMeters = 5;
  simulation.m_noiseMeters = 2;
  std::vector<m2::PointD> const way = {At(-250, -150), At(-250, -70), At(-160, -70), At(0, 0),
                                       At(0, 400),     At(70, 430),   At(70, 650),   At(0, 700),
                                       At(0, 900),     At(600, 900),  At(600, 1300)};
  double const end = Move(inputs, way, 1.4, 0, simulation, 440, 0.01);
  Heart(inputs, 0, end, 116);
  GuidedWalk walk;
  auto config = WalkConfig("route_walk");
  config.m_lapUnitMeters = 0;
  Sort(inputs);
  WorkoutSession live(config, path, kMonoStart, kWallStart);
  Feed(live, inputs, 0, std::ceil(end) + 5, [&](double seconds, Fix const & fix)
  {
    // The journal's own fix, as a replay sees it.
    auto const quantized = activity_journal::Quantize({0, fix});
    if (auto const progress = walk.OnFix(seconds, std::get<Fix>(quantized.m_data)))
      live.OnProgress(kMonoStart + seconds, *progress);
  });
  live.End(kMonoStart + std::ceil(end) + 5, Wall(std::ceil(end) + 5));
}

std::string Number(std::optional<double> const & value)
{
  if (!value)
    return "none";
  char buffer[40];
  std::snprintf(buffer, sizeof(buffer), "%.17g", *value);
  return buffer;
}

Line MakeLine(std::string const & key, std::vector<std::optional<double>> values)
{
  Line line;
  line.m_key = key;
  line.m_values = std::move(values);
  return line;
}

std::optional<double> D(double value)
{
  return value;
}
}  // namespace

std::vector<std::string> const & FixtureNames()
{
  static std::vector<std::string> const kNames = {"walk_stops",   "ride",         "route_walk",
                                                  "kill_recover", "saving_stand", "gps_lost"};
  return kNames;
}

std::string FixturePath(std::string const & name, std::string const & extension)
{
  return GetPlatform().TestsDataPathForFile(kFolder + name + extension);
}

std::string WritablePath(std::string const & name, std::string const & extension)
{
  return GetPlatform().WritableDir() + kFolder + name + extension;
}

bool IsRegenerating()
{
  return std::getenv("WEARABLE_REGENERATE_FIXTURE") != nullptr;
}

void Generate(std::string const & name, std::string const & path)
{
  using Outing = void (*)(std::string const &);
  static std::map<std::string, Outing> const kOutings = {
      {"walk_stops", WalkWithStops},    {"ride", Ride},
      {"route_walk", GuidedWithDetour}, {"kill_recover", KilledAndRecovered},
      {"saving_stand", SavingStand},    {"gps_lost", GpsLost}};
  std::filesystem::create_directories(std::filesystem::path(path).parent_path());
  auto const outing = kOutings.find(name);
  if (outing == kOutings.end())
  {
    // A field log (README.md): the outing is the file as the watch wrote it.
    auto const log = FixturePath(name, ".journal");
    if (!std::filesystem::exists(path) || !std::filesystem::equivalent(log, path))
      std::filesystem::copy_file(log, path, std::filesystem::copy_options::overwrite_existing);
    return;
  }
  std::filesystem::remove(path);
  outing->second(path);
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
      if (word == "none")
        line.m_values.emplace_back();
      else if (char * end = nullptr; (std::strtod(word.c_str(), &end), end && *end == '\0'))
        line.m_values.emplace_back(std::strtod(word.c_str(), nullptr));
      else
        line.m_text = word;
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

Lines DescribeSession(WorkoutSession const & session, std::vector<WorkoutSession::Event> const & events)
{
  Lines lines;
  auto const & header = session.GetHeader();
  lines.push_back(MakeLine("header", {D(static_cast<double>(header.m_kind)), D(static_cast<double>(header.m_vehicle)),
                                      D(header.m_autoPause), D(header.m_isFree), D(header.m_waitsForRoute),
                                      D(header.m_lapUnitMeters), D(header.m_distanceFilterMeters)}));
  Line routeId;
  routeId.m_key = "route_id";
  routeId.m_text = header.m_routeId.empty() ? "-" : header.m_routeId;
  lines.push_back(routeId);

  auto const summary = session.GetSummary();
  auto const s = session.GetSnapshot(summary.m_totalSeconds);
  lines.push_back(MakeLine(
      "snapshot", {D(static_cast<double>(s.m_state)), D(s.m_movingSeconds), D(s.m_shownMovingSeconds),
                   D(s.m_totalSeconds), D(s.m_meters), s.m_currentSpeed, s.m_averageSpeed, s.m_altitude, s.m_ascent,
                   s.m_descent, s.m_heartRate, D(s.m_lapCount), D(s.m_positionLost), D(s.m_isMoving)}));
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
  auto const & samples = session.GetSamples();
  if (samples.empty())
  {
    lines.push_back(MakeLine("samples", {D(0)}));
  }
  else
  {
    auto const & p = samples.back();
    double distance = 0;
    for (auto const & sample : samples)
      distance += sample.m_distance;
    lines.push_back(
        MakeLine("samples",
                 {D(static_cast<double>(samples.size())), D(p.m_time), D(p.m_distance), p.m_altitude, p.m_heartRate,
                  D(static_cast<double>(session.ToWallMs(session.GetSessionSecondsAtMoving(p.m_time)))), D(distance)}));
  }
  auto const & track = session.GetTrack();
  if (track.empty())
  {
    lines.push_back(MakeLine("track", {D(0)}));
  }
  else
  {
    auto const & p = track.back();
    lines.push_back(MakeLine("track", {D(static_cast<double>(track.size())), D(p.m_lat), D(p.m_lon), p.m_altitude,
                                       D(static_cast<double>(session.ToWallMs(p.m_seconds)))}));
  }
  for (auto const & e : events)
  {
    lines.push_back(MakeLine("event", {D(static_cast<double>(e.m_type)), D(e.m_seconds), D(e.m_byUser),
                                       D(e.m_lap.m_number), D(e.m_lap.m_meters), D(e.m_lap.m_seconds)}));
  }
  lines.push_back(MakeLine("passed", {session.GetPassedMeters()}));
  return lines;
}

Lines Describe(std::string const & name, activity_journal::Contents const & contents)
{
  std::vector<WorkoutSession::Event> events;
  auto const session = WorkoutSession::Replay(contents, &events);
  auto lines = DescribeSession(*session, events);
  if (name == "route_walk")
  {
    GuidedWalk walk;
    for (auto const & record : contents.m_records)
      if (auto const * fix = std::get_if<Fix>(&record.m_data))
        walk.OnFix(record.m_timeMs / 1000.0, *fix);
    auto const & guidance = walk.GetLines();
    lines.insert(lines.end(), guidance.begin(), guidance.end());
  }
  return lines;
}

Lines Select(Lines const & lines, std::string const & key)
{
  Lines selected;
  std::copy_if(lines.begin(), lines.end(), std::back_inserter(selected),
               [&](Line const & line) { return line.m_key == key; });
  return selected;
}

std::string Compare(Lines const & expected, Lines const & actual)
{
  for (size_t i = 0; i < std::max(expected.size(), actual.size()); ++i)
  {
    if (i >= expected.size() || i >= actual.size())
      return "line " + std::to_string(i) + ": " + std::to_string(expected.size()) + " lines expected, " +
             std::to_string(actual.size()) + " given";
    auto const & e = expected[i];
    auto const & a = actual[i];
    std::string const where = "line " + std::to_string(i) + " (" + e.m_key + " " + e.m_text + ")";
    if (e.m_key != a.m_key || e.m_text != a.m_text || e.m_values.size() != a.m_values.size())
      return where + ": expected\n  " + ToText({e}) + "given\n  " + ToText({a});
    for (size_t j = 0; j < e.m_values.size(); ++j)
    {
      auto const & x = e.m_values[j];
      auto const & y = a.m_values[j];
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
}  // namespace parity
