#include "testing/testing.hpp"

#include "wearable/wearable_tests/parity_fixtures.hpp"

#include "wearable/phone_route.hpp"
#include "wearable/route_rebuild.hpp"
#include "wearable/workout_route.hpp"

#include "app/organicmaps/wear/core/WearPlatform.hpp"

#include <jni.h>

#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

// The Wear OS bridge's side of the parity harness. A JVM test cannot load the app's JNI library, so its C++ is built
// here for the host against the JDK's jni.h, and called as the JVM calls it, through a JNIEnv that keeps the arrays and
// strings in memory. What its functions return for each fixture is kept in <name>.wear; the Kotlin test
// (android/wear/src/test/.../core/SessionParityTest.kt) reads that file with the app's own layout constants and checks
// it against <name>.expected. A bridge that returns anything else than the core fails here, the layout read otherwise
// than written fails there.
extern "C"
{
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeReplay(JNIEnv *, jclass, jstring);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeReplayEvents(JNIEnv *, jclass,
                                                                                               jstring);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeDestroy(JNIEnv *, jclass, jlong);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeSnapshot(JNIEnv *, jclass, jlong,
                                                                                           jdouble);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeSummary(JNIEnv *, jclass, jlong);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeSamples(JNIEnv *, jclass, jlong);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeTrack(JNIEnv *, jclass, jlong, jint);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeKind(JNIEnv *, jclass, jlong);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeIsFree(JNIEnv *, jclass, jlong);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeWaitsForRoute(JNIEnv *, jclass, jlong);
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeLapMeters(JNIEnv *, jclass, jlong);
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeRouteId(JNIEnv *, jclass, jlong);
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_SessionNative_nativePassedMeters(JNIEnv *, jclass, jlong);
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeResumeCourse(JNIEnv *, jclass,
                                                                                              jfloatArray, jboolean,
                                                                                              jboolean, jdouble,
                                                                                              jdouble, jdouble);
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildCreate(JNIEnv *, jclass);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildDestroy(JNIEnv *, jclass, jlong);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildOnPosition(JNIEnv *, jclass, jlong,
                                                                                           jdouble, jdouble, jdouble,
                                                                                           jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildOnBuilt(JNIEnv *, jclass, jlong,
                                                                                        jdouble, jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildReset(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildRetry(JNIEnv *, jclass, jlong);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildCouldNot(JNIEnv *, jclass, jlong);
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeHandOverLine(JNIEnv *, jclass,
                                                                                             jfloatArray, jdouble,
                                                                                             jdouble, jdouble);
}

// The watch's Platform reads the APK through Android: not built for the host. The map's catalog refers to it; the
// functions tested here never reach it.
wear::WearPlatform & wear::WearPlatform::Instance()
{
  CHECK(false, ("The watch's platform is not built for the host"));
  std::abort();
}

namespace wear_bridge_tests
{
using namespace parity;

// The objects a JNIEnv hands out, kept until the test ends.
struct Object
{
  std::vector<double> m_doubles;
  std::vector<float> m_floats;
  std::string m_text;
};

class FakeJni
{
public:
  FakeJni()
  {
    m_table.NewDoubleArray = [](JNIEnv * env, jsize size) { return Self(env).New<jdoubleArray>(size); };
    m_table.NewFloatArray = [](JNIEnv * env, jsize size) { return Self(env).New<jfloatArray>(size); };
    m_table.GetArrayLength = [](JNIEnv *, jarray array)
    {
      auto const & object = *reinterpret_cast<Object *>(array);
      return static_cast<jsize>(std::max(object.m_doubles.size(), object.m_floats.size()));
    };
    m_table.SetDoubleArrayRegion = [](JNIEnv *, jdoubleArray array, jsize start, jsize size, jdouble const * values)
    { std::copy(values, values + size, reinterpret_cast<Object *>(array)->m_doubles.begin() + start); };
    m_table.SetFloatArrayRegion = [](JNIEnv *, jfloatArray array, jsize start, jsize size, jfloat const * values)
    { std::copy(values, values + size, reinterpret_cast<Object *>(array)->m_floats.begin() + start); };
    m_table.GetFloatArrayRegion = [](JNIEnv *, jfloatArray array, jsize start, jsize size, jfloat * values)
    {
      auto const & floats = reinterpret_cast<Object *>(array)->m_floats;
      std::copy(floats.begin() + start, floats.begin() + start + size, values);
    };
    m_table.NewStringUTF = [](JNIEnv * env, char const * text)
    {
      auto & self = Self(env);
      self.m_objects.push_back(std::make_unique<Object>());
      self.m_objects.back()->m_text = text;
      return reinterpret_cast<jstring>(self.m_objects.back().get());
    };
    m_table.GetStringUTFChars = [](JNIEnv *, jstring text, jboolean *)
    { return reinterpret_cast<Object *>(text)->m_text.c_str(); };
    m_table.ReleaseStringUTFChars = [](JNIEnv *, jstring, char const *) {};
    m_env.functions = &m_table;
  }

  JNIEnv * Env() { return &m_env; }

  jstring String(std::string const & text) { return m_env.NewStringUTF(text.c_str()); }
  jfloatArray Floats(std::vector<float> const & values)
  {
    auto const array = New<jfloatArray>(static_cast<jsize>(values.size()));
    reinterpret_cast<Object *>(array)->m_floats = values;
    return array;
  }

  static std::vector<double> const & Doubles(jdoubleArray array)
  {
    return reinterpret_cast<Object *>(array)->m_doubles;
  }
  static std::vector<float> const & Floats(jfloatArray array) { return reinterpret_cast<Object *>(array)->m_floats; }
  static std::string const & Text(jstring text) { return reinterpret_cast<Object *>(text)->m_text; }

private:
  // The env is the first member: its address is the fake's.
  static FakeJni & Self(JNIEnv * env) { return *reinterpret_cast<FakeJni *>(env); }

  template <typename Array>
  Array New(jsize size)
  {
    m_objects.push_back(std::make_unique<Object>());
    m_objects.back()->m_doubles.resize(std::is_same_v<Array, jdoubleArray> ? size : 0);
    m_objects.back()->m_floats.resize(std::is_same_v<Array, jfloatArray> ? size : 0);
    return reinterpret_cast<Array>(m_objects.back().get());
  }

  JNIEnv m_env;
  JNINativeInterface_ m_table{};
  std::vector<std::unique_ptr<Object>> m_objects;
};

Line Raw(std::string const & key, std::vector<double> const & values)
{
  Line line;
  line.m_key = key;
  for (double const value : values)
    line.m_values.push_back(std::isnan(value) ? std::nullopt : std::optional<double>(value));
  return line;
}

std::optional<double> Known(double value)
{
  return std::isnan(value) ? std::nullopt : std::optional<double>(value);
}

// What the bridge's functions return for the fixture, as the app calls them.
Lines BridgeValues(FakeJni & jni, std::string const & journal, double endSeconds)
{
  JNIEnv * env = jni.Env();
  auto const path = jni.String(journal);
  jlong const handle = Java_app_organicmaps_wear_core_SessionNative_nativeReplay(env, nullptr, path);
  TEST_NOT_EQUAL(handle, 0, (journal));
  Lines lines;
  lines.push_back(Raw(
      "kind", {static_cast<double>(Java_app_organicmaps_wear_core_SessionNative_nativeKind(env, nullptr, handle))}));
  lines.push_back(
      Raw("header", {Java_app_organicmaps_wear_core_SessionNative_nativeIsFree(env, nullptr, handle) ? 1.0 : 0.0,
                     Java_app_organicmaps_wear_core_SessionNative_nativeWaitsForRoute(env, nullptr, handle) ? 1.0 : 0.0,
                     Java_app_organicmaps_wear_core_SessionNative_nativeLapMeters(env, nullptr, handle)}));
  Line routeId;
  routeId.m_key = "route_id";
  routeId.m_text = FakeJni::Text(Java_app_organicmaps_wear_core_SessionNative_nativeRouteId(env, nullptr, handle));
  if (routeId.m_text.empty())
    routeId.m_text = "-";
  lines.push_back(routeId);
  lines.push_back(Raw("snapshot", FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeSnapshot(
                                      env, nullptr, handle, endSeconds))));
  lines.push_back(Raw(
      "summary", FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeSummary(env, nullptr, handle))));
  lines.push_back(Raw(
      "events", FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeReplayEvents(env, nullptr, path))));
  // The samples and the way: how many, and the last one, five and four values each.
  auto const & samples =
      FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeSamples(env, nullptr, handle));
  std::vector<double> sampleValues = {static_cast<double>(samples.size() / 5)};
  if (!samples.empty())
    sampleValues.insert(sampleValues.end(), samples.end() - 5, samples.end());
  lines.push_back(Raw("samples", sampleValues));
  auto const & track =
      FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeTrack(env, nullptr, handle, 0));
  std::vector<double> trackValues = {static_cast<double>(track.size() / 4)};
  if (!track.empty())
    trackValues.insert(trackValues.end(), track.end() - 4, track.end());
  lines.push_back(Raw("track", trackValues));
  lines.push_back(
      Raw("passed", {Java_app_organicmaps_wear_core_SessionNative_nativePassedMeters(env, nullptr, handle)}));
  Java_app_organicmaps_wear_core_SessionNative_nativeDestroy(env, nullptr, handle);
  return lines;
}

