#include "testing/testing.hpp"

#include "wearable/wearable_tests/parity_fixtures.hpp"

#include "wearable/phone_route.hpp"
#include "wearable/route_rebuild.hpp"
#include "wearable/workout_route.hpp"

#import "MWMWatchRouter.h"

#include <cmath>
#include <vector>

// The watchOS bridge's side of the parity harness. The watch app has no test target that runs without a simulator, so
// its Objective-C++ bridge (iphone/Watch/WatchCoreApi/MWMWatchRouter.mm) is built here for the Mac, where Foundation
// and CoreLocation are the same, and replays each fixture through its own classes to the values the Swift code reads.
// A bridge that tells anything else than the core fails here. The Swift code that reads them is not covered: the app's
// screens and its Health session stay for the devices.
namespace watch_bridge_tests
{
using namespace parity;

std::optional<double> Known(NSNumber * number)
{
  return number ? std::optional<double>(number.doubleValue) : std::nullopt;
}

double Ms(NSDate * date)
{
  return std::round(date.timeIntervalSince1970 * 1000);
}

Line MakeLine(std::string const & key, std::vector<std::optional<double>> values)
{
  Line line;
  line.m_key = key;
  line.m_values = std::move(values);
  return line;
}

// The core's lines of what the watchOS bridge tells: the snapshot without the heart rate and the laps' count, the
// summary's figures, the laps by hand, the samples without their wall time, the way, the events without their times.
Lines CoreSubset(Lines const & expected)
{
  Lines lines;
  auto const header = Select(expected, "header").front().m_values;
  lines.push_back(MakeLine("header", {header[0], header[3], header[4], header[5]}));
  lines.push_back(Select(expected, "route_id").front());
  auto const s = Select(expected, "snapshot").front().m_values;
  lines.push_back(MakeLine("snapshot", {s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7], s[8], s[9], s[12], s[13]}));
  auto const m = Select(expected, "summary").front().m_values;
  lines.push_back(MakeLine("summary", {m[0], m[1], *m[3] - *m[2], m[5], m[6], m[7], m[8]}));
  for (auto const & lap : Select(expected, "hand_lap"))
    lines.push_back(lap);
  auto const samples = Select(expected, "samples").front().m_values;
  lines.push_back(samples.size() > 1 ? MakeLine("samples", {samples[0], samples[1], samples[2], samples[3], samples[4]})
                                     : MakeLine("samples", {samples[0]}));
  lines.push_back(Select(expected, "track").front());
  for (auto const & e : Select(expected, "event"))
  {
    bool const isLap = *e.m_values[0] == static_cast<double>(wearable::WorkoutSession::Event::Type::Lap);
    lines.push_back(isLap
                        ? MakeLine("event", {e.m_values[0], e.m_values[2], e.m_values[3], e.m_values[4], e.m_values[5]})
                        : MakeLine("event", {e.m_values[0], e.m_values[2]}));
  }
  lines.push_back(Select(expected, "passed").front());
  return lines;
}

Lines BridgeValues(std::string const & journal, double endSeconds)
{
  NSArray<MWMWatchWorkoutEvent *> * events = nil;
  MWMWatchWorkout * workout = [MWMWatchWorkout replayJournal:@(journal.c_str()) events:&events];
  TEST(workout, (journal));
  Lines lines;
  lines.push_back(MakeLine("header", {static_cast<double>(workout.kind), workout.isFree ? 1.0 : 0.0,
                                      workout.waitsForRoute ? 1.0 : 0.0, workout.lapMeters}));
  Line routeId;
  routeId.m_key = "route_id";
  routeId.m_text = workout.routeId.length > 0 ? workout.routeId.UTF8String : "-";
  lines.push_back(routeId);
  MWMWatchWorkoutSnapshot * s = [workout snapshotAtJournalSeconds:endSeconds];
  lines.push_back(
      MakeLine("snapshot", {static_cast<double>(s.state), s.movingSeconds, s.shownMovingSeconds, s.totalSeconds,
                            s.meters, Known(s.currentSpeed), Known(s.averageSpeed), Known(s.altitude), Known(s.ascent),
                            Known(s.descent), s.positionLost ? 1.0 : 0.0, s.isMoving ? 1.0 : 0.0}));
  lines.push_back(
      MakeLine("summary", {Ms(workout.startDate), Ms(workout.endDate), workout.pausedSeconds, Known(workout.ascent),
                           Known(workout.descent), Known(workout.averageHeartRate), Known(workout.maxHeartRate)}));
  for (MWMWatchLap * lap in workout.handLaps)
    lines.push_back(MakeLine("hand_lap", {lap.meters, lap.seconds}));
  NSArray<MWMWatchWorkoutSample *> * samples = workout.samples;
  TEST_EQUAL(samples.count, static_cast<NSUInteger>(workout.sampleCount), ());
  if (MWMWatchWorkoutSample * last = samples.lastObject)
  {
    lines.push_back(MakeLine("samples", {static_cast<double>(samples.count), last.time, last.distance,
                                         Known(last.altitude), Known(last.heartRate)}));
  }
  else
  {
    lines.push_back(MakeLine("samples", {0.0}));
  }
  NSArray<CLLocation *> * track = [workout trackFrom:0];
  TEST_EQUAL(track.count, static_cast<NSUInteger>(workout.trackCount), ());
  if (CLLocation * last = track.lastObject)
  {
    lines.push_back(MakeLine(
        "track",
        {static_cast<double>(track.count), last.coordinate.latitude, last.coordinate.longitude,
         last.verticalAccuracy < 0 ? std::nullopt : std::optional<double>(last.altitude), Ms(last.timestamp)}));
  }
  else
  {
    lines.push_back(MakeLine("track", {0.0}));
  }
  for (MWMWatchWorkoutEvent * event in events)
  {
    if (event.type == MWMWatchWorkoutEventTypeLap)
    {
      lines.push_back(MakeLine("event", {static_cast<double>(event.type), event.byUser ? 1.0 : 0.0,
                                         static_cast<double>(event.lap.number), event.lap.meters, event.lap.seconds}));
    }
    else
    {
      lines.push_back(MakeLine("event", {static_cast<double>(event.type), event.byUser ? 1.0 : 0.0}));
    }
  }
  lines.push_back(MakeLine("passed", {Known(workout.passedMeters)}));
  return lines;
}

