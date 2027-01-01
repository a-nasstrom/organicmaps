#include "testing/testing.hpp"

#include "wearable/wearable_tests/compass_cases.hpp"
#include "wearable/wearable_tests/loop_cases.hpp"
#include "wearable/wearable_tests/other_ways_cases.hpp"
#include "wearable/wearable_tests/parity_fixtures.hpp"
#include "wearable/wearable_tests/route_draft_cases.hpp"
#include "wearable/wearable_tests/side_panel_cases.hpp"

#include "wearable/list_icons.hpp"
#include "wearable/phone_route.hpp"
#include "wearable/route_rebuild.hpp"
#include "wearable/wearable_framework.hpp"
#include "wearable/workout_route.hpp"

#include "platform/distance.hpp"

#import "MWMWatchMapIcon.h"
#import "MWMWatchMapLabels+Core.h"
#import "MWMWatchPosition.h"
#import "MWMWatchRouteDraft+Core.h"
#import "MWMWatchRouteEnds.h"
#import "MWMWatchRouter.h"
#import "MWMWatchSidePanel.h"
#import "WatchCanvas.hpp"

#import <objc/runtime.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The watchOS bridge's side of the parity harness. The watch app has no test target that runs without a simulator, so
// its Objective-C++ bridge (iphone/Watch/WatchCoreApi/MWMWatchRouter.mm) is built here for the Mac, where Foundation
// and CoreLocation are the same. Each fixture's journal is driven record by record through MWMWatchWorkout's calls as
// Navigator.swift makes them: init, the power plan before each position, addLocation: with a CLLocation,
// addHeartRate:, addPressure:, addTerrain:, setMotionStill:, setProgress:, setPaused:, markLap, tick, snapshotAt: (with
// its conversion of the date and its latch), takeEvents, end, a release for a kill and recoverFromJournal:. The bridge
// reads its own clocks (the monotonic clock_gettime_nsec_np and NSDate); this test sets both to the journal's time,
// from outside the bridge. What it tells is compared with what the core showed live. The guidance needs a map object
// (MWMWatchMap) to build a router, of which only the core is given here; the state's conversion
// (MWMWatchNavigationState) is compared on the guided fixtures, the router's own update: is not. The Swift code that
// reads all this is not covered.
//
// Mutations tried, each failing these tests (2026-12-21): the motion flag inverted in setMotionStill:; the latitude
// and the longitude swapped in addLocation:; tick not ticking; ascent and descent swapped in the snapshot; the
// OffRoute notice mapped to BackOnRoute in MWMWatchNavigationState.

@interface MWMWatchLoopRequest (Parity)
- (wearable::LoopRequest)coreRequest;
@end

@interface MWMWatchNavigationState (Parity)
- (instancetype)initWithState:(wearable::RouteFollower::State const &)state offRouteCount:(NSInteger)offRouteCount;
@end

// All a router takes of MWMWatchMap, which is not built here.
@interface CoreOfMap : NSObject
@property(nonatomic, readonly) wearable::WearableFramework & framework;
@end

@implementation CoreOfMap
{
  std::unique_ptr<wearable::WearableFramework> _core;
}

- (wearable::WearableFramework &)framework
{
  if (!_core)
    _core = std::make_unique<wearable::WearableFramework>(wearable::WearableFramework::Params());
  return *_core;
}
@end

namespace watch_bridge_tests
{
// The bridge's clocks while a test drives it: none, the real ones.
std::optional<uint64_t> g_monoNs;
std::optional<double> g_wallSeconds;
}  // namespace watch_bridge_tests

// The bridge's monotonic clock (MonoNow in MWMWatchRouter.mm), interposed in this binary only.
extern "C" uint64_t clock_gettime_nsec_np(clockid_t clock)
{
  if (watch_bridge_tests::g_monoNs && clock == CLOCK_MONOTONIC)
    return *watch_bridge_tests::g_monoNs;
  timespec time;
  clock_gettime(clock, &time);
  return static_cast<uint64_t>(time.tv_sec) * 1'000'000'000 + static_cast<uint64_t>(time.tv_nsec);
}

// NSDate's now (+date, and -timeIntervalSinceNow that CLLocation's age and snapshotAt: read).
@interface NSDate (ParityClock)
@end

@implementation NSDate (ParityClock)
+ (instancetype)parity_date
{
  if (watch_bridge_tests::g_wallSeconds)
    return [self dateWithTimeIntervalSince1970:*watch_bridge_tests::g_wallSeconds];
  return [self parity_date];
}

- (NSTimeInterval)parity_timeIntervalSinceNow
{
  if (watch_bridge_tests::g_wallSeconds)
    return self.timeIntervalSince1970 - *watch_bridge_tests::g_wallSeconds;
  return [self parity_timeIntervalSinceNow];
}
@end

namespace watch_bridge_tests
{
using namespace parity;
using wearable::activity_journal::Fix;

void SwizzleClocks()
{
  static bool done = false;
  if (done)
    return;
  done = true;
  method_exchangeImplementations(class_getClassMethod([NSDate class], @selector(date)),
                                 class_getClassMethod([NSDate class], @selector(parity_date)));
  method_exchangeImplementations(class_getInstanceMethod([NSDate class], @selector(timeIntervalSinceNow)),
                                 class_getInstanceMethod([NSDate class], @selector(parity_timeIntervalSinceNow)));
}

// The journal's time on the bridge's clocks.
void SetClock(double mono, int64_t wallMs)
{
  g_monoNs = static_cast<uint64_t>(std::llround(mono * 1e9));
  g_wallSeconds = wallMs / 1000.0;
}

void ResetClock()
{
  g_monoNs.reset();
  g_wallSeconds.reset();
}

std::optional<double> Known(NSNumber * number)
{
  return number ? std::optional<double>(number.doubleValue) : std::nullopt;
}

double Ms(NSDate * date)
{
  return std::round(date.timeIntervalSince1970 * 1000);
}

Line MakeLine(std::string const & key, std::vector<std::optional<double>> values, std::string const & text = {})
{
  Line line;
  line.m_key = key;
  line.m_values = std::move(values);
  line.m_text = text;
  return line;
}

// What the watchOS bridge does not tell: the header's way of travel, auto-pause and distance filter; a snapshot's
// heart rate and laps' count; an event's time; the summary's times and meters (its snapshot tells them); the pauses
// (Health's session keeps its own); a sample's wall time.
Untold const kUntold = {
    {"pause"},
    {{"header", {1, 2, 6}}, {"snapshot", {11, 12}}, {"event", {1}}, {"summary", {2, 3, 4}}, {"sample", {4}}}};

class WatchTarget : public Target
{
public:
  WatchTarget() { SwizzleClocks(); }
  ~WatchTarget() override
  {
    m_workout = nil;
    ResetClock();
  }