// The bridge's values read by their documented layout (SessionNative.kt), as the expectation's lines.
Lines AsExpected(Lines const & bridge, Lines const & expected)
{
  auto const one = [&](std::string const & key) { return Select(bridge, key).front().m_values; };
  Lines lines;
  auto const header = Select(expected, "header").front();
  auto const & wearHeader = one("header");
  // The kind, the free recording, the approach, the laps; the rest of the header the bridge does not tell.
  auto mixed = header;
  mixed.m_values[0] = one("kind")[0];
  mixed.m_values[3] = wearHeader[0];
  mixed.m_values[4] = wearHeader[1];
  mixed.m_values[5] = wearHeader[2];
  lines.push_back(mixed);
  lines.push_back(Select(bridge, "route_id").front());

  auto const & s = one("snapshot");
  // SessionNative.Snapshot: STATE, MOVING_SECONDS, TOTAL_SECONDS, METERS, CURRENT_SPEED, AVERAGE_SPEED, ALTITUDE,
  // ASCENT, DESCENT, HEART_RATE, LAP_COUNT, POSITION_LOST, IS_MOVING, SHOWN_MOVING_SECONDS.
  Line snapshot;
  snapshot.m_key = "snapshot";
  snapshot.m_values = {s[0], s[1], s[13], s[2], s[3], s[4], s[5], s[6], s[7], s[8], s[9], s[10], s[11], s[12]};
  lines.push_back(snapshot);

  auto const & m = one("summary");
  Line summary;
  summary.m_key = "summary";
  summary.m_values.assign(m.begin(), m.begin() + 9);
  lines.push_back(summary);
  size_t at = 9;
  size_t const pauses = static_cast<size_t>(*m[at++]);
  auto const expectedPauses = Select(expected, "pause");
  for (size_t i = 0; i < pauses; ++i, at += 2)
  {
    // The bridge tells the wall times only.
    Line pause;
    pause.m_key = "pause";
    pause.m_values = {i < expectedPauses.size() ? expectedPauses[i].m_values[0] : std::nullopt,
                      i < expectedPauses.size() ? expectedPauses[i].m_values[1] : std::nullopt, m[at], m[at + 1]};
    lines.push_back(pause);
  }
  size_t const laps = static_cast<size_t>(*m[at++]);
  for (size_t i = 0; i < laps; ++i, at += 2)
  {
    Line lap;
    lap.m_key = "hand_lap";
    lap.m_values = {m[at], m[at + 1]};
    lines.push_back(lap);
  }
  auto const & samples = one("samples");
  Line sampleLine;
  sampleLine.m_key = "samples";
  sampleLine.m_values.assign(samples.begin(), samples.end());
  // The sum of the distances is the core's own check of the charts; the bridge gives all, compared by their last.
  if (auto const e = Select(expected, "samples").front(); e.m_values.size() == 7)
    sampleLine.m_values.push_back(e.m_values[6]);
  lines.push_back(sampleLine);
  auto const & track = one("track");
  Line trackLine;
  trackLine.m_key = "track";
  trackLine.m_values.assign(track.begin(), track.end());
  lines.push_back(trackLine);
  auto const & events = one("events");
  for (size_t i = 0; i + 6 <= events.size(); i += 6)
  {
    Line event;
    event.m_key = "event";
    event.m_values.assign(events.begin() + i, events.begin() + i + 6);
    lines.push_back(event);
  }
  lines.push_back(Select(bridge, "passed").front());
  return lines;
}