#ifdef DEBUG
UNIT_TEST(WatchBridge_FixturesReplayAsTheCore)
{
  if (IsRegenerating())
    return;
  for (auto const & name : FixtureNames())
  {
    @autoreleasepool
    {
      auto const expected = Parse(ReadFile(FixturePath(name, ".expected")));
      double const end = *Select(expected, "summary").front().m_values[3];
      TEST_EQUAL(Compare(CoreSubset(expected), BridgeValues(FixturePath(name, ".journal"), end)), "", (name));
    }
  }
}
#endif

NSArray<NSNumber *> * ToNumbers(std::vector<ms::LatLon> const & line)
{
  NSMutableArray<NSNumber *> * numbers = [NSMutableArray array];
  for (auto const & point : line)
  {
    [numbers addObject:@(point.m_lat)];
    [numbers addObject:@(point.m_lon)];
  }
  return numbers;
}

std::vector<ms::LatLon> ToLatLons(NSArray<NSNumber *> * numbers)
{
  std::vector<ms::LatLon> line;
  for (NSUInteger i = 0; i + 1 < numbers.count; i += 2)
    line.emplace_back(numbers[i].doubleValue, numbers[i + 1].doubleValue);
  return line;
}

std::vector<ms::LatLon> OutAndBack()
{
  double constexpr kLat = 46.62, kLon = 14.30;
  double const north = 1 / 111'320.0, east = 1 / (111'320.0 * std::cos(kLat * M_PI / 180));
  return {{kLat, kLon}, {kLat + 600 * north, kLon}, {kLat + 600 * north, kLon + 15 * east}, {kLat, kLon + 15 * east}};
}

void TestSameLine(std::vector<ms::LatLon> const & bridge, std::vector<ms::LatLon> const & core)
{
  TEST_EQUAL(bridge.size(), core.size(), ());
  for (size_t i = 0; i < std::min(bridge.size(), core.size()); ++i)
    TEST(bridge[i].EqualDxDy(core[i], 1e-12), (i, bridge[i], core[i]));
}

UNIT_TEST(WatchBridge_HandOverAndResumeAreTheCore)
{
  auto const line = OutAndBack();
  ms::LatLon const user(46.62 + 300 / 111'320.0, 14.30);
  CLLocationCoordinate2D const coordinate = CLLocationCoordinate2DMake(user.m_lat, user.m_lon);
  for (double const metersLeft : {-1.0, 900.0})
  {
    TestSameLine(ToLatLons([MWMWatchWorkout handOverLineOfLine:ToNumbers(line) metersLeft:metersLeft user:coordinate]),
                 wearable::phone_route::GetHandOverLine(line, metersLeft, user));
  }
  for (BOOL const byRoads : {NO, YES})
  {
    for (BOOL const waits : {NO, YES})
    {
      MWMWatchResumeCourse * course = [MWMWatchWorkout resumeCourseOfLine:ToNumbers(line)
                                                                  byRoads:byRoads
                                                            waitsForRoute:waits
                                                             passedMeters:250
                                                                     user:coordinate];
      auto const core = wearable::GetResumeCourse(line, byRoads, waits, 250, user);
      TEST_EQUAL(static_cast<bool>(course.byRoads), core.m_byRoads, (byRoads, waits));
      TEST_EQUAL(CLLocationCoordinate2DIsValid(course.start), core.m_start.has_value(), (byRoads, waits));
      if (core.m_start)
        TEST(ms::LatLon(course.start.latitude, course.start.longitude).EqualDxDy(*core.m_start, 1e-12), ());
      TEST_EQUAL(static_cast<bool>(course.hasApproach), core.m_hasApproach, (byRoads, waits));
      TestSameLine(ToLatLons(course.line), core.m_line);
    }
  }
}

// The bridge passes the positions and the builds to wearable::RouteRebuild and its answers back unchanged. Its clock is
// the watch's monotonic one, so the sequence is one that takes no time: a build, a failure in its pause, a retry, a new
// route.
UNIT_TEST(WatchBridge_RebuildIsTheCore)
{
  MWMWatchRouteRebuild * bridge = [[MWMWatchRouteRebuild alloc] init];
  wearable::RouteRebuild core;
  double const north = 20 / 111'320.0;
  int moved = 0;
  auto const position = [&](bool offRoute)
  {
    ++moved;
    ms::LatLon const point(46.62 + north * moved, 14.30);
    auto const action = [bridge actionAt:CLLocationCoordinate2DMake(point.m_lat, point.m_lon) offRoute:offRoute];
    TEST_EQUAL(static_cast<int>(action), static_cast<int>(core.OnPosition(0, point, offRoute)), (moved));
    TEST_EQUAL(static_cast<bool>(bridge.couldNotRebuild), core.CouldNotRebuild(), (moved));
  };
  position(false);
  position(true);
  position(true);
  [bridge didBuild:NO];
  core.OnBuilt(0, false);
  position(true);
  [bridge retry];
  core.Retry();
  position(true);
  [bridge didBuild:YES];
  core.OnBuilt(0, true);
  [bridge reset];
  core.Reset();
  position(true);
}
}  // namespace watch_bridge_tests