  void Start(wearable::activity_journal::Header const & header, std::string const & path, double mono,
             int64_t wallMs) override
  {
    m_wallStart = header.m_wallStartMs;
    Clock(mono);
    m_plan = {header.m_distanceFilterMeters, false};
    m_workout = [[MWMWatchWorkout alloc]
                initWithKind:static_cast<MWMWatchWorkoutKind>(header.m_kind)
                        type:header.m_vehicle == routing::VehicleType::Bicycle ? MWMWatchRouteTypeBicycle
                                                                               : MWMWatchRouteTypePedestrian
                   autoPause:header.m_autoPause
                      isFree:header.m_isFree
                   lapMeters:header.m_lapUnitMeters
        distanceFilterMeters:header.m_distanceFilterMeters
                     routeId:@(header.m_routeId.c_str())
                 journalPath:@(path.c_str())];
  }
  void Kill() override
  {
    @autoreleasepool
    {
      m_workout = nil;
    }
  }
  void Recover(std::string const & path, double mono, int64_t wallMs) override
  {
    SetClock(mono, wallMs);
    @autoreleasepool
    {
      m_workout = [MWMWatchWorkout recoverFromJournal:@(path.c_str())];
    }
    TEST(m_workout, (path));
  }
  void Fix(double mono, wearable::activity_journal::Fix const & fix) override
  {
    Clock(mono);
    @autoreleasepool
    {
      // Navigator.addToCore: the plan with each position.
      [m_workout setDistanceFilter:m_plan.m_distanceFilterMeters resting:m_plan.m_isResting];
      CLLocation * location =
          [[CLLocation alloc] initWithCoordinate:CLLocationCoordinate2DMake(fix.m_lat, fix.m_lon)
                                        altitude:fix.m_altitude.value_or(0)
                              horizontalAccuracy:fix.m_horizontalAccuracy.value_or(-1)
                                verticalAccuracy:fix.m_altitude ? fix.m_verticalAccuracy.value_or(-1) : -1
                                          course:fix.m_course.value_or(-1)
                                  courseAccuracy:-1
                                           speed:fix.m_speed.value_or(-1)
                                   speedAccuracy:fix.m_speedAccuracy.value_or(-1)
                                       timestamp:[NSDate date]];
      [m_workout addLocation:location
                 demAltitude:fix.m_demAltitude.value_or(std::numeric_limits<double>::quiet_NaN())
                   isEarlier:NO];
    }
  }
  void HeartRate(double mono, double bpm) override
  {
    Clock(mono);
    [m_workout addHeartRate:bpm];
  }
  void Pressure(double mono, double pascals) override
  {
    Clock(mono);
    [m_workout addPressure:pascals];
  }
  void Terrain(double mono, double lat, double lon, double meters) override
  {
    Clock(mono);
    [m_workout addTerrain:meters latitude:lat longitude:lon];
  }
  void Plan(double mono, wearable::activity_journal::Plan const & plan) override
  {
    Clock(mono);
    m_plan = plan;
    [m_workout setDistanceFilter:plan.m_distanceFilterMeters resting:plan.m_isResting];
  }
  void Motion(double mono, std::optional<bool> isStill) override
  {
    Clock(mono);
    [m_workout setMotionStill:isStill ? @(*isStill) : nil];
  }
  void Progress(double mono, double passedMeters) override
  {
    Clock(mono);
    [m_workout setProgress:passedMeters];
  }
  void SetPaused(double mono, bool paused) override
  {
    Clock(mono);
    [m_workout setPaused:paused];
  }
  void Lap(double mono) override
  {
    Clock(mono);
    @autoreleasepool
    {
      [m_workout markLap];
    }
  }
  void Mark(double mono, double lat, double lon) override
  {
    Clock(mono);
    @autoreleasepool
    {
      [m_workout dropMarkAt:CLLocationCoordinate2DMake(lat, lon) isNew:nil];
    }
  }
  void End(double mono, int64_t wallMs) override
  {
    SetClock(mono, wallMs);
    [m_workout end];
  }
  void Tick(double mono, int64_t wallMs) override
  {
    SetClock(mono, wallMs);
    [m_workout tick];
  }
  Line Snapshot(double seconds, double mono) override
  {
    Clock(mono);
    @autoreleasepool
    {
      MWMWatchWorkoutSnapshot * s = [m_workout snapshotAt:[NSDate date]];
      return MakeLine("snapshot", {seconds, static_cast<double>(s.state), s.movingSeconds, s.shownMovingSeconds,
                                   s.totalSeconds, s.meters, Known(s.currentSpeed), Known(s.averageSpeed),
                                   Known(s.altitude), Known(s.ascent), Known(s.descent), std::nullopt, std::nullopt,
                                   s.positionLost ? 1.0 : 0.0, s.isMoving ? 1.0 : 0.0});
    }
  }
  wearable::RestRatio::Outing Outing(double mono) override
  {
    Clock(mono);
    @autoreleasepool
    {
      MWMWatchOuting * o = m_workout.outing;
      return {o.outingId, o.movingSeconds, o.restSeconds, o.doneMeters};
    }
  }
  Lines TakeEvents() override
  {
    Lines lines;
    @autoreleasepool
    {
      for (MWMWatchWorkoutEvent * event in [m_workout takeEvents])
      {
        if (event.settledSince)
          m_settled.emplace_back(Ms(event.settledSince), Ms(event.date));
        MWMWatchLap * lap = event.lap;
        lines.push_back(MakeLine(
            "event", {static_cast<double>(event.type), std::nullopt, event.byUser ? 1.0 : 0.0,
                      lap ? static_cast<double>(lap.number) : 0.0, lap ? lap.meters : 0.0, lap ? lap.seconds : 0.0}));
      }
    }
    return lines;
  }
  Lines Final() override
  {
    Lines lines;
    @autoreleasepool
    {
      MWMWatchWorkout * w = m_workout;
      lines.push_back(MakeLine("header", {static_cast<double>(w.kind), std::nullopt, std::nullopt, w.isFree ? 1.0 : 0.0,
                                          w.waitsForRoute ? 1.0 : 0.0, w.lapMeters, std::nullopt}));
      lines.push_back(MakeLine("route_id", {}, w.routeId.length > 0 ? w.routeId.UTF8String : "-"));
      // Its moving and total times come with the snapshot; the summary's paused time is what is left of the total.
      MWMWatchWorkoutSnapshot * s = [w snapshotAt:[NSDate date]];
      TEST_ALMOST_EQUAL_ABS(w.pausedSeconds, s.totalSeconds - s.movingSeconds, 1e-6, ());
      lines.push_back(
          MakeLine("summary", {Ms(w.startDate), Ms(w.endDate), std::nullopt, std::nullopt, std::nullopt,
                               Known(w.ascent), Known(w.descent), Known(w.averageHeartRate), Known(w.maxHeartRate)}));
      for (MWMWatchLap * lap in w.handLaps)
        lines.push_back(MakeLine("hand_lap", {lap.meters, lap.seconds}));
      NSArray<MWMWatchWorkoutSample *> * samples = w.samples;
      TEST_EQUAL(samples.count, static_cast<NSUInteger>(w.sampleCount), ());
      for (MWMWatchWorkoutSample * sample in samples)
      {
        lines.push_back(MakeLine(
            "sample", {sample.time, sample.distance, Known(sample.altitude), Known(sample.heartRate), std::nullopt}));
      }
      NSArray<CLLocation *> * track = [w trackFrom:0];
      TEST_EQUAL(track.count, static_cast<NSUInteger>(w.trackCount), ());
      // The first point and those after a way not counted (Navigator's stretches of the summary's track).
      NSSet<NSNumber *> * starts = [NSSet setWithArray:w.stretchStarts];
      for (NSUInteger i = 0; i < track.count; ++i)
      {
        CLLocation * point = track[i];
        lines.push_back(MakeLine("track", {
          point.coordinate.latitude, point.coordinate.longitude,
              point.verticalAccuracy < 0 ? std::nullopt : std::optional<double>(point.altitude), Ms(point.timestamp),
              [starts containsObject:@(i)] ? 1.0 : 0.0
        }));
      }
      lines.push_back(MakeLine("passed", {Known(w.passedMeters)}));
      // The energy as WorkoutSummary.swift estimates it from the samples (estimatedEnergyKcal).
      NSMutableArray<NSNumber *> *times = [NSMutableArray array], *distances = [NSMutableArray array],
                                 *altitudes = [NSMutableArray array], *heartRates = [NSMutableArray array];
      for (MWMWatchWorkoutSample * sample in samples)
      {
        [times addObject:@(sample.time)];
        [distances addObject:@(sample.distance)];
        [altitudes addObject:sample.altitude ?: @(NAN)];
        [heartRates addObject:sample.heartRate ?: @0];
      }
      NSNumber * energy = [MWMWatchEnergy
          activeKcalForType:w.kind == MWMWatchWorkoutKindRide ? MWMWatchRouteTypeBicycle : MWMWatchRouteTypePedestrian
                   weightKg:kEnergyWeightKg
                   ageYears:0
                        sex:MWMWatchSexUnknown
                      times:times
                  distances:distances
                  altitudes:altitudes
                 heartRates:heartRates];
      lines.push_back(MakeLine("energy", {Known(energy)}));
      if (w.marks.count == 0)
        return lines;
      for (MWMWatchMark * mark in w.marks)
      {
        lines.push_back(MakeLine("mark", {static_cast<double>(mark.number), mark.coordinate.latitude,
                                          mark.coordinate.longitude, Ms(mark.date)}));
      }
      auto const back = WayBackLines(static_cast<int>(w.marks.count),
                                     [&](wearable::BackSetting setting)
      {
        std::vector<wearable::BackChoice> choices;
        for (MWMWatchBackChoice * choice in [w backChoicesFor:static_cast<MWMWatchBackSetting>(setting)])
          choices.push_back({static_cast<int>(choice.mark), static_cast<wearable::BackMode>(choice.mode)});
        return choices;
      }, [&](wearable::BackChoice const & choice) -> std::optional<wearable::WayBack>
      {
        MWMWatchWayBack * way =
            [w wayBackFor:[[MWMWatchBackChoice alloc] initWithMark:choice.m_mark
                                                              mode:static_cast<MWMWatchBackMode>(choice.m_mode)]];
        if (!way)
          return {};
        wearable::WayBack result;
        result.m_target = ms::LatLon(way.target.latitude, way.target.longitude);
        for (NSUInteger i = 0; i + 1 < way.line.count; i += 2)
          result.m_line.emplace_back(way.line[i].doubleValue, way.line[i + 1].doubleValue);
        for (NSNumber * at in way.breaks)
          result.m_breaks.push_back(at.unsignedIntegerValue);
        return result;
      });
      lines.insert(lines.end(), back.begin(), back.end());
    }
    return lines;
  }

  MWMWatchWorkout * GetWorkout() const { return m_workout; }

  // The pauses settled at their resume (settledSince, date), wall ms, as Navigator adds them to Health.
  std::vector<std::pair<double, double>> m_settled;

private:
  // The journal's wall time goes with its monotonic time.
  void Clock(double mono) { SetClock(mono, m_wallStart + std::llround((mono - kMonoStart) * 1000)); }