Lines SessionLines(Lines const & lines)
{
  Lines result;
  for (auto const & line : lines)
    if (line.m_key != "guidance")
      result.push_back(line);
  return result;
}

#ifdef DEBUG
UNIT_TEST(WearBridge_FixturesReplayAsTheCore)
{
  for (auto const & name : FixtureNames())
  {
    FakeJni jni;
    bool const regenerating = IsRegenerating();
    auto const expected =
        Parse(ReadFile(regenerating ? WritablePath(name, ".expected") : FixturePath(name, ".expected")));
    double const end = *Select(expected, "summary").front().m_values[3];
    auto const bridge =
        BridgeValues(jni, regenerating ? WritablePath(name, ".journal") : FixturePath(name, ".journal"), end);
    if (regenerating)
    {
      WriteFile(WritablePath(name, ".wear"), "# " + name + ": what the Wear OS bridge's JNI functions return for " +
                                                 name + ".journal (wear_bridge_tests.cpp)\n" + ToText(bridge));
    }
    else
    {
      TEST_EQUAL(Compare(Parse(ReadFile(FixturePath(name, ".wear"))), bridge), "", (name, "the committed .wear"));
    }
    TEST_EQUAL(Compare(SessionLines(expected), AsExpected(bridge, expected)), "", (name));
  }
}
#endif