  MWMWatchWorkout * m_workout = nil;
  wearable::activity_journal::Plan m_plan;
  int64_t m_wallStart = 0;
};

UNIT_TEST(WatchBridge_FixturesDrivenAsTheCore)
{
  if (RegenerationFolder())
    return;
  for (auto const & name : FixtureNames())
  {
    auto const expected = Parse(ReadFile(FixturePath(name, ".expected")));
    auto const contents = wearable::activity_journal::Read(FixturePath(name, ".journal"));
    TEST(contents, (name));
    auto const path = TempPath(name + ".journal");
    // The guidance's states as the bridge gives them to Swift, fed with the outing the bridge's workout tells.
    Lines nav;
    auto walk = GuidedWalk::Make(name, [&](double seconds, wearable::RouteFollower::State const & state)
    {
      @autoreleasepool
      {
        MWMWatchNavigationState * s = [[MWMWatchNavigationState alloc] initWithState:state offRouteCount:0];
        auto const b = [](BOOL value) { return std::optional<double>(value ? 1.0 : 0.0); };
        nav.push_back(MakeLine("nav", {seconds,
                                       static_cast<double>(s.notice),
                                       b(s.onRoute),
                                       b(s.finished),
                                       b(s.stopReached),
                                       b(s.wrongWay),
                                       b(s.snapped),
                                       b(s.offRoute),
                                       b(s.onApproach),
                                       b(s.routeStarted),
                                       b(s.rebuilds),
                                       b(s.brief),
                                       b(s.turnPanelDue),
                                       s.distanceToTurnMeters,
                                       s.leftMeters,
                                       s.leftSeconds,
                                       s.distanceToEndMeters,
                                       s.completion,
                                       s.rejoinDistanceMeters,
                                       s.rejoinCourse}));
        nav.push_back(MakeLine("arrival", {seconds, s.arrivalSeconds}));
      }
    });
    {
      WatchTarget target;
      auto const onFix = [&](double seconds, Fix const & fix)
      {
        if (walk)
          walk->OnFix(seconds, fix, target.Outing(kMonoStart + seconds));
      };
      TEST_EQUAL(Compare(SessionLines(expected), Drive(target, *contents, path, KillSeconds(expected), onFix), kUntold),
                 "", (name));
    }
    std::filesystem::remove(path);
    if (!walk)
      continue;
    TEST_EQUAL(Compare(Select(expected, "nav"), Select(nav, "nav")), "", (name));
    TEST_EQUAL(Compare(Select(expected, "arrival"), Select(nav, "arrival")), "", (name));
  }
}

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

// The bands of the trails: one paleness where they cross too, nothing changed beside them, only inside the tile.
UNIT_TEST(WatchBridge_LineLayer)
{
  uint32_t constexpr kSize = 64;
  auto const line = [](m2::PointF const & from, m2::PointF const & to)
  {
    cpu_render::LineStyle style;
    style.m_color = 0xFFFF0000;
    style.m_width = 8;
    return cpu_render::LinePrimitive{{from, to}, style};
  };
  cpu_render::LineLayerPrimitive layer;
  layer.m_opacity = 0.6f;
  layer.m_lines = {line({-20, 20}, {40, 20}), line({20, -20}, {20, 40})};
  // Sticks out of the tile, as nothing does from the core: must not be written there.
  layer.m_rect = {-24, -24, 44, 44};
  cpu_render::DisplayList list;
  list.m_tileSizePx = kSize;
  list.m_backgroundColor = 0xFF204060;
  list.m_geometry.push_back(layer);

  CGImageRef const image = watch::CreateTileImage(list);
  CFDataRef const data = CGDataProviderCopyData(CGImageGetDataProvider(image));
  size_t const rowBytes = CGImageGetBytesPerRow(image);
  auto const pixel = [&](size_t x, size_t y)
  {
    uint8_t const * p = CFDataGetBytePtr(data) + y * rowBytes + x * 4;
    return p[2] << 16 | p[1] << 8 | p[0];
  };
  // 0.6 of the red over the background.
  TEST_EQUAL(pixel(5, 20), 0xA61A26, ());
  TEST_EQUAL(pixel(20, 5), pixel(5, 20), ());
  TEST_EQUAL(pixel(20, 20), pixel(5, 20), ("Not darker where they cross"));
  TEST_EQUAL(pixel(5, 5), 0x204060, ());
  TEST_EQUAL(pixel(60, 60), 0x204060, ());
  CFRelease(data);
  CGImageRelease(image);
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
    for (BOOL const isOnApproach : {NO, YES})
    {
      MWMWatchResumeCourse * course = [MWMWatchWorkout resumeCourseOfLine:ToNumbers(line)
                                                                  byRoads:byRoads
                                                             isOnApproach:isOnApproach
                                                             passedMeters:250
                                                                     user:coordinate];
      auto const core = wearable::GetResumeCourse(line, byRoads, isOnApproach, 250, user);
      TEST_EQUAL(static_cast<bool>(course.byRoads), core.m_byRoads, (byRoads, isOnApproach));
      TEST_EQUAL(CLLocationCoordinate2DIsValid(course.start), core.m_start.has_value(), (byRoads, isOnApproach));
      if (core.m_start)
        TEST(ms::LatLon(course.start.latitude, course.start.longitude).EqualDxDy(*core.m_start, 1e-12), ());
      TEST_EQUAL(static_cast<bool>(course.hasApproach), core.m_hasApproach, (byRoads, isOnApproach));
      TestSameLine(ToLatLons(course.line), core.m_line);
    }
  }
}

// Past a stop 50 m aside and on: the question comes once, mutes what leads back, and goes as told.
UNIT_TEST(WatchBridge_MissedStop)
{
  MWMWatchMissedStop * missed = [[MWMWatchMissedStop alloc] init];
  ms::LatLon const start(46.62, 14.30);
  double const north = 1 / 111'320.0;
  CLLocation * stop = [[CLLocation alloc] initWithLatitude:start.m_lat + 200 * north
                                                 longitude:start.m_lon + 60 * north];
  auto const pass = [&]
  {
    size_t asked = 0;
    for (int meters = 0; meters <= 500; meters += 10)
    {
      wearable::RouteFollower::State state;
      state.m_metersToStop = std::abs(200.0 - meters) + 50;
      state.m_offRoute = state.m_rebuilds = meters > 230;
      CLLocation * location =
          [[CLLocation alloc] initWithCoordinate:CLLocationCoordinate2DMake(start.m_lat + meters * north, start.m_lon)
                                        altitude:0
                              horizontalAccuracy:5
                                verticalAccuracy:-1
                                       timestamp:[NSDate date]];
      MWMWatchNavigationState * watchState = [[MWMWatchNavigationState alloc] initWithState:state offRouteCount:0];
      TEST_ALMOST_EQUAL_ABS(watchState.metersToStop.doubleValue, *state.m_metersToStop, 1e-9, ());
      asked += [missed onLocation:location stop:stop state:watchState] ? 1 : 0;
    }
    return asked;
  };
  TEST(!missed.isAsked && ![missed mutes:MWMWatchTurnNoticeOffRoute], ());
  TEST_EQUAL(pass(), 1, ());
  TEST(missed.isAsked && [missed mutes:MWMWatchTurnNoticeOffRoute] && ![missed mutes:MWMWatchTurnNoticeTurn], ());
  [missed close];
  TEST(!missed.isAsked && [missed mutes:MWMWatchTurnNoticeBackOnRoute], ());
  [missed reset];
  TEST_EQUAL(pass(), 1, ());
}

// The bridge passes the positions and the builds to wearable::RouteRebuild and its answers back unchanged, on its own
// clock set to the steps' times: a build, failures and their pauses, a retry, a new route.
UNIT_TEST(WatchBridge_RebuildIsTheCore)
{
  SwizzleClocks();
  MWMWatchRouteRebuild * bridge = [[MWMWatchRouteRebuild alloc] init];
  wearable::RouteRebuild core;
  double const north = 20 / 111'320.0;
  int moved = 0;
  auto const position = [&](double seconds, bool offRoute, bool hasMap = true)
  {
    ++moved;
    ms::LatLon const point(46.62 + north * moved, 14.30);
    SetClock(kMonoStart + seconds, 0);
    auto const action = [bridge actionAt:CLLocationCoordinate2DMake(point.m_lat, point.m_lon)
                                offRoute:offRoute
                                  hasMap:hasMap];
    TEST_EQUAL(static_cast<int>(action),
               static_cast<int>(core.OnPosition(kMonoStart + seconds, point, offRoute, hasMap)), (seconds));
    TEST_EQUAL(static_cast<bool>(bridge.couldNotRebuild), core.CouldNotRebuild(), (seconds));
    TEST_EQUAL(static_cast<bool>(bridge.noMap), core.GetReason() == wearable::RouteRebuild::Reason::NoMap, (seconds));
  };
  auto const built = [&](double seconds, bool success)
  {
    SetClock(kMonoStart + seconds, 0);
    [bridge didBuild:success];
    core.OnBuilt(kMonoStart + seconds, success);
  };
  for (int i = 0; i < 6; ++i)
  {
    double const t = 100 + 200.0 * i;
    position(t, true);
    position(t + 1, true);
    built(t + 20, false);
    position(t + 25, true);
    position(t + 150, true);
  }
  position(1400, false);
  [bridge retry];
  core.Retry();
  position(1402, true);
  built(1410, true);
  [bridge reset];
  core.Reset();
  position(1412, true);
  // Out of the maps (run G1): told at once as no map; on a map again, a build at once.
  built(1420, false);
  position(1500, true, false);
  position(1630, true, false);
  [bridge retry];
  core.Retry();
  position(1632, true, false);
  built(1633, false);
  position(1634, true, false);
  position(1700, true, true);
  ResetClock();
}
// Review 7 P2: a pause provisional until a bus ends it is settled at its resume; the bridge tells its dates as the core
// dates the summary's pause, for Navigator to add the pair to Health.
UNIT_TEST(WatchBridge_SettledPauseIsTheCore)
{
  WatchTarget target;
  wearable::activity_journal::Header header;
  header.m_autoPause = true;
  header.m_isFree = true;
  header.m_distanceFilterMeters = 5;
  header.m_wallStartMs = 1'766'000'000'000;
  target.Start(header, "", kMonoStart, header.m_wallStartMs);
  target.Motion(kMonoStart, false);
  auto const fix = [](double east)
  {
    wearable::activity_journal::Fix f;
    f.m_lat = 46.62;
    f.m_lon = 14.30 + east / (111'320.0 * std::cos(46.62 * M_PI / 180));
    f.m_horizontalAccuracy = 5;
    f.m_speed = 1.4;
    f.m_speedAccuracy = 0.3;
    return f;
  };
  for (int t = 0; t <= 360; ++t)
  {
    double const mono = kMonoStart + t;
    if (t <= 60)
      target.Fix(mono, fix(1.4 * t));
    else if (t == 360)
      target.Fix(mono, fix(84 + 1500));
    target.Tick(mono, header.m_wallStartMs + t * 1000);
    target.TakeEvents();
  }
  TEST_EQUAL(target.m_settled.size(), 1, ());
  TEST_EQUAL(target.m_settled[0].first, header.m_wallStartMs + 60'000.0, ());
  TEST_EQUAL(target.m_settled[0].second, header.m_wallStartMs + 360'000.0, ());
}

// The same spot is the same mark, none once ended; the state of a break reaches Swift.
UNIT_TEST(WatchBridge_MarksAndBreaksAreTheCore)
{
  SwizzleClocks();
  SetClock(kMonoStart, 1'766'000'000'000);
  MWMWatchWorkout * workout = [[MWMWatchWorkout alloc] initWithKind:MWMWatchWorkoutKindWalk
                                                               type:MWMWatchRouteTypePedestrian
                                                          autoPause:YES
                                                             isFree:YES
                                                          lapMeters:0
                                               distanceFilterMeters:5
                                                            routeId:@""
                                                        journalPath:@""];
  SetClock(kMonoStart + 10, 1'766'000'010'000);
  BOOL isNew = NO;
  MWMWatchMark * mark = [workout dropMarkAt:CLLocationCoordinate2DMake(46.62, 14.30) isNew:&isNew];
  TEST_EQUAL(mark.number, 1, ());
  TEST(isNew, ());
  TEST_EQUAL(Ms(mark.date), 1'766'000'010'000.0, ());
  // 11 m to the north.
  mark = [workout dropMarkAt:CLLocationCoordinate2DMake(46.6201, 14.30) isNew:&isNew];
  TEST_EQUAL(mark.number, 1, ());
  TEST(!isNew, ());
  TEST_EQUAL(workout.marks.count, 1, ());
  // Told for its time once the screen has room for it.
  TEST_EQUAL(workout.markToTell.intValue, 1, ());
  TEST(!workout.waitingMark, ());
  TEST(![workout onNotice:MWMWatchNoticeOffRoute], ());
  TEST_EQUAL([workout onNotice:MWMWatchNoticeMark].doubleValue, wearable::WorkoutSession::kMarkToldSeconds, ());
  SetClock(kMonoStart + 20, 1'766'000'020'000);
  TEST(![workout onNotice:MWMWatchNoticeMark] && !workout.markToTell, ());
  TEST_EQUAL([workout backChoicesFor:MWMWatchBackSettingAsk].count, 0, ("No position yet"));
  TEST(![workout wayBackFor:[[MWMWatchBackChoice alloc] initWithMark:0 mode:MWMWatchBackModeTrack]], ());
  // None known: it waits, and is no mark once ended without any.
  mark = [workout dropMarkAt:kCLLocationCoordinate2DInvalid isNew:&isNew];
  TEST(isNew && mark.isWaiting, ());
  TEST_EQUAL(mark.number, 2, ());
  TEST_EQUAL(workout.waitingMark.intValue, 2, ());
  TEST_EQUAL(workout.marks.count, 1, ());
  [workout end];
  TEST_EQUAL(workout.marks.count, 1, ());
  TEST(![workout dropMarkAt:CLLocationCoordinate2DMake(46.63, 14.30) isNew:&isNew], ());
  TEST(!isNew, ());

  wearable::RouteFollower::State state;
  for (bool const inBreak : {false, true})
  {
    state.m_isInBreak = inBreak;
    // As wearable::Guidance tells it.
    state.m_offRoute = true;
    state.m_isOffRouteShown = !inBreak;
    state.m_metersToRouteShown = inBreak ? std::optional<double>() : 60;
    MWMWatchNavigationState * watchState = [[MWMWatchNavigationState alloc] initWithState:state offRouteCount:0];
    TEST_EQUAL(static_cast<bool>(watchState.inBreak), inBreak, ());
    TEST_EQUAL(static_cast<bool>(watchState.offRoute), !inBreak, ());
    TEST_EQUAL(watchState.metersToRoute.doubleValue, inBreak ? 0 : 60, ());
    TEST(!watchState.metersToStop, ());
  }
  ResetClock();
}

// The barometer's pressure asks for the terrain under the user, as Navigator.addToCore reads it before each position.
UNIT_TEST(WatchBridge_WantsTerrainIsTheCore)
{
  SwizzleClocks();
  SetClock(kMonoStart, 1'766'000'000'000);
  MWMWatchWorkout * workout = [[MWMWatchWorkout alloc] initWithKind:MWMWatchWorkoutKindWalk
                                                               type:MWMWatchRouteTypePedestrian
                                                          autoPause:YES
                                                             isFree:YES
                                                          lapMeters:0
                                               distanceFilterMeters:5
                                                            routeId:@""
                                                        journalPath:@""];
  TEST(!workout.wantsTerrain, ());
  SetClock(kMonoStart + 1, 1'766'000'001'000);
  [workout addPressure:95'000];
  TEST(workout.wantsTerrain, ());
  SetClock(kMonoStart + 2 + wearable::Barometer::kStaleSeconds, 1'766'000'000'000);
  TEST(!workout.wantsTerrain, ("The barometer stopped"));
}

// The side panel and the notices as Swift asks for them, for the inputs of the fixture.
MWMWatchSidePanelInput * ToInput(wearable::screen::SidePanelInput const & core)
{
  auto const number = [](std::optional<double> const & value) -> NSNumber * { return value ? @(*value) : nil; };
  MWMWatchSidePanelInput * input = [[MWMWatchSidePanelInput alloc] init];
  input.isRound = core.m_isRoundScreen;
  input.heartRate = number(core.m_heartRate);
  input.maxHeartRate = number(core.m_maxHeartRate);
  input.metersDone = number(core.m_metersDone);
  input.ascent = number(core.m_ascent);
  input.averageSpeed = number(core.m_averageSpeed);
  input.isPositionLost = core.m_isPositionLost;
  input.isPauseProvisional = core.m_isPauseProvisional;
  input.isWaitingToResume = core.m_isWaitingToResume;
  input.isPausedByUser = core.m_isPausedByUser;
  input.isAutoPaused = core.m_isAutoPaused;
  input.isRecording = core.m_isRecording;
  if (core.m_route)
  {
    MWMWatchFollowedRoute * route = [[MWMWatchFollowedRoute alloc] init];
    route.metersToTurn = number(core.m_route->m_metersToTurn);
    route.isTurnFinish = core.m_route->m_isTurnFinish;
    route.isTurnDue = core.m_route->m_isTurnDue;
    route.isOffRoute = core.m_route->m_isOffRoute;
    route.metersToRoute = number(core.m_route->m_metersToRoute);
    route.isWrongWay = core.m_route->m_isWrongWay;
    route.isOnApproach = core.m_route->m_isOnApproach;
    route.metersLeft = number(core.m_route->m_metersLeft);
    route.ascentLeft = number(core.m_route->m_ascentLeft);
    route.arrivalSeconds = number(core.m_route->m_arrivalSeconds);
    route.completion = number(core.m_route->m_completion);
    input.route = route;
  }
  return input;
}

Line AskSidePanel(Line const & in)
{
  using namespace side_panel_cases;
  if (in.m_key == "panel_in")
  {
    MWMWatchSidePanel * panel = [[MWMWatchSidePanel alloc] initWithInput:ToInput(ToPanelInput(in))];
    MWMWatchPanelTurn * turn = panel.turn;
    auto const line = [panel](NSUInteger i) { return i < panel.lines.count ? panel.lines[i] : nil; };
    auto const metric = [&line](NSUInteger i)
    { return line(i) ? std::optional<double>(line(i).metric) : std::nullopt; };
    return MakeLine(
        "panel",
        {static_cast<double>(panel.state), Known(panel.heartRate), Known(panel.heartZone),
         panel.isPositionLostTold ? 1.0 : 0.0, turn ? std::optional<double>(turn.meters) : std::nullopt,
         turn.isEmphasised ? 1.0 : 0.0, turn.isDistanceShown ? 1.0 : 0.0, static_cast<double>(panel.mainField.metric),
         Known(panel.mainField.value), metric(0), Known(line(0).value), metric(1), Known(line(1).value),
         panel.isToStart ? 1.0 : 0.0, Known(panel.progress), panel.share, Known(panel.metersToRoute)});
  }
  if (in.m_key == "minimal_in")
  {
    auto const core = ToMinimalInput(in);
    MWMWatchMinimalPanel * panel = [[MWMWatchMinimalPanel alloc] initWithInput:ToInput(core.m_panel)
                                                                     rerouting:core.m_isRerouting];
    MWMWatchPanelTurn * turn = panel.turn;
    return MakeLine("minimal", {static_cast<double>(panel.state), static_cast<double>(panel.mainField.metric),
                                Known(panel.mainField.value), turn ? std::optional<double>(turn.meters) : std::nullopt,
                                turn.isDistanceShown ? 1.0 : 0.0, Known(panel.progress), panel.share,
                                panel.isSignAlone ? 1.0 : 0.0, Known(panel.metersToRoute)});
  }
  if (in.m_key == "map_in")
  {
    auto const state = ToMapState(in);
    return MakeLine("map",
                    {static_cast<double>([MWMWatchSidePanel showInPhase:static_cast<MWMWatchOutingPhase>(state.m_phase)
                                                         startingAtOnce:state.m_isStartingAtOnce
                                                              recording:state.m_isRecording
                                                           phoneGuiding:state.m_isPhoneGuiding
                                                                hasCard:state.m_hasCard])});
  }
  auto const input = ToNoticeInput(in);
  NSMutableArray<NSNumber *> * waiting = [NSMutableArray array];
  for (auto const notice : input.m_waiting)
    [waiting addObject:@(static_cast<NSInteger>(notice))];
  MWMWatchPanelTurn * turn = input.m_turn ? [[MWMWatchPanelTurn alloc] initWithMeters:input.m_turn->m_meters
                                                                           emphasised:input.m_turn->m_isEmphasised
                                                                        distanceShown:YES]
                                          : nil;
  return MakeLine("notice", {static_cast<double>([MWMWatchSidePanel noticeOfWaiting:waiting
                                                                               turn:turn
                                                                          stopAsked:input.m_isStopAsked])});
}

// Mutations tried, each failing it (2026-12-23): the turn never due, the climb left from the arrival, the turn of a
// notice never emphasised, the laps from the pause.
UNIT_TEST(WatchBridge_SidePanelIsTheCore)
{
  if (!RegenerationFolder())
    side_panel_cases::TestFixture("watchOS", &AskSidePanel);
  TEST_EQUAL(std::string([MWMWatchSidePanel speedText:15 / 3.6].UTF8String),
             wearable::screen::GetSpeedText(15 / 3.6, measurement_utils::GetMeasurementUnits()), ());
  // Four digits have no room for a separator in the panel.
  TEST_EQUAL(std::string([MWMWatchSidePanel climbText:1234.4].UTF8String), platform::Distance::FormatAltitude(1234.4),
             ());
  TEST([[MWMWatchSidePanel climbText:1234.4] hasPrefix:@"1234"], ([MWMWatchSidePanel climbText:1234.4].UTF8String));
  NSDate * arrival = [NSDate dateWithTimeIntervalSince1970:1'798'000'000];
  auto const offset = static_cast<int32_t>([NSTimeZone.localTimeZone secondsFromGMTForDate:arrival]);
  for (bool const is24Hours : {false, true})
    TEST_EQUAL(std::string([MWMWatchSidePanel arrivalText:arrival is24Hours:is24Hours].UTF8String),
               wearable::screen::GetArrivalText(1'798'000'000, offset, is24Hours), ());
}

UNIT_TEST(WatchBridge_MinimalPanelColor)
{
  auto const & look = wearable::GetLook(wearable::View::NeonBlue);
  TEST_EQUAL([MWMWatchMinimalPanel colorOfState:MWMWatchMinimalStateOffRoute inView:MWMWatchViewNeonBlue],
             look.m_danger, ());
  TEST_EQUAL([MWMWatchMinimalPanel colorOfState:MWMWatchMinimalStateUsual inView:MWMWatchViewNeonBlue], 0, ());
}

UNIT_TEST(WatchBridge_MapIcons)
{
  using namespace wearable;
  auto * water = [MWMWatchMapIcon iconOfAhead:MWMWatchAheadKindWater];
  TEST(water, ());
  TEST_EQUAL(CGImageGetWidth(water.glyph), 64, ());
  TEST_EQUAL(CGImageGetHeight(water.glyph), 64, ());
  TEST(![MWMWatchMapIcon iconOfAhead:MWMWatchAheadKindFinish], ());
  TEST([MWMWatchMapIcon iconOfCategory:@"category_eat"], ());
  TEST(![MWMWatchMapIcon iconOfCategory:@"category_unknown"], ());
  auto const colors = [water colorsInView:MWMWatchViewNeonBlue];
  auto const expected = GetIconColors(View::NeonBlue, IconGroup::Water);
  TEST_EQUAL(colors.surface, expected.m_surface, ());
  TEST_EQUAL(colors.rim, expected.m_rim, ());
  TEST_EQUAL(colors.glyph, expected.m_glyph, ());
  TEST_EQUAL(colors.rimWidth, GetIconRimWidth(View::NeonBlue), ());
}

UNIT_TEST(WatchBridge_OutingMenuIsTheCore)
{
  for (int flags = 0; flags < 16; ++flags)
  {
    bool const isPhoneGuiding = flags & 1, hasPosition = flags & 2, hasDirection = flags & 4, canSkipStop = flags & 8;
    std::vector<wearable::screen::MenuEntry> entries;
    for (NSNumber * entry in [MWMWatchLists outingMenuWhenPhoneGuiding:isPhoneGuiding
                                                           hasPosition:hasPosition
                                                          hasDirection:hasDirection
                                                           canSkipStop:canSkipStop])
      entries.push_back(static_cast<wearable::screen::MenuEntry>(entry.intValue));
    TEST_EQUAL(entries,
               wearable::screen::GetOutingMenu({.m_isPhoneGuiding = isPhoneGuiding,
                                                .m_hasPosition = hasPosition,
                                                .m_hasDirection = hasDirection,
                                                .m_canSkipStop = canSkipStop}),
               ());
  }
}

UNIT_TEST(WatchBridge_PlaceActionsAreTheCore)
{
  using wearable::screen::OutingPhase;
  // Every flag alone and none, in every phase; the page tells only with the points.
  for (int flag = -1; flag < 9; ++flag)
  {
    for (auto const phase : {OutingPhase::Idle, OutingPhase::Building, OutingPhase::Preview, OutingPhase::Navigating})
    {
      std::vector<wearable::screen::PlaceAction> actions;
      for (NSNumber * action in [MWMWatchLists placeActionsInPhase:static_cast<MWMWatchOutingPhase>(phase)
                                                         recording:flag == 0
                                                        alongTrack:flag == 1
                                                         wantedEnd:flag == 2 ? @(MWMWatchRouteEndNext) : nil
                                                        routePoint:flag == 3
                                                   directionTarget:flag == 6
                                                        phoneRoute:flag == 4
                                                            marked:flag == 5
                                                          byPoints:flag >= 7
                                                            onPage:flag == 8])
        actions.push_back(static_cast<wearable::screen::PlaceAction>(action.intValue));
      TEST_EQUAL(actions,
                 wearable::screen::GetPlaceActions(
                     {.m_phase = phase,
                      .m_isRecording = flag == 0,
                      .m_isAlongTrack = flag == 1,
                      .m_wantedEnd = flag == 2 ? std::optional(wearable::RouteEnd::Next) : std::nullopt,
                      .m_isRoutePoint = flag == 3,
                      .m_isDirectionTarget = flag == 6,
                      .m_hasPhoneRoute = flag == 4,
                      .m_canGoByPoints = flag >= 7,
                      .m_isOnPage = flag == 8,
                      .m_isMarked = flag == 5}),
                 (flag));
    }
  }
}

class BridgedDraft : public route_draft_cases::Target
{
public:
  using Mark = route_draft_cases::Mark;

  void Start(ms::LatLon const & place, std::string const & name) override
  {
    m_draft = [[MWMWatchRouteDraft alloc] initWithStart:To(place) name:@(name.c_str())];
  }
  bool SetUser(ms::LatLon const & user) override { return [m_draft setUser:To(user)]; }
  void SetCanLocate(bool canLocate) override { [m_draft setCanLocate:canLocate]; }
  void SetStartsAtUser(bool startsAtUser) override { m_draft.startsAtUser = startsAtUser; }
  void Tap(ms::LatLon const & finger, double radiusMeters, ms::LatLon const & place, std::string const & name) override
  {
    [m_draft tapAt:To(finger) radiusMeters:radiusMeters place:To(place) name:@(name.c_str())];
  }
  void Put(ms::LatLon const & place, std::string const & name) override
  {
    [m_draft putAt:To(place) name:@(name.c_str())];
  }
  void Accept() override { [m_draft accept]; }
  void Remove() override { [m_draft remove]; }
  void Back() override { [m_draft back]; }
  bool SetLeg(uint32_t id, wearable::RouteDraft::Leg && leg) override
  {
    return [m_draft setLeg:[[MWMWatchDraftLeg alloc] initWithLeg:std::move(leg)] forIdentifier:id];
  }
  void ForgetLegs() override { [m_draft forgetLegs]; }
  void WaitForUser(bool isRound) override { [m_draft waitForUserRound:isRound]; }
  void StopWaiting() override { [m_draft stopWaiting]; }
  std::optional<bool> TakeAwaited() override
  {
    NSNumber * isRound = [m_draft takeAwaited];
    return isRound ? std::optional<bool>(isRound.boolValue) : std::nullopt;
  }
  std::vector<Mark> MakeRoute(bool isRound, bool isFromFirstPoint) override
  {
    MWMWatchRoutePoints * route = [m_draft makeRouteRound:isRound fromFirstPoint:isFromFirstPoint];
    std::vector<Mark> marks;
    auto const add = [&marks](MWMWatchRoutePoint * point)
    { marks.push_back({From(point.coordinate), point.name.UTF8String}); };
    if (route.start)
      add(route.start);
    for (MWMWatchRoutePoint * stop in route.stops)
      add(stop);
    add(route.finish);
    return marks;
  }

  bool CanPut() override { return m_draft.canPut; }
  bool IsEmpty() override { return m_draft.isEmpty; }
  bool StartsAtUser() override { return m_draft.startsAtUser; }
  bool AsksForStart() override { return m_draft.asksForStart; }
  bool IsWaiting() override { return m_draft.isWaiting; }
  bool IsRoundAwaited() override { return m_draft.isRoundAwaited; }
  wearable::RouteDraft::Cross GetCross() override { return static_cast<wearable::RouteDraft::Cross>(m_draft.cross); }
  wearable::RouteDraft::Card GetCard() override
  {
    using Card = wearable::RouteDraft::Card;
    MWMWatchDraftCard * card = m_draft.card;
    return {static_cast<Card::Title>(card.title),
            static_cast<Card::Details>(card.details),
            static_cast<Card::Button>(card.button),
            static_cast<bool>(card.isEnabled),
            static_cast<Card::OtherStart>(card.otherStart),
            static_cast<bool>(card.canGoBack),
            static_cast<bool>(card.isFromUser),
            static_cast<bool>(card.isLocating),
            card.letter.UTF8String,
            card.length.UTF8String,
            card.text.UTF8String};
  }
  std::vector<Mark> GetMarks() override
  {
    std::vector<Mark> marks;
    for (MWMWatchDraftMark * mark in m_draft.marks)
      marks.push_back(ToMark(mark));
    return marks;
  }
  std::optional<Mark> GetPin() override
  {
    MWMWatchDraftMark * pin = m_draft.pin;
    return pin ? std::optional(ToMark(pin)) : std::nullopt;
  }
  std::vector<route_draft_cases::Line> GetLines() override
  {
    std::vector<route_draft_cases::Line> lines;
    for (MWMWatchDraftLine * line in m_draft.lines)
      lines.push_back({ToLatLons(line.latLons), static_cast<bool>(line.isDashed)});
    return lines;
  }
  std::vector<ms::LatLon> GetOutline() override { return ToLatLons(m_draft.outline); }
  std::vector<Mark> GetRoute(bool isRound) override
  {
    std::vector<Mark> route;
    for (MWMWatchRoutePoint * point in [m_draft routeRound:isRound])
      route.push_back({From(point.coordinate), point.name.UTF8String});
    return route;
  }
  std::optional<route_draft_cases::Leg> GetLegToFind() override
  {
    MWMWatchDraftLegToFind * leg = m_draft.legToFind;
    if (!leg)
      return {};
    return route_draft_cases::Leg{leg.identifier, From(leg.from), From(leg.to)};
  }
  bool IsAwaited(uint32_t id) override { return [m_draft isAwaited:id]; }

private:
  static CLLocationCoordinate2D To(ms::LatLon const & place)
  {
    return CLLocationCoordinate2DMake(place.m_lat, place.m_lon);
  }
  static ms::LatLon From(CLLocationCoordinate2D place) { return {place.latitude, place.longitude}; }
  static Mark ToMark(MWMWatchDraftMark * mark)
  {
    return {From(mark.coordinate), mark.letter.UTF8String, static_cast<bool>(mark.isChosen)};
  }
  static std::vector<ms::LatLon> ToLatLons(NSData * data)
  {
    auto const * floats = static_cast<float const *>(data.bytes);
    std::vector<ms::LatLon> places;
    for (size_t i = 0; i + 1 < data.length / sizeof(float); i += 2)
      places.emplace_back(floats[i], floats[i + 1]);
    return places;
  }

  MWMWatchRouteDraft * m_draft = nil;
};

UNIT_TEST(WatchBridge_RouteDraftIsTheCore)
{
  BridgedDraft draft;
  route_draft_cases::TestScenario(draft);
}

UNIT_TEST(WatchBridge_RouteEndsAreTheCore)
{
  using namespace wearable;
  auto const to = [](double lat, double lon) { return CLLocationCoordinate2DMake(lat, lon); };
  auto const point = [](int east)
  { return RoutePoint{mercator::FromLatLon(46.6, 14.3 + 0.001 * east), "P" + std::to_string(east)}; };
  auto const bridged = [&to](std::optional<RoutePoint> const & p) -> MWMWatchRoutePoint *
  {
    if (!p)
      return nil;
    return [[MWMWatchRoutePoint alloc] initWithName:@(p->m_name.c_str())
                                         coordinate:to(mercator::YToLat(p->m_point.y), p->m_point.x)];
  };
  auto const tell = [](MWMWatchRoutePoints * route)
  {
    std::string result = route.start ? route.start.name.UTF8String : "user";
    for (MWMWatchRoutePoint * stop in route.stops)
      result += std::string(" > ") + stop.name.UTF8String;
    return result + " > " + (route.finish ? route.finish.name.UTF8String : "?");
  };

  RoutePoint const user{point(0).m_point, "me"};
  auto const picked = point(9);
  for (RoutePoints const & route :
       {RoutePoints{{}, {}, point(5)}, RoutePoints{{}, {point(2), point(3)}, point(5)}, RoutePoints{point(1), {}, {}},
        RoutePoints{point(1), {point(2)}, point(5)}, RoutePoints{point(5), {}, user}})
  {
    NSMutableArray<MWMWatchRoutePoint *> * stops = [NSMutableArray array];
    for (auto const & stop : route.m_stops)
      [stops addObject:bridged(stop)];
    MWMWatchRoutePoints * points = [[MWMWatchRoutePoints alloc] initWithStart:bridged(route.m_start)
                                                                        stops:stops
                                                                       finish:bridged(route.m_finish)];
    auto const reversed = GetReversed(route, user);
    MWMWatchRoutePoints * other = [points reversedForUser:bridged(user)];
    TEST_EQUAL(other ? tell(other) : "none", reversed ? DebugPrint(*reversed) : "none", (route));

    // The draft takes the route's points: they are the same coming back.
    auto const start = to(46.6, 14.301);
    MWMWatchRouteDraft * draft = [[MWMWatchRouteDraft alloc] initWithStart:start name:@"P1"];
    [draft setCanLocate:YES];
    [draft setRoute:points];
    std::vector<std::string> names, expected;
    for (MWMWatchRoutePoint * p in [draft routeRound:NO])
      names.emplace_back(p.name.UTF8String);
    if (route.m_start)
      expected.push_back(route.m_start->m_name);
    for (auto const & stop : route.m_stops)
      expected.push_back(stop.m_name);
    if (route.m_finish)
      expected.push_back(route.m_finish->m_name);
    TEST_EQUAL(names, expected, (route));
    TEST_EQUAL(static_cast<bool>(draft.startsAtUser), !route.m_start, (route));

    for (auto const end : {RouteEnd::Start, RouteEnd::Finish, RouteEnd::Next})
    {
      for (bool const canLocate : {false, true})
      {
        std::vector<EndRow> rows;
        for (MWMWatchEndRow * row in [points rowsOfEnd:static_cast<MWMWatchRouteEnd>(end)
                                                  user:bridged(user)
                                             canLocate:canLocate])
          rows.push_back({static_cast<EndChoice>(row.choice), static_cast<bool>(row.isInUse), row.name.UTF8String,
                          row.letter.UTF8String});
        TEST_EQUAL(rows, GetEndRows(end, route, user, canLocate), (route, end));
        for (auto const & row : rows)
        {
          MWMWatchRoutePoints * set = [points settingEnd:static_cast<MWMWatchRouteEnd>(end)
                                                      to:static_cast<MWMWatchEndChoice>(row.m_choice)
                                                  picked:bridged(picked)
                                                    user:bridged(user)];
          TEST_EQUAL(tell(set), DebugPrint(SetRouteEnd(route, end, row.m_choice, picked, user)), (route, end, row));
        }
      }
    }
  }
  TEST([MWMWatchRoutePoints isSamePlace:to(46.6, 14.3) as:to(46.6001, 14.3)], ());
  TEST(![MWMWatchRoutePoints isSamePlace:to(46.6, 14.3) as:to(46.601, 14.3)], ());
}

UNIT_TEST(WatchBridge_StopIndexIsTheCore)
{
  auto const at = [](double lon) { return [[CLLocation alloc] initWithLatitude:46.62 longitude:lon]; };
  NSArray<CLLocation *> * stops = @[at(14.31), at(14.32)];
  TEST_EQUAL([MWMWatchLists indexOfStop:at(14.305) among:stops from:at(14.30) to:at(14.33)], 0, ());
  TEST_EQUAL([MWMWatchLists indexOfStop:at(14.315) among:stops from:at(14.30) to:at(14.33)], 1, ());
  TEST_EQUAL([MWMWatchLists indexOfStop:at(14.325) among:stops from:at(14.30) to:at(14.33)], 2, ());
  TEST_EQUAL([MWMWatchLists letterOfStop:1 startMarked:NO].UTF8String, std::string("B"), ());
  TEST_EQUAL([MWMWatchLists letterOfStop:1 startMarked:YES].UTF8String, std::string("C"), ());
}

UNIT_TEST(WatchBridge_CompassIsTheCore)
{
  compass_cases::Test("watchOS", [](double north, int side) {
    return static_cast<int>([MWMWatchHeading compassSideOfNorth:north shown:side]);
  }, [](double north, int turn) { return static_cast<int>([MWMWatchHeading compassTurnOfNorth:north shown:turn]); });
}

UNIT_TEST(WatchBridge_GlidePictureIsTheCore)
{
  MWMWatchGlidePicture picture{};
  picture.center = picture.position = picture.latestPosition = CLLocationCoordinate2DMake(46.62, 14.30);
  picture.zoom = 16;
  picture.mark = {.arrowSize = 9, .angle = 90, .edge = 1.5};
  MWMWatchGlideScreen const screen = {.size = CGSizeMake(324, 394), .pxPerPoint = 2, .tileSize = 512};
  // Seen, by half a pixel at least, the smaller changes not.
  auto const isSeen = [&](auto const & change)
  {
    MWMWatchGlidePicture next = picture;
    change(next);
    return [MWMWatchPositionMarker isShiftSeenFrom:picture to:next screen:screen] == YES;
  };
  TEST(!isSeen([](auto &) {}), ());
  TEST(!isSeen([](auto & p) { p.mark.angle += 1; }), ());
  TEST(isSeen([](auto & p) { p.mark.angle += 2; }), ());
  TEST(!isSeen([](auto & p) { p.heading += 0.05; }), ());
  TEST(isSeen([](auto & p) { p.heading += 0.2; }), ());
  TEST(isSeen([](auto & p) { p.zoom += 0.01; }), ());
  TEST(isSeen([](auto & p) { p.tilt += 1; }), ());
  TEST(!isSeen([](auto & p) { p.centerOffsetPx.y += 0.4; }), ());
  TEST(isSeen([](auto & p) { p.centerOffsetPx.y += 0.6; }), ());
  TEST(isSeen([](auto & p) { p.center.longitude += 1e-4; }), ());
  TEST(isSeen([](auto & p) { p.position.latitude += 1e-4; }), ());
  TEST(isSeen([](auto & p) { p.latestPosition.latitude += 1e-6; }), ());
  TEST(isSeen([](auto & p) { p.position = kCLLocationCoordinate2DInvalid; }), ());
  TEST(isSeen([](auto & p) { p.mark.dotRadius = 1; }), ());
  TEST(isSeen([](auto & p) { p.mark.accuracyMeters = 20; }), ());
  TEST(isSeen([](auto & p) { p.isDimmed = YES; }), ());

  // On an outing the arrow turns to the way's course: paused until it is seen to.
  MWMWatchHeading * heading = [[MWMWatchHeading alloc] init];
  MWMWatchPositionMarker * marker = [[MWMWatchPositionMarker alloc] init];
  [heading addCompass:90];
  MWMWatchGlideAim const aim = {.isOuting = YES, .isFollowing = YES, .routeCourse = -1};
  [marker aimOnOuting:YES wayCourse:-1 look:90 lastWay:-1 mapTurned:NO];
  [marker step:std::numeric_limits<double>::infinity()];
  auto const shown = [&]
  {
    MWMWatchGlidePicture now = picture;
    now.mark = [marker markInView:aim.view];
    return now;
  };
  auto const drawn = shown();
  TEST_EQUAL([marker pauseAfter:drawn drawn:drawn heading:heading aim:aim screen:screen], 0, ("At rest at once"));
  [marker aimOnOuting:YES wayCourse:-1 look:93 lastWay:-1 mapTurned:NO];
  double const now = NSProcessInfo.processInfo.systemUptime;
  [marker stepFrom:now to:now + 0.5 heading:heading aim:aim];
  TEST_ALMOST_EQUAL_ABS(shown().mark.angle, 90.0, 1e-9, ("Aimed by the heading"));
}

UNIT_TEST(WatchBridge_LoopRequestIsTheCore)
{
  TEST_EQUAL([[MWMWatchLoopRequest alloc] init].side, -1, ("Any"));
  loop_cases::Test("watchOS", [](loop_cases::Case const & c, ms::LatLon const & start, double meters)
  {
    auto * request = [[MWMWatchLoopRequest alloc] init];
    request.type = c.m_isBicycle ? MWMWatchRouteTypeBicycle : MWMWatchRouteTypePedestrian;
    request.start = CLLocationCoordinate2DMake(start.m_lat, start.m_lon);
    request.lengthMeters = meters;
    request.climb = static_cast<MWMWatchLoopClimb>(c.m_climb);
    request.surface = static_cast<MWMWatchLoopSurface>(c.m_surface);
    request.side = c.m_side;
    if (c.m_towards)
      request.towards = [[CLLocation alloc] initWithLatitude:c.m_towards->m_lat longitude:c.m_towards->m_lon];
    return request.coreRequest;
  });
}

// The router as Navigator.swift calls it.
class OtherWaysRouter
{
public:
  explicit OtherWaysRouter(MWMWatchRouter * router) : m_router(router) {}

  bool Build(bool isRuler, m2::PointD const & start, std::string const & knownRoads)
  {
    ms::LatLon const from = mercator::ToLatLon(start);
    ms::LatLon const to = mercator::ToLatLon(other_ways_cases::kTo);
    return [m_router buildRouteFrom:CLLocationCoordinate2DMake(from.m_lat, from.m_lon)
                                via:@[]
                                 to:CLLocationCoordinate2DMake(to.m_lat, to.m_lon)
                               type:isRuler ? MWMWatchRouteTypeRuler : MWMWatchRouteTypePedestrian
                            goingOn:NO
                         knownRoads:@(knownRoads.c_str())] == MWMWatchRouteResultSuccess;
  }
  std::string GetKnownRoads() { return m_router.knownRoads.UTF8String; }
  void ClearRoute() { [m_router clearRoute]; }
  bool MayHaveOtherWays() { return m_router.mayHaveOtherWays; }
  bool FindOtherWay() { return [m_router findOtherWay]; }
  std::vector<other_ways_cases::Way> GetOtherWays()
  {
    std::vector<other_ways_cases::Way> ways;
    for (MWMWatchOtherWay * way in m_router.otherWays)
    {
      auto & result = ways.emplace_back();
      result.m_line = ToPoints(way.latLons);
      for (NSData * part in way.ownParts)
        result.m_ownParts.push_back(ToPoints(part));
      result.m_moreMinutes = static_cast<int>(way.moreMinutes);
    }
    return ways;
  }
  void Choose(size_t index) { [m_router chooseOtherWay:static_cast<NSInteger>(index)]; }
  void Clear() { [m_router clearOtherWays]; }
  void PutAside() { [m_router putRouteAside]; }
  void TakeBack() { [m_router takeRouteBack]; }
  std::vector<m2::PointD> GetRoute() { return ToPoints(m_router.routeLatLons); }
  double GetSeconds() { return m_router.routeTimeSeconds; }

private:
  static std::vector<m2::PointD> ToPoints(NSData * latLons)
  {
    std::vector<float> values(latLons.length / sizeof(float));
    [latLons getBytes:values.data() length:latLons.length];
    std::vector<m2::PointD> points;
    for (size_t i = 0; i + 1 < values.size(); i += 2)
      points.push_back(mercator::FromLatLon(values[i], values[i + 1]));
    return points;
  }

  MWMWatchRouter * m_router;
};

UNIT_TEST(WatchBridge_OtherWaysAreTheCore)
{
  other_ways_cases::MapFile const file;
  auto * map = [CoreOfMap new];
  TEST(map.framework.RegisterMap(file.GetPath()), ());
  auto * router = [[MWMWatchRouter alloc] initWithMap:static_cast<MWMWatchMap *>(static_cast<id>(map))];
  [router setCountries:@[@(other_ways_cases::kCountry.c_str())]];
  other_ways_cases::Test("watchOS", OtherWaysRouter(router));
}

UNIT_TEST(WatchBridge_PointDirection)
{
  auto * direction = [[MWMWatchPointDirection alloc] initWithSaved:nil];
  TEST(!CLLocationCoordinate2DIsValid(direction.target), ());
  TEST_EQUAL(direction.saved.length, 0, ());
  TEST_EQUAL(direction.name.length, 0, ());
  [direction setTarget:CLLocationCoordinate2DMake(46.6384, 14.2876) name:@"Хижина"];
  TEST([direction.name isEqualToString:@"Хижина"], ());
  TEST(![direction onPosition:CLLocationCoordinate2DMake(46.65, 14.2876)], ());
  TEST([direction onPosition:CLLocationCoordinate2DMake(46.6384, 14.2876)], ());
  TEST_GREATER([direction distanceFrom:CLLocationCoordinate2DMake(46.65, 14.2876)].length, 0, ());
  auto * restored = [[MWMWatchPointDirection alloc] initWithSaved:direction.saved];
  TEST_ALMOST_EQUAL_ABS(restored.target.latitude, 46.6384, 1e-7, ());
  TEST(![restored onPosition:CLLocationCoordinate2DMake(46.6384, 14.2876)], ("Told before the restart"));
  [restored clear];
  TEST(!CLLocationCoordinate2DIsValid(restored.target), ());
}

UNIT_TEST(WatchBridge_CardsFollowTheWayBack)
{
  using wearable::screen::Card;
  using wearable::screen::CardItem;
  auto const read = [](MWMWatchWorkout * workout, wearable::BackSetting setting, bool countsLaps)
  {
    std::vector<CardItem> cards;
    for (MWMWatchCardItem * item in [MWMWatchLists cardsOfWorkout:workout
                                                      backSetting:static_cast<MWMWatchBackSetting>(setting)
                                                       countsLaps:countsLaps])
      cards.push_back({static_cast<Card>(item.card), static_cast<bool>(item.isEnabled)});
    return cards;
  };
  TEST_EQUAL(read(nil, wearable::BackSetting::Ask, false),
             (std::vector<CardItem>{{Card::Pause, false}, {Card::Mark, false}, {Card::Back, false}, {Card::Stop}}), ());
  WatchTarget target;
  TestCards(target, [&](wearable::BackSetting setting, bool countsLaps)
  { return read(target.GetWorkout(), setting, countsLaps); });
}

// A route planned is the way again when another asked for in its place does not come, as Navigator.swift calls the
// router. Planned with the ruler, which needs no map; by the roads none is found without one.
UNIT_TEST(WatchBridge_PlannedRouteIsBackWhenAnotherIsNotBuilt)
{
  auto * map = [CoreOfMap new];
  auto * router = [[MWMWatchRouter alloc] initWithMap:static_cast<MWMWatchMap *>(static_cast<id>(map))];
  auto const build = [&](MWMWatchRouteType type, double east, NSArray<CLLocation *> * stops)
  {
    return [router buildRouteFrom:CLLocationCoordinate2DMake(46.62, 14.30)
                              via:stops
                               to:CLLocationCoordinate2DMake(46.62, 14.30 + east)
                             type:type
                          goingOn:NO
                       knownRoads:nil];
  };
  // None planned before: none is back.
  [router putRouteAside];
  TEST(build(MWMWatchRouteTypePedestrian, 0.02, @[]) != MWMWatchRouteResultSuccess, ());
  [router takeRouteBack];
  TEST(!router.routeLatLons, ());

  TEST(build(MWMWatchRouteTypeRuler, 0.01, @[]) == MWMWatchRouteResultSuccess, ());
  NSData * planned = router.routeLatLons;
  double const meters = router.routeDistanceMeters;
  TEST_GREATER(meters, 0, ());

  // The position came after it was planned: no way found to its start without a map, none needed at the start. The
  // route is as it was.
  TEST([router buildApproachFrom:CLLocationCoordinate2DMake(46.61, 14.30)] != MWMWatchRouteResultSuccess, ());
  TEST([router buildApproachFrom:CLLocationCoordinate2DMake(46.62, 14.30)] == MWMWatchRouteResultSuccess, ());
  TEST(!router.approachLatLons, ());
  TEST([router.routeLatLons isEqualToData:planned], ());

  // Another finish, then a stop added: no way to them.
  auto * stop = [[CLLocation alloc] initWithLatitude:46.62 longitude:14.305];
  for (NSArray<CLLocation *> * stops in @[@[], @[stop]])
  {
    [router putRouteAside];
    TEST(!router.routeLatLons, ("Not taken for the new one's"));
    TEST(build(MWMWatchRouteTypePedestrian, stops.count == 0 ? 0.02 : 0.01, stops) != MWMWatchRouteResultSuccess, ());
    [router takeRouteBack];
    TEST([router.routeLatLons isEqualToData:planned], (stops.count));
    TEST_EQUAL(router.routeDistanceMeters, meters, ());
  }

  // Given up by the user as it was already built.
  [router putRouteAside];
  TEST(build(MWMWatchRouteTypeRuler, 0.03, @[]) == MWMWatchRouteResultSuccess, ());
  [router takeRouteBack];
  TEST([router.routeLatLons isEqualToData:planned], ());

  // The new one is there; dropped by the user, none is back.
  [router putRouteAside];
  TEST(build(MWMWatchRouteTypeRuler, 0.03, @[]) == MWMWatchRouteResultSuccess, ());
  [router dropRouteAside];
  [router takeRouteBack];
  TEST_GREATER(router.routeDistanceMeters, 2 * meters, ());
  [router putRouteAside];
  [router clearRoute];
  [router takeRouteBack];
  TEST(!router.routeLatLons, ());
}

// Back asked for on the way and not built: the guidance is as if it was never asked, with what was said.
UNIT_TEST(WatchBridge_FollowedRouteGoesOnWhenAnotherIsNotBuilt)
{
  auto * map = [CoreOfMap new];
  float constexpr kLat = 46.62f;
  float constexpr kLon = 14.30f;
  enum class Asked
  {
    Never,
    NotFound,
    GivenUp
  };
  // East, then north, along a track; asked for on both sides of the turn and right before it.
  auto const walk = [&](Asked asked)
  {
    auto * router = [[MWMWatchRouter alloc] initWithMap:static_cast<MWMWatchMap *>(static_cast<id>(map))];
    [router setVoiceLocale:@"en"];
    router.followsTrack = YES;
    std::vector<float> const track = {kLat, kLon, kLat, kLon + 0.01f, kLat + 0.005f, kLon + 0.01f};
    auto const followed = [router followTrackLatLons:[NSData dataWithBytes:track.data()
                                                                    length:track.size() * sizeof(float)]
                                                from:CLLocationCoordinate2DMake(kLat, kLon)
                                                type:MWMWatchRouteTypePedestrian
                                            approach:NO
                                           fromStart:YES];
    TEST(followed == MWMWatchRouteResultSuccess, ());
    std::vector<std::string> states;
    for (int i = 0; i <= 150; ++i)
    {
      auto const at =
          CLLocationCoordinate2DMake(kLat + std::max(i - 100, 0) * 0.0001, kLon + std::min(i, 100) * 0.0001);
      auto * time = [NSDate dateWithTimeIntervalSince1970:100 + i * 6];
      auto * location = [[CLLocation alloc] initWithCoordinate:at
                                                      altitude:0
                                            horizontalAccuracy:5
                                              verticalAccuracy:5
                                                        course:i < 100 ? 90 : 0
                                                         speed:1.3
                                                     timestamp:time];
      auto * state = [router updateWithLocation:location];
      states.push_back([NSString stringWithFormat:@"%f %f %f %d %d %ld %ld %@", state.distanceToEndMeters,
                                                  state.completion, state.arrivalSeconds, state.stopReached,
                                                  state.finished, static_cast<long>(state.notice),
                                                  static_cast<long>(state.turn), state.voiceText]
                           .UTF8String);
      if (asked == Asked::Never || (i != 25 && i != 98 && i != 120))
        continue;
      [router putRouteAside];
      auto const result =
          [router buildRouteFrom:at
                             via:@[]
                              to:CLLocationCoordinate2DMake(kLat, kLon)
                            type:asked == Asked::NotFound ? MWMWatchRouteTypePedestrian : MWMWatchRouteTypeRuler
                         goingOn:NO
                      knownRoads:nil];
      TEST((result == MWMWatchRouteResultSuccess) == (asked == Asked::GivenUp), (i));
      [router takeRouteBack];
    }
    return states;
  };
  auto const expected = walk(Asked::Never);
  // Ahead of the turn and at it.
  TEST_EQUAL(
      std::count_if(expected.begin(), expected.end(), [](auto const & state) { return state.contains("Turn left"); }),
      2, (expected));
  for (auto const asked : {Asked::NotFound, Asked::GivenUp})
    TEST_EQUAL(walk(asked), expected, (static_cast<int>(asked)));
}

// The labels go to the app as the core placed them, each image once.
UNIT_TEST(WatchBridge_MapLabels)
{
  using cpu_render::OverlayKind;
  watch::CoreTextMeasurer const measurer;
  cpu_render::PlacedText text{"1240", {20, 0xFF102030, 0xFFFFFFFF}, {50, 60}, 0.5f};
  cpu_render::PlacedCapsule capsule{{"Dobratsch", {24, 0xFF000000, 0}, {200, 100}, 0}, {100, 82, 300, 118}, 0xFFFFFFFF};
  cpu_render::PlacedOverlays placed;
  placed.m_texts = {text, text};
  placed.m_capsules = {capsule};
  placed.m_badges = {{OverlayKind::Mark, {30, 40}, 12, 15, 0xFF111111, 0xFF222222},
                     {OverlayKind::Mark, {1, 2}},
                     {OverlayKind::RoutePoint, {3, 4}, 5, 6, 0xFF333333, 0xFF444444, true /* isDot */}};

  cpu_render::SymbolAtlas const atlas;
  watch::SymbolImages symbols(nullptr, atlas);
  watch::LabelImages images;
  auto labels = [[MWMWatchMapLabels alloc] initWithPlaced:placed marks:{} symbols:symbols images:images];
  TEST_EQUAL(labels.labels.count, 2, ());
  TEST(labels.labels[0].image == labels.labels[1].image, ());
  TEST_EQUAL(labels.labels[0].centerPx.x, 50, ());
  TEST_EQUAL(labels.labels[0].centerPx.y, 60, ());
  TEST_EQUAL(labels.labels[0].angle, 0.5, ());
  // With its halo.
  TEST_GREATER(labels.labels[0].sizePx.width, measurer.Measure("1240", 20).x + 4, ());

  TEST_EQUAL(labels.capsules.count, 1, ());
  TEST_EQUAL(labels.capsules[0].centerPx.x, 200, ());
  TEST_EQUAL(labels.capsules[0].sizePx.width, 202, ());
  TEST_EQUAL(labels.capsules[0].sizePx.height, 38, ());
  TEST_EQUAL(labels.badges.count, 3, ());
  TEST(!labels.badges[0].isDot && !labels.badges[1].isDot && labels.badges[2].isDot, ());
  TEST_EQUAL(labels.badges[2].symbolSizePx, 6, ());
  TEST_EQUAL(labels.badges[0].centerPx.y, 40, ());
  TEST_EQUAL(labels.badges[0].radiusPx, 12, ());
  TEST_EQUAL(labels.badges[0].symbolSizePx, 15, ());
  TEST_EQUAL(labels.badges[0].fillArgb, 0xFF111111, ());
  TEST_EQUAL(labels.badges[0].symbolArgb, 0xFF222222, ());
  TEST(!labels.wayName, ());

  // A name along a bend: one image for all its letters, another one for another bend.
  cpu_render::PlacedText bent = text;
  bent.m_bend = {6, 0};
  bent.m_letters = {{"1", {-15, 4}, 10, -0.3f}, {"2", {0, -2}, 10, 0}, {"4", {15, 4}, 10, 0.3f}};
  cpu_render::PlacedText other = bent;
  other.m_bend.m_bow = 7;
  cpu_render::PlacedOverlays bends;
  bends.m_texts = {text, bent, bent, other};
  auto const names = [[MWMWatchMapLabels alloc] initWithPlaced:bends marks:{} symbols:symbols images:images].labels;
  TEST_EQUAL(names.count, 4, ());
  TEST(names[1].image == names[2].image, ());
  TEST(names[0].image != names[1].image && names[1].image != names[3].image, ());
  TEST_EQUAL(names[1].centerPx.x, 50, ());
  TEST_EQUAL(names[1].angle, 0.5, ());
  TEST_GREATER(names[1].sizePx.width, 40, ());

  placed.m_wayName = capsule;
  // The images outlive the cache.
  images.Clear();
  TEST_EQUAL(CGImageGetWidth(labels.capsules[0].image), 202, ());
  labels = [[MWMWatchMapLabels alloc] initWithPlaced:placed marks:{} symbols:symbols images:images];
  TEST(labels.wayName.image == labels.capsules[0].image, ());

  // The user's marks are under the labels, those of a kind with one image.
  wearable::UserFrame::Mark mark;
  mark.m_center = {70, 80};
  mark.m_radius = 10;
  mark.m_outlineWidth = 2;
  labels = [[MWMWatchMapLabels alloc] initWithPlaced:placed marks:{mark, mark} symbols:symbols images:images];
  TEST_EQUAL(labels.labels.count, 4, ());
  TEST_EQUAL(labels.labels[0].centerPx.x, 70, ());
  TEST_GREATER(labels.labels[0].sizePx.width, 24, ());
  TEST(labels.labels[0].image == labels.labels[1].image, ());
}
}  // namespace watch_bridge_tests