std::vector<float> ToFloats(std::vector<ms::LatLon> const & line)
{
  std::vector<float> values;
  for (auto const & point : line)
    values.insert(values.end(), {static_cast<float>(point.m_lat), static_cast<float>(point.m_lon)});
  return values;
}

std::vector<ms::LatLon> ToLatLons(std::vector<float> const & values, size_t from = 0)
{
  std::vector<ms::LatLon> line;
  for (size_t i = from; i + 1 < values.size(); i += 2)
    line.emplace_back(values[i], values[i + 1]);
  return line;
}

// An out-and-back of 600 m north and back 15 m east of it, in lat, lon as the bridge takes it.
std::vector<ms::LatLon> OutAndBack()
{
  double constexpr kLat = 46.62, kLon = 14.30;
  double const north = 1 / 111'320.0, east = 1 / (111'320.0 * std::cos(kLat * M_PI / 180));
  return {{kLat, kLon}, {kLat + 600 * north, kLon}, {kLat + 600 * north, kLon + 15 * east}, {kLat, kLon + 15 * east}};
}

// Equal to the core's within the floats the bridge passes the line in (some 0.4 m).
void TestSameLine(std::vector<ms::LatLon> const & bridge, std::vector<ms::LatLon> const & core)
{
  TEST_EQUAL(bridge.size(), core.size(), ());
  for (size_t i = 0; i < std::min(bridge.size(), core.size()); ++i)
  {
    TEST_ALMOST_EQUAL_ABS(bridge[i].m_lat, core[i].m_lat, 1e-5, (i));
    TEST_ALMOST_EQUAL_ABS(bridge[i].m_lon, core[i].m_lon, 1e-5, (i));
  }
}

UNIT_TEST(WearBridge_HandOverAndResumeAreTheCore)
{
  FakeJni jni;
  auto const line = OutAndBack();
  ms::LatLon const user(46.62 + 300 / 111'320.0, 14.30);
  // The phone's route taken over by the watch: the rest forward from the user's point.
  for (double const metersLeft : {-1.0, 900.0})
  {
    auto const bridge = FakeJni::Floats(Java_app_organicmaps_wear_core_RouterNative_nativeHandOverLine(
        jni.Env(), nullptr, jni.Floats(ToFloats(line)), metersLeft, user.m_lat, user.m_lon));
    TestSameLine(ToLatLons(bridge),
                 wearable::phone_route::GetHandOverLine(ToLatLons(ToFloats(line)), metersLeft, user));
  }
  // A recovered navigation's course, by the roads or along its line, killed on the approach or not.
  for (bool const byRoads : {false, true})
  {
    for (bool const waits : {false, true})
    {
      auto const values = FakeJni::Floats(Java_app_organicmaps_wear_core_SessionNative_nativeResumeCourse(
          jni.Env(), nullptr, jni.Floats(ToFloats(line)), byRoads, waits, 250, user.m_lat, user.m_lon));
      auto const core = wearable::GetResumeCourse(ToLatLons(ToFloats(line)), byRoads, waits, 250, user);
      TEST_EQUAL(values[0] != 0, core.m_byRoads, (byRoads, waits));
      TEST_EQUAL(values[1] != 0, core.m_start.has_value(), (byRoads, waits));
      if (core.m_start)
      {
        TEST_ALMOST_EQUAL_ABS(static_cast<double>(values[2]), core.m_start->m_lat, 1e-5, ());
        TEST_ALMOST_EQUAL_ABS(static_cast<double>(values[3]), core.m_start->m_lon, 1e-5, ());
      }
      TEST_EQUAL(values[4] != 0, core.m_hasApproach, (byRoads, waits));
      TestSameLine(ToLatLons(values, 5), core.m_line);
    }
  }
}

// The bridge passes the positions and the builds to wearable::RouteRebuild and its answers back unchanged.
UNIT_TEST(WearBridge_RebuildIsTheCore)
{
  FakeJni jni;
  JNIEnv * env = jni.Env();
  jlong const handle = Java_app_organicmaps_wear_core_RouterNative_nativeRebuildCreate(env, nullptr);
  wearable::RouteRebuild core;
  double const lat = 46.62, lon = 14.30, stepDegrees = 20 / 111'320.0;
  // Off the route: a build; failed builds and their pauses; on again; a retry asked; a new route.
  struct Step
  {
    enum class Kind
    {
      Position,
      Built,
      Reset,
      Retry,
    } m_kind;
    double m_seconds;
    bool m_flag;
  };
  std::vector<Step> steps;
  for (int i = 0; i < 6; ++i)
  {
    double const t = 100 + 200.0 * i;
    steps.push_back({Step::Kind::Position, t, true});
    steps.push_back({Step::Kind::Position, t + 1, true});
    steps.push_back({Step::Kind::Built, t + 20, false});
    steps.push_back({Step::Kind::Position, t + 25, true});
    steps.push_back({Step::Kind::Position, t + 150, true});
  }
  steps.push_back({Step::Kind::Position, 1400, false});
  steps.push_back({Step::Kind::Retry, 1401, false});
  steps.push_back({Step::Kind::Position, 1402, true});
  steps.push_back({Step::Kind::Built, 1410, true});
  steps.push_back({Step::Kind::Reset, 1411, false});
  steps.push_back({Step::Kind::Position, 1412, true});
  size_t moved = 0;
  for (auto const & step : steps)
  {
    switch (step.m_kind)
    {
    case Step::Kind::Position:
    {
      ++moved;
      double const north = lat + stepDegrees * static_cast<double>(moved);
      auto const action = Java_app_organicmaps_wear_core_RouterNative_nativeRebuildOnPosition(
          env, nullptr, handle, step.m_seconds, north, lon, step.m_flag);
      TEST_EQUAL(action, static_cast<jint>(core.OnPosition(step.m_seconds, ms::LatLon(north, lon), step.m_flag)),
                 (step.m_seconds));
      break;
    }
    case Step::Kind::Built:
      Java_app_organicmaps_wear_core_RouterNative_nativeRebuildOnBuilt(env, nullptr, handle, step.m_seconds,
                                                                       step.m_flag);
      core.OnBuilt(step.m_seconds, step.m_flag);
      break;
    case Step::Kind::Reset:
      Java_app_organicmaps_wear_core_RouterNative_nativeRebuildReset(env, nullptr, handle);
      core.Reset();
      break;
    case Step::Kind::Retry:
      Java_app_organicmaps_wear_core_RouterNative_nativeRebuildRetry(env, nullptr, handle);
      core.Retry();
      break;
    }
    TEST_EQUAL(Java_app_organicmaps_wear_core_RouterNative_nativeRebuildCouldNot(env, nullptr, handle) != 0,
               core.CouldNotRebuild(), (step.m_seconds));
  }
  Java_app_organicmaps_wear_core_RouterNative_nativeRebuildDestroy(env, nullptr, handle);
}
}  // namespace wear_bridge_tests
