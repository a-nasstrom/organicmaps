#include "testing/testing.hpp"

#include "wearable/wearable_tests/compass_cases.hpp"
#include "wearable/wearable_tests/loop_cases.hpp"
#include "wearable/wearable_tests/other_ways_cases.hpp"
#include "wearable/wearable_tests/parity_fixtures.hpp"
#include "wearable/wearable_tests/route_draft_cases.hpp"
#include "wearable/wearable_tests/side_panel_cases.hpp"

#include "wearable/phone_route.hpp"
#include "wearable/position_heading.hpp"
#include "wearable/position_mark.hpp"
#include "wearable/route_draft.hpp"
#include "wearable/route_ends.hpp"
#include "wearable/route_rebuild.hpp"
#include "wearable/wearable_framework.hpp"
#include "wearable/workout_route.hpp"

#include "app/organicmaps/wear/core/Bytes.hpp"
#include "app/organicmaps/wear/core/WearMap.hpp"
#include "app/organicmaps/wear/core/WearPlatform.hpp"
#include "app/organicmaps/wear/core/WearRouter.hpp"

#include "platform/local_country_file.hpp"

#include "geometry/mercator.hpp"

#include "indexer/data_source.hpp"

#include "base/file_name_utils.hpp"

#include <jni.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The Wear OS bridge's side of the parity harness. A JVM test cannot load the app's JNI library, so its C++ is built
// here for the host against the JDK's jni.h and called as Kotlin calls it, through a JNIEnv that keeps the arrays and
// strings in memory (a call it does not know crashes the test). Each fixture's journal is driven record by record
// through the session's JNI functions as Workout.kt calls them, with their own Float and NaN conversions: create, the
// power plan before each position, the position, the heart, the pressure, the terrain, the motion, the progress, pause,
// lap, tick, snapshot each second, events, end, kill and recover. What they return is read by the layout of
// SessionNative.kt and compared with what the core showed live; it is also kept in <name>.wear, which the Kotlin tests
// read with the app's own constants and NavigationState.read. track_walk is also driven through the router's JNI
// functions as Guide.kt calls them.
//
// Mutations tried, each failing these tests (2026-12-21): the motion flag inverted in nativeMotion; the latitude and
// the longitude swapped in nativeFix; nativeTick not ticking; ascent and altitude swapped in nativeSnapshot; the
// notice written as notice + 1 in WearRouter::Update.
extern "C"
{
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CompassNative_nativeSide(JNIEnv *, jclass, jdouble, jint);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CompassNative_nativeTurn(JNIEnv *, jclass, jdouble, jint);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_GlideNative_nativeIsShiftSeen(JNIEnv *, jclass, jdoubleArray,
                                                                                        jdoubleArray, jdoubleArray);
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_GlideNative_nativePause(JNIEnv *, jclass, jdoubleArray,
                                                                                 jdoubleArray, jlong, jlong,
                                                                                 jdoubleArray, jdouble, jdoubleArray);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_GlideNative_nativeStep(JNIEnv *, jclass, jlong, jlong,
                                                                             jdoubleArray, jdouble, jdouble);
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeCreate(JNIEnv *, jclass, jint, jint,
                                                                                  jboolean, jboolean, jdouble, jdouble,
                                                                                  jstring, jstring, jdouble, jlong);
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeRecover(JNIEnv *, jclass, jstring, jdouble,
                                                                                   jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeDestroy(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeFix(JNIEnv *, jclass, jlong, jdouble, jdouble,
                                                                              jdouble, jdouble, jdouble, jdouble,
                                                                              jdouble, jdouble, jdouble, jdouble,
                                                                              jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeHeartRate(JNIEnv *, jclass, jlong, jdouble,
                                                                                    jdouble);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativePressure(JNIEnv *, jclass, jlong, jdouble,
                                                                                   jdouble);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeWantsTerrain(JNIEnv *, jclass, jlong,
                                                                                           jdouble);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeTerrain(JNIEnv *, jclass, jlong, jdouble,
                                                                                  jdouble, jdouble, jdouble);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeProgress(JNIEnv *, jclass, jlong, jdouble,
                                                                                   jdouble);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeMotion(JNIEnv *, jclass, jlong, jdouble,
                                                                                 jint);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativePowerPlan(JNIEnv *, jclass, jlong, jdouble,
                                                                                    jdouble, jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeSetPaused(JNIEnv *, jclass, jlong, jdouble,
                                                                                    jboolean);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeMarkLap(JNIEnv *, jclass, jlong,
                                                                                          jdouble);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeDropMark(JNIEnv *, jclass, jlong,
                                                                                           jdouble, jdouble, jdouble);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeMarks(JNIEnv *, jclass, jlong);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeMarksToTell(JNIEnv *, jclass, jlong);
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeOnNotice(JNIEnv *, jclass, jlong, jdouble,
                                                                                      jint);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeBackChoices(JNIEnv *, jclass, jlong,
                                                                                              jint);
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeWayBack(JNIEnv *, jclass, jlong, jint,
                                                                                         jint);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeFollowWayBack(JNIEnv *, jclass, jlong, jint,
                                                                                       jfloatArray, jintArray, jdouble,
                                                                                       jdouble);
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeResumeWayBack(JNIEnv *, jclass,
                                                                                               jfloatArray,
                                                                                               jdoubleArray, jdouble,
                                                                                               jdouble, jdouble);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildWayBack(JNIEnv *, jclass, jlong,
                                                                                        jdouble, jdouble);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeBreaks(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeEnd(JNIEnv *, jclass, jlong, jdouble, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeTick(JNIEnv *, jclass, jlong, jdouble, jlong);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeSnapshot(JNIEnv *, jclass, jlong,
                                                                                           jdouble);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeTakeEvents(JNIEnv *, jclass, jlong);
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
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeFollowTrack(JNIEnv *, jclass, jlong, jint,
                                                                                     jfloatArray, jdouble, jdouble,
                                                                                     jboolean, jboolean);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeEntersAtNearest(JNIEnv *, jclass, jlong);
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeUpdate(JNIEnv *, jclass, jlong, jdouble,
                                                                                      jdouble, jdouble, jdouble,
                                                                                      jdouble, jdouble);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSetVoiceLocale(JNIEnv *, jclass, jlong,
                                                                                        jstring);
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildCreate(JNIEnv *, jclass);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildDestroy(JNIEnv *, jclass, jlong);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildOnPosition(JNIEnv *, jclass, jlong,
                                                                                           jdouble, jdouble, jdouble,
                                                                                           jboolean, jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildOnBuilt(JNIEnv *, jclass, jlong,
                                                                                        jdouble, jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildReset(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildRetry(JNIEnv *, jclass, jlong);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildCouldNot(JNIEnv *, jclass, jlong);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildNoMap(JNIEnv *, jclass, jlong);
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedCreate(JNIEnv *, jclass);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedDestroy(JNIEnv *, jclass, jlong);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedOnPosition(JNIEnv *, jclass, jlong,
                                                                                              jdouble, jdouble, jdouble,
                                                                                              jdouble, jdouble, jdouble,
                                                                                              jboolean);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedIsAsked(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedClose(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedReset(JNIEnv *, jclass, jlong);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedMutes(JNIEnv *, jclass, jlong, jint);
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeHandOverLine(JNIEnv *, jclass,
                                                                                             jfloatArray, jdouble,
                                                                                             jdouble, jdouble);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSetPaces(JNIEnv *, jclass, jlong, jstring,
                                                                                  jstring);
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_RouterNative_nativePace(JNIEnv *, jclass, jlong, jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSetOuting(JNIEnv *, jclass, jlong, jlong,
                                                                                   jdouble, jdouble, jdouble);
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRouteData(JNIEnv *, jclass, jlong);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeBuild(JNIEnv *, jclass, jlong, jint,
                                                                               jdoubleArray, jdoubleArray, jboolean,
                                                                               jdouble, jdouble, jboolean, jstring);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeClear(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativePutAside(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeDropAside(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeTakeBack(JNIEnv *, jclass, jlong);
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeArrivalSeconds(JNIEnv *, jclass, jlong,
                                                                                           jlong, jdouble, jdouble,
                                                                                           jdouble);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeWayTo(JNIEnv *, jclass, jlong,
                                                                                       jdouble);
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSeconds(JNIEnv *, jclass, jlong, jdouble,
                                                                                    jdouble);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeOuting(JNIEnv *, jclass, jlong,
                                                                                         jdouble);
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeSizes(JNIEnv *, jclass);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativePanelShow(JNIEnv *, jclass, jint, jboolean,
                                                                                      jboolean, jboolean, jboolean);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativePanel(JNIEnv *, jclass,
                                                                                          jdoubleArray);
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeMinimalPanel(JNIEnv *, jclass,
                                                                                                 jdoubleArray,
                                                                                                 jboolean);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeMinimalColor(JNIEnv *, jclass, jint, jint);
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeCards(JNIEnv *, jclass, jlong, jint,
                                                                                       jboolean);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeNotice(JNIEnv *, jclass, jintArray, jdouble,
                                                                                   jboolean, jboolean);
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeSpeedText(JNIEnv *, jclass, jdouble);
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_SidePanelNative_nativeArrivalText(JNIEnv *, jclass, jlong,
                                                                                           jint, jboolean);
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeCreate(JNIEnv *, jclass, jbyteArray);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeDestroy(JNIEnv *, jclass, jlong);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeSetUser(JNIEnv *, jclass, jlong, jdouble,
                                                                                    jdouble);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeSetCanLocate(JNIEnv *, jclass, jlong, jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeSetStartsAtUser(JNIEnv *, jclass, jlong,
                                                                                        jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeTap(JNIEnv *, jclass, jlong, jdouble, jdouble,
                                                                            jdouble, jbyteArray);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativePut(JNIEnv *, jclass, jlong, jbyteArray);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeAccept(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeRemove(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeBack(JNIEnv *, jclass, jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeWaitForUser(JNIEnv *, jclass, jlong, jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeStopWaiting(JNIEnv *, jclass, jlong);
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeTakeAwaited(JNIEnv *, jclass, jlong);
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeMakeRoute(JNIEnv *, jclass, jlong,
                                                                                        jboolean, jboolean);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeSetRoute(JNIEnv *, jclass, jlong, jbyteArray);
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeRoute(JNIEnv *, jclass, jlong, jboolean);
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeState(JNIEnv *, jclass, jlong);
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeLines(JNIEnv *, jclass, jlong);
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeOutline(JNIEnv *, jclass, jlong);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeIsAwaited(JNIEnv *, jclass, jlong, jint);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeSetLeg(JNIEnv *, jclass, jlong, jint,
                                                                                   jlong);
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeForgetLegs(JNIEnv *, jclass, jlong);
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouteEndsNative_nativeRows(JNIEnv *, jclass, jint,
                                                                                       jbyteArray, jbyteArray,
                                                                                       jboolean);
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouteEndsNative_nativeSet(JNIEnv *, jclass, jbyteArray,
                                                                                      jint, jint, jbyteArray,
                                                                                      jbyteArray);
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouteEndsNative_nativeReversed(JNIEnv *, jclass, jbyteArray,
                                                                                           jbyteArray);
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouteEndsNative_nativeIsSamePlace(JNIEnv *, jclass, jdouble,
                                                                                            jdouble, jdouble, jdouble);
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
using wearable::activity_journal::Fix;

// The objects a JNIEnv hands out, kept until the test ends.
struct Object
{
  std::vector<double> m_doubles;
  std::vector<float> m_floats;
  std::vector<jbyte> m_bytes;
  std::vector<jint> m_ints;
  std::string m_text;
};

class FakeJni
{
public:
  FakeJni()
  {
    m_table.NewDoubleArray = [](JNIEnv * env, jsize size)
    { return reinterpret_cast<jdoubleArray>(Self(env).New(size, 0, 0)); };
    m_table.NewFloatArray = [](JNIEnv * env, jsize size)
    { return reinterpret_cast<jfloatArray>(Self(env).New(0, size, 0)); };
    m_table.NewByteArray = [](JNIEnv * env, jsize size)
    { return reinterpret_cast<jbyteArray>(Self(env).New(0, 0, size)); };
    m_table.GetArrayLength = [](JNIEnv *, jarray array)
    {
      auto const & o = *reinterpret_cast<Object *>(array);
      return static_cast<jsize>(std::max({o.m_doubles.size(), o.m_floats.size(), o.m_bytes.size(), o.m_ints.size()}));
    };
    m_table.SetDoubleArrayRegion = [](JNIEnv *, jdoubleArray array, jsize start, jsize size, jdouble const * values)
    { std::copy(values, values + size, reinterpret_cast<Object *>(array)->m_doubles.begin() + start); };
    m_table.SetFloatArrayRegion = [](JNIEnv *, jfloatArray array, jsize start, jsize size, jfloat const * values)
    { std::copy(values, values + size, reinterpret_cast<Object *>(array)->m_floats.begin() + start); };
    m_table.SetByteArrayRegion = [](JNIEnv *, jbyteArray array, jsize start, jsize size, jbyte const * values)
    { std::copy(values, values + size, reinterpret_cast<Object *>(array)->m_bytes.begin() + start); };
    m_table.NewIntArray = [](JNIEnv * env, jsize size)
    {
      auto * object = Self(env).New(0, 0, 0);
      object->m_ints.resize(size);
      return reinterpret_cast<jintArray>(object);
    };
    m_table.SetIntArrayRegion = [](JNIEnv *, jintArray array, jsize start, jsize size, jint const * values)
    { std::copy(values, values + size, reinterpret_cast<Object *>(array)->m_ints.begin() + start); };
    m_table.GetIntArrayRegion = [](JNIEnv *, jintArray array, jsize start, jsize size, jint * values)
    {
      auto const & ints = reinterpret_cast<Object *>(array)->m_ints;
      std::copy(ints.begin() + start, ints.begin() + start + size, values);
    };
    m_table.GetDoubleArrayRegion = [](JNIEnv *, jdoubleArray array, jsize start, jsize size, jdouble * values)
    {
      auto const & doubles = reinterpret_cast<Object *>(array)->m_doubles;
      std::copy(doubles.begin() + start, doubles.begin() + start + size, values);
    };
    m_table.GetFloatArrayRegion = [](JNIEnv *, jfloatArray array, jsize start, jsize size, jfloat * values)
    {
      auto const & floats = reinterpret_cast<Object *>(array)->m_floats;
      std::copy(floats.begin() + start, floats.begin() + start + size, values);
    };
    m_table.GetByteArrayRegion = [](JNIEnv *, jbyteArray array, jsize start, jsize size, jbyte * values)
    {
      auto const & bytes = reinterpret_cast<Object *>(array)->m_bytes;
      std::copy(bytes.begin() + start, bytes.begin() + start + size, values);
    };
    m_table.NewStringUTF = [](JNIEnv * env, char const * text)
    {
      auto * object = Self(env).New(0, 0, 0);
      object->m_text = text;
      return reinterpret_cast<jstring>(object);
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
    auto * object = New(0, values.size(), 0);
    object->m_floats = values;
    return reinterpret_cast<jfloatArray>(object);
  }
  jintArray Ints(std::vector<jint> const & values)
  {
    auto * object = New(0, 0, 0);
    object->m_ints = values;
    return reinterpret_cast<jintArray>(object);
  }

  jbyteArray Bytes(std::vector<uint8_t> const & values)
  {
    auto * object = New(0, 0, values.size());
    std::copy(values.begin(), values.end(), object->m_bytes.begin());
    return reinterpret_cast<jbyteArray>(object);
  }

  jdoubleArray Doubles(std::vector<double> const & values)
  {
    auto * object = New(values.size(), 0, 0);
    object->m_doubles = values;
    return reinterpret_cast<jdoubleArray>(object);
  }

  static std::vector<jint> const & Ints(jintArray array) { return reinterpret_cast<Object *>(array)->m_ints; }
  static std::vector<double> const & Doubles(jdoubleArray array)
  {
    return reinterpret_cast<Object *>(array)->m_doubles;
  }
  static std::vector<float> const & Floats(jfloatArray array) { return reinterpret_cast<Object *>(array)->m_floats; }
  static std::vector<jbyte> const & Bytes(jbyteArray array) { return reinterpret_cast<Object *>(array)->m_bytes; }
  static std::string const & Text(jstring text) { return reinterpret_cast<Object *>(text)->m_text; }

private:
  // The env is the first member: its address is the fake's.
  static FakeJni & Self(JNIEnv * env) { return *reinterpret_cast<FakeJni *>(env); }

  Object * New(size_t doubles, size_t floats, size_t bytes)
  {
    m_objects.push_back(std::make_unique<Object>());
    m_objects.back()->m_doubles.resize(doubles);
    m_objects.back()->m_floats.resize(floats);
    m_objects.back()->m_bytes.resize(bytes);
    return m_objects.back().get();
  }

  JNIEnv m_env;
  JNINativeInterface_ m_table{};
  std::vector<std::unique_ptr<Object>> m_objects;
};

double constexpr kNaN = std::numeric_limits<double>::quiet_NaN();

std::optional<double> Known(double value)
{
  return std::isnan(value) ? std::nullopt : std::optional<double>(value);
}

// As Android's Location gives them: some values are Float.
double AsFloat(std::optional<double> const & value)
{
  return value ? static_cast<double>(static_cast<float>(*value)) : kNaN;
}

Line MakeLine(std::string const & key, std::vector<std::optional<double>> values, std::string const & text = {})
{
  Line line;
  line.m_key = key;
  line.m_values = std::move(values);
  line.m_text = text;
  return line;
}

Line Raw(std::string const & key, std::vector<double> const & values, std::optional<double> first = {})
{
  Line line;
  line.m_key = key;
  if (first)
    line.m_values.push_back(first);
  for (double const value : values)
    line.m_values.push_back(Known(value));
  return line;
}

// What the Wear OS bridge does not tell: the header's way of travel, auto-pause and distance filter, and the pauses'
// session seconds (it tells their wall times).
// Nor an estimated energy: the app shows Health Services' own (WorkoutSensors.kt).
Untold const kUntold = {{"energy"}, {{"header", {1, 2, 6}}, {"pause", {0, 1}}}};

// Read by SessionNative.WayBack's layout: the target 0 and 1, the breaks' count 2, their indices, the line.
std::optional<wearable::WayBack> ReadWayBack(std::vector<float> const & values)
{
  if (values.empty())
    return {};
  wearable::WayBack back;
  back.m_target = ms::LatLon(values[0], values[1]);
  size_t const line = 3 + static_cast<size_t>(values[2]);
  for (size_t i = 3; i < line; ++i)
    back.m_breaks.push_back(static_cast<size_t>(values[i]));
  for (size_t i = line; i + 1 < values.size(); i += 2)
    back.m_line.emplace_back(values[i], values[i + 1]);
  return back;
}

// The session's JNI functions as Workout.kt calls them; what they return read by SessionNative.kt's layout, and kept
// raw for the Kotlin tests.
class WearTarget : public Target
{
public:
  void Start(wearable::activity_journal::Header const & header, std::string const & path, double mono,
             int64_t wallMs) override
  {
    // RouteType.code: 0 on foot, 1 by bicycle.
    int const routeType = header.m_vehicle == routing::VehicleType::Bicycle ? 1 : 0;
    m_handle = Java_app_organicmaps_wear_core_SessionNative_nativeCreate(
        Env(), nullptr, static_cast<jint>(header.m_kind), routeType, header.m_autoPause, header.m_isFree,
        header.m_lapUnitMeters, header.m_distanceFilterMeters, m_jni.String(header.m_routeId), m_jni.String(path), mono,
        wallMs);
    m_plan = {header.m_distanceFilterMeters, false};
  }
  void Kill() override
  {
    Java_app_organicmaps_wear_core_SessionNative_nativeDestroy(Env(), nullptr, m_handle);
    m_handle = 0;
  }
  void Recover(std::string const & path, double mono, int64_t wallMs) override
  {
    m_handle =
        Java_app_organicmaps_wear_core_SessionNative_nativeRecover(Env(), nullptr, m_jni.String(path), mono, wallMs);
    TEST_NOT_EQUAL(m_handle, 0, (path));
  }
  void Fix(double mono, wearable::activity_journal::Fix const & fix) override
  {
    // Workout.kt tells the power plan with each position.
    Java_app_organicmaps_wear_core_SessionNative_nativePowerPlan(Env(), nullptr, m_handle, mono,
                                                                 m_plan.m_distanceFilterMeters, m_plan.m_isResting);
    Java_app_organicmaps_wear_core_SessionNative_nativeFix(
        Env(), nullptr, m_handle, mono, fix.m_lat, fix.m_lon, fix.m_altitude.value_or(kNaN),
        AsFloat(fix.m_horizontalAccuracy), AsFloat(fix.m_verticalAccuracy), AsFloat(fix.m_speed),
        AsFloat(fix.m_speedAccuracy), AsFloat(fix.m_course), fix.m_demAltitude.value_or(kNaN), false);
  }
  void HeartRate(double mono, double bpm) override
  {
    Java_app_organicmaps_wear_core_SessionNative_nativeHeartRate(Env(), nullptr, m_handle, mono, bpm);
  }
  void Pressure(double mono, double pascals) override
  {
    Java_app_organicmaps_wear_core_SessionNative_nativePressure(Env(), nullptr, m_handle, mono, pascals);
  }
  void Terrain(double mono, double lat, double lon, double meters) override
  {
    Java_app_organicmaps_wear_core_SessionNative_nativeTerrain(Env(), nullptr, m_handle, mono, lat, lon, meters);
  }
  void Plan(double mono, wearable::activity_journal::Plan const & plan) override
  {
    m_plan = plan;
    Java_app_organicmaps_wear_core_SessionNative_nativePowerPlan(Env(), nullptr, m_handle, mono,
                                                                 plan.m_distanceFilterMeters, plan.m_isResting);
  }
  void Motion(double mono, std::optional<bool> isStill) override
  {
    // SessionNative.motionCode: 1 still, 0 moving, -1 not known.
    Java_app_organicmaps_wear_core_SessionNative_nativeMotion(Env(), nullptr, m_handle, mono,
                                                              !isStill ? -1 : (*isStill ? 1 : 0));
  }
  void Progress(double mono, double passedMeters) override
  {
    Java_app_organicmaps_wear_core_SessionNative_nativeProgress(Env(), nullptr, m_handle, mono, passedMeters);
  }
  void SetPaused(double mono, bool paused) override
  {
    Java_app_organicmaps_wear_core_SessionNative_nativeSetPaused(Env(), nullptr, m_handle, mono, paused);
  }
  void Lap(double mono) override
  {
    Java_app_organicmaps_wear_core_SessionNative_nativeMarkLap(Env(), nullptr, m_handle, mono);
  }
  void Mark(double mono, double lat, double lon) override
  {
    Java_app_organicmaps_wear_core_SessionNative_nativeDropMark(Env(), nullptr, m_handle, mono, lat, lon);
  }
  void End(double mono, int64_t wallMs) override
  {
    Java_app_organicmaps_wear_core_SessionNative_nativeEnd(Env(), nullptr, m_handle, mono, wallMs);
  }
  void Tick(double mono, int64_t wallMs) override
  {
    Java_app_organicmaps_wear_core_SessionNative_nativeTick(Env(), nullptr, m_handle, mono, wallMs);
  }
  Line Snapshot(double seconds, double mono) override
  {
    auto const & s =
        FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeSnapshot(Env(), nullptr, m_handle, mono));
    if (static_cast<int64_t>(seconds) % 10 == 0)
      m_raw.push_back(Raw("snapshot", s, seconds));
    // SessionNative.Snapshot: STATE 0, MOVING_SECONDS 1, TOTAL_SECONDS 2, METERS 3, CURRENT_SPEED 4, AVERAGE_SPEED 5,
    // ALTITUDE 6, ASCENT 7, DESCENT 8, HEART_RATE 9, LAP_COUNT 10, POSITION_LOST 11, IS_MOVING 12,
    // SHOWN_MOVING_SECONDS 13; the core's order.
    TEST_EQUAL(s.size(), 14, ());
    return MakeLine("snapshot", {seconds, s[0], s[1], s[13], s[2], s[3], Known(s[4]), Known(s[5]), Known(s[6]),
                                 Known(s[7]), Known(s[8]), Known(s[9]), s[10], s[11], s[12]});
  }
  Lines TakeEvents() override
  {
    auto const & values =
        FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeTakeEvents(Env(), nullptr, m_handle));
    Lines lines;
    // SessionNative.EVENT_SIZE values each.
    for (size_t i = 0; i + 6 <= values.size(); i += 6)
    {
      std::vector<double> const event(values.begin() + i, values.begin() + i + 6);
      m_raw.push_back(Raw("event", event));
      lines.push_back(Raw("event", event));
    }
    return lines;
  }
  Lines Final() override
  {
    Lines lines;
    JNIEnv * env = Env();
    double const kind = Java_app_organicmaps_wear_core_SessionNative_nativeKind(env, nullptr, m_handle);
    double const isFree = Java_app_organicmaps_wear_core_SessionNative_nativeIsFree(env, nullptr, m_handle) ? 1 : 0;
    double const waits =
        Java_app_organicmaps_wear_core_SessionNative_nativeWaitsForRoute(env, nullptr, m_handle) ? 1 : 0;
    double const laps = Java_app_organicmaps_wear_core_SessionNative_nativeLapMeters(env, nullptr, m_handle);
    m_raw.push_back(Raw("header", {kind, isFree, waits, laps}));
    lines.push_back(MakeLine("header", {kind, std::nullopt, std::nullopt, isFree, waits, laps, std::nullopt}));
    auto routeId = FakeJni::Text(Java_app_organicmaps_wear_core_SessionNative_nativeRouteId(env, nullptr, m_handle));
    lines.push_back(MakeLine("route_id", {}, routeId.empty() ? "-" : routeId));
    m_raw.push_back(lines.back());

    // SessionNative.Summary: WALL_START .. MAX_HEART_RATE, then PAUSE_COUNT and the pauses' wall times, then the laps
    // by hand and their meters and seconds.
    auto const & m =
        FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeSummary(env, nullptr, m_handle));
    m_raw.push_back(Raw("summary", m));
    lines.push_back(
        MakeLine("summary", {m[0], m[1], m[2], m[3], m[4], Known(m[5]), Known(m[6]), Known(m[7]), Known(m[8])}));
    size_t at = 9;
    size_t const pauses = static_cast<size_t>(m[at++]);
    for (size_t i = 0; i < pauses; ++i, at += 2)
      lines.push_back(MakeLine("pause", {std::nullopt, std::nullopt, m[at], m[at + 1]}));
    size_t const hand = static_cast<size_t>(m[at++]);
    for (size_t i = 0; i < hand; ++i, at += 2)
      lines.push_back(MakeLine("hand_lap", {m[at], m[at + 1]}));
    TEST_EQUAL(at, m.size(), ());

    // SAMPLE_SIZE: moving seconds, meters, height, heart rate, wall time; TRACK_SIZE: lat, lon, height, wall time.
    auto const & samples =
        FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeSamples(env, nullptr, m_handle));
    for (size_t i = 0; i + 5 <= samples.size(); i += 5)
    {
      std::vector<double> const sample(samples.begin() + i, samples.begin() + i + 5);
      m_raw.push_back(Raw("sample", sample));
      lines.push_back(Raw("sample", sample));
    }
    auto const & track =
        FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeTrack(env, nullptr, m_handle, 0));
    // SessionNative.TRACK_SIZE.
    for (size_t i = 0; i + 5 <= track.size(); i += 5)
    {
      std::vector<double> const point(track.begin() + i, track.begin() + i + 5);
      m_raw.push_back(Raw("track", point));
      lines.push_back(Raw("track", point));
    }
    double const passed = Java_app_organicmaps_wear_core_SessionNative_nativePassedMeters(env, nullptr, m_handle);
    m_raw.push_back(Raw("passed", {passed}));
    lines.push_back(Raw("passed", {passed}));

    // SessionNative.MARK_SIZE values each.
    auto const & marks =
        FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeMarks(env, nullptr, m_handle));
    if (marks.empty())
      return lines;
    for (size_t i = 0; i + 4 <= marks.size(); i += 4)
    {
      m_raw.push_back(Raw("mark", {marks.begin() + i, marks.begin() + i + 4}));
      lines.push_back(m_raw.back());
    }
    auto const back = WayBackLines(static_cast<int>(marks.size() / 4),
                                   [&](wearable::BackSetting setting)
    {
      auto const & values = FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeBackChoices(
          env, nullptr, m_handle, static_cast<jint>(setting)));
      m_raw.push_back(Raw("back_choices", values, static_cast<double>(setting)));
      // SessionNative.BACK_CHOICE_SIZE values each.
      std::vector<wearable::BackChoice> choices;
      for (size_t i = 0; i + 2 <= values.size(); i += 2)
        choices.push_back({static_cast<int>(values[i]), static_cast<wearable::BackMode>(values[i + 1])});
      return choices;
    }, [&](wearable::BackChoice const & choice)
    {
      auto const & values = FakeJni::Floats(Java_app_organicmaps_wear_core_SessionNative_nativeWayBack(
          env, nullptr, m_handle, choice.m_mark, static_cast<jint>(choice.m_mode)));
      m_raw.push_back(Raw("way_back", {values.begin(), values.end()}));
      return ReadWayBack(values);
    });
    lines.insert(lines.end(), back.begin(), back.end());
    return lines;
  }

  ~WearTarget() override
  {
    if (m_handle)
      Java_app_organicmaps_wear_core_SessionNative_nativeDestroy(Env(), nullptr, m_handle);
  }

  // SessionNative.Outing: ID 0, MOVING_SECONDS 1, REST_SECONDS 2.
  wearable::RestRatio::Outing Outing(double mono) override
  {
    auto const & o =
        FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeOuting(Env(), nullptr, m_handle, mono));
    TEST_EQUAL(o.size(), 4, ());
    m_raw.push_back(Raw("outing", o));
    return {static_cast<int64_t>(o[0]), o[1], o[2], o[3]};
  }

  Lines const & GetRaw() const { return m_raw; }
  Lines & GetRaw() { return m_raw; }
  FakeJni & Jni() { return m_jni; }
  jlong Handle() const { return m_handle; }

private:
  JNIEnv * Env() { return m_jni.Env(); }

  FakeJni m_jni;
  jlong m_handle = 0;
  wearable::activity_journal::Plan m_plan;
  Lines m_raw;
};

std::string Hex(std::vector<jbyte> const & bytes)
{
  static char const kDigits[] = "0123456789abcdef";
  std::string text = "x";
  for (jbyte const byte : bytes)
  {
    auto const value = static_cast<uint8_t>(byte);
    text += kDigits[value >> 4];
    text += kDigits[value & 15];
  }
  return text;
}

template <typename T>
T Take(std::vector<jbyte> const & bytes, size_t & at)
{
  T value;
  std::memcpy(&value, bytes.data() + at, sizeof(T));
  at += sizeof(T);
  return value;
}

// The guidance of the router's JNI as Guide.kt calls it: the track followed from the user's first position, each
// position with the workout's outing before it (SessionNative.nativeOuting, RouterNative.nativeSetOuting), the wall's
// seconds, the accuracy, the speed and the course (Floats on Android, -1 unknown). The buffer read by
// NavigationState.read's layout into the core's "nav" and "arrival" lines; kept raw for the Kotlin test.
class RouterDrive
{
public:
  RouterDrive(FakeJni & jni, Lines & raw)
    : m_jni(jni)
    , m_raw(raw)
    , m_router(m_framework.GetDataSource())
    , m_handle(reinterpret_cast<jlong>(&m_router))
  {
    // As the app sets it for its spoken guidance before following.
    Java_app_organicmaps_wear_core_RouterNative_nativeSetVoiceLocale(m_jni.Env(), nullptr, m_handle,
                                                                     m_jni.String("en"));
  }

  void OnFix(double seconds, Fix const & fix, jlong session)
  {
    JNIEnv * env = m_jni.Env();
    if (!m_following)
    {
      std::vector<float> track;
      for (auto const & point : TrackWalkPoints())
      {
        auto const latLon = mercator::ToLatLon(point);
        track.insert(track.end(), {static_cast<float>(latLon.m_lat), static_cast<float>(latLon.m_lon)});
      }
      TEST_EQUAL(Java_app_organicmaps_wear_core_RouterNative_nativeFollowTrack(
                     env, nullptr, m_handle, 0, m_jni.Floats(track), fix.m_lat, fix.m_lon, false, false),
                 0, ());
      m_following = true;
    }
    auto const & outing = FakeJni::Doubles(
        Java_app_organicmaps_wear_core_SessionNative_nativeOuting(env, nullptr, session, kMonoStart + seconds));
    Java_app_organicmaps_wear_core_RouterNative_nativeSetOuting(env, nullptr, m_handle, static_cast<jlong>(outing[0]),
                                                                outing[1], outing[2], outing[3]);
    auto const & bytes = FakeJni::Bytes(Java_app_organicmaps_wear_core_RouterNative_nativeUpdate(
        env, nullptr, m_handle, seconds, fix.m_lat, fix.m_lon, AsFloat(fix.m_horizontalAccuracy),
        fix.m_speed ? AsFloat(fix.m_speed) : -1.0, fix.m_course ? AsFloat(fix.m_course) : -1.0));
    m_raw.push_back(MakeLine("nav", {seconds}, Hex(bytes)));
    size_t at = 0;
    auto const flags = Take<int32_t>(bytes, at);
    auto const notice = Take<int32_t>(bytes, at);
    at += 3 * sizeof(int32_t);
    double values[10];
    for (double & value : values)
      value = Take<double>(bytes, at);
    // The flags' bits: ON_ROUTE 0, FINISHED 1, STOP_REACHED 2, WRONG_WAY 3, SNAPPED 4, OFF_ROUTE 5, ON_APPROACH 6,
    // ROUTE_STARTED 7, REBUILDS 8, BRIEF 9, TURN_PANEL_DUE 10; then the meters to the turn, left, the seconds left,
    // the route's meters left, the completion, the shown point and course, the way back and its course, the panel's
    // meters to the route; the texts; the arrival with the rests last.
    std::vector<std::optional<double>> nav = {seconds, static_cast<double>(notice)};
    for (int bit = 0; bit < 11; ++bit)
      nav.push_back((flags >> bit) & 1 ? 1.0 : 0.0);
    for (int i : {0, 1, 2, 3, 4})
      nav.push_back(values[i]);
    nav.push_back(values[8]);
    nav.push_back(values[9]);
    m_lines.push_back(MakeLine("nav", nav));
    // The panel's way to the route: the way back once off it for sure, none on it.
    auto const metersToRoute = Take<double>(bytes, at);
    if ((flags >> 5) & 1)
      TEST_EQUAL(metersToRoute, values[8], (seconds));
    else
      TEST_EQUAL(std::isnan(metersToRoute), (flags & 1) != 0, (seconds));
    double arrival = 0;
    std::memcpy(&arrival, bytes.data() + bytes.size() - sizeof(double), sizeof(double));
    m_lines.push_back(MakeLine("arrival", {seconds, arrival}));
  }

  Lines Get(std::string const & key) const { return Select(m_lines, key); }

private:
  FakeJni & m_jni;
  Lines & m_raw;
  wearable::WearableFramework m_framework{{}};
  wear::WearRouter m_router;
  jlong m_handle;
  bool m_following = false;
  Lines m_lines;
};

UNIT_TEST(WearBridge_FixturesDrivenAsTheCore)
{
  auto const folder = RegenerationFolder();
  for (auto const & name : FixtureNames())
  {
    auto const expected = Parse(ReadFile(folder ? *folder + name + ".expected" : FixturePath(name, ".expected")));
    auto const contents =
        wearable::activity_journal::Read(folder ? *folder + name + ".journal" : FixturePath(name, ".journal"));
    TEST(contents, (name));
    auto const path = TempPath(name + ".journal");
    WearTarget target;
    // track_walk also through the router's JNI, as Guide.kt guides by each position after the workout took it.
    Lines navRaw;
    std::optional<RouterDrive> router;
    if (name == "track_walk")
      router.emplace(target.Jni(), navRaw);
    auto const lines = Drive(target, *contents, path, KillSeconds(expected), [&](double seconds, Fix const & fix)
    {
      if (router)
        router->OnFix(seconds, fix, target.Handle());
    });
    TEST_EQUAL(Compare(SessionLines(expected), lines, kUntold), "", (name));
    Lines raw = target.GetRaw();
    raw.insert(raw.end(), navRaw.begin(), navRaw.end());
    if (router)
    {
      TEST_EQUAL(Compare(Select(expected, "nav"), router->Get("nav")), "", (name));
      TEST_EQUAL(Compare(Select(expected, "arrival"), router->Get("arrival")), "", (name));
    }
    if (folder)
    {
      WriteFile(*folder + name + ".wear", "# " + name + ": what the Wear OS bridge's JNI functions returned for " +
                                              name + ".journal (wear_bridge_tests.cpp)\n" + ToText(raw));
    }
    else
    {
      TEST_EQUAL(Compare(Parse(ReadFile(FixturePath(name, ".wear"))), raw), "", (name, "the committed .wear"));
    }
    std::filesystem::remove(path);
  }
}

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

// Equal to the core's given the same floats, and passed back as floats.
void TestSameLine(std::vector<ms::LatLon> const & bridge, std::vector<ms::LatLon> const & core)
{
  TEST_EQUAL(bridge.size(), core.size(), ());
  for (size_t i = 0; i < std::min(bridge.size(), core.size()); ++i)
  {
    TEST_EQUAL(bridge[i].m_lat, static_cast<double>(static_cast<float>(core[i].m_lat)), (i));
    TEST_EQUAL(bridge[i].m_lon, static_cast<double>(static_cast<float>(core[i].m_lon)), (i));
  }
}

UNIT_TEST(WearBridge_HandOverAndResumeAreTheCore)
{
  FakeJni jni;
  auto const line = OutAndBack();
  ms::LatLon const user(46.62 + 300 / 111'320.0, 14.30);
  for (double const metersLeft : {-1.0, 900.0})
  {
    auto const bridge = FakeJni::Floats(Java_app_organicmaps_wear_core_RouterNative_nativeHandOverLine(
        jni.Env(), nullptr, jni.Floats(ToFloats(line)), metersLeft, user.m_lat, user.m_lon));
    TestSameLine(ToLatLons(bridge),
                 wearable::phone_route::GetHandOverLine(ToLatLons(ToFloats(line)), metersLeft, user));
  }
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
        TEST_EQUAL(values[2], static_cast<float>(core.m_start->m_lat), ());
        TEST_EQUAL(values[3], static_cast<float>(core.m_start->m_lon), ());
      }
      TEST_EQUAL(values[4] != 0, core.m_hasApproach, (byRoads, waits));
      TestSameLine(ToLatLons(values, 5), core.m_line);
    }
  }
}

// Past a stop 50 m aside and on: the question comes once, mutes what leads back, and goes as told.
UNIT_TEST(WearBridge_MissedStop)
{
  FakeJni jni;
  JNIEnv * env = jni.Env();
  using Notice = wearable::RouteFollower::Notice;
  jlong const handle = Java_app_organicmaps_wear_core_RouterNative_nativeMissedCreate(env, nullptr);
  auto const isAsked = [&]
  { return Java_app_organicmaps_wear_core_RouterNative_nativeMissedIsAsked(env, nullptr, handle) != 0; };
  auto const mutes = [&](Notice notice)
  {
    return Java_app_organicmaps_wear_core_RouterNative_nativeMissedMutes(env, nullptr, handle,
                                                                         static_cast<jint>(notice)) != 0;
  };
  double constexpr kLat = 46.62, kLon = 14.30, kNorth = 1 / 111'320.0;
  double constexpr kNan = std::numeric_limits<double>::quiet_NaN();
  auto const pass = [&](bool hasStop, bool hasWay)
  {
    size_t asked = 0;
    for (int meters = 0; meters <= 500; meters += 10)
      asked += Java_app_organicmaps_wear_core_RouterNative_nativeMissedOnPosition(
                   env, nullptr, handle, kLat + meters * kNorth, kLon, 5, hasStop ? kLat + 200 * kNorth : kNan,
                   hasStop ? kLon + 60 * kNorth : kNan, hasWay ? std::abs(200.0 - meters) + 50 : kNan, meters > 230)
                 ? 1
                 : 0;
    return asked;
  };
  TEST_EQUAL(pass(false /* hasStop */, false), 0, ());
  TEST_EQUAL(pass(true, false /* hasWay */), 0, ());
  TEST(!isAsked() && !mutes(Notice::OffRoute), ());
  TEST_EQUAL(pass(true, true), 1, ());
  TEST(isAsked() && mutes(Notice::OffRoute) && !mutes(Notice::Turn), ());
  Java_app_organicmaps_wear_core_RouterNative_nativeMissedClose(env, nullptr, handle);
  TEST(!isAsked() && mutes(Notice::BackOnRoute), ());
  Java_app_organicmaps_wear_core_RouterNative_nativeMissedReset(env, nullptr, handle);
  TEST_EQUAL(pass(true, true), 1, ());
  Java_app_organicmaps_wear_core_RouterNative_nativeMissedDestroy(env, nullptr, handle);
}

// The bridge passes the positions and the builds to wearable::RouteRebuild and its answers back unchanged.
UNIT_TEST(WearBridge_RebuildIsTheCore)
{
  FakeJni jni;
  JNIEnv * env = jni.Env();
  jlong const handle = Java_app_organicmaps_wear_core_RouterNative_nativeRebuildCreate(env, nullptr);
  wearable::RouteRebuild core;
  double const lat = 46.62, lon = 14.30, stepDegrees = 20 / 111'320.0;
  enum class Kind
  {
    Position,
    Built,
    Reset,
    Retry,
  };
  struct Step
  {
    Kind m_kind;
    double m_seconds;
    bool m_flag;
    bool m_hasMap = true;
  };
  // Off the route: a build; failed builds and their pauses; on again; a retry asked; a new route.
  std::vector<Step> steps;
  for (int i = 0; i < 6; ++i)
  {
    double const t = 100 + 200.0 * i;
    steps.push_back({Kind::Position, t, true});
    steps.push_back({Kind::Position, t + 1, true});
    steps.push_back({Kind::Built, t + 20, false});
    steps.push_back({Kind::Position, t + 25, true});
    steps.push_back({Kind::Position, t + 150, true});
  }
  steps.push_back({Kind::Position, 1400, false});
  steps.push_back({Kind::Retry, 1401, false});
  steps.push_back({Kind::Position, 1402, true});
  steps.push_back({Kind::Built, 1410, true});
  steps.push_back({Kind::Reset, 1411, false});
  steps.push_back({Kind::Position, 1412, true});
  // Out of the maps (run G1): told at once as no map; on a map again, a build at once.
  steps.push_back({Kind::Built, 1420, false});
  steps.push_back({Kind::Position, 1500, true, false});
  steps.push_back({Kind::Position, 1630, true, false});
  steps.push_back({Kind::Retry, 1631, false});
  steps.push_back({Kind::Position, 1632, true, false});
  steps.push_back({Kind::Built, 1633, false});
  steps.push_back({Kind::Position, 1634, true, false});
  steps.push_back({Kind::Position, 1700, true, true});
  size_t moved = 0;
  for (auto const & step : steps)
  {
    switch (step.m_kind)
    {
    case Kind::Position:
    {
      ++moved;
      double const north = lat + stepDegrees * static_cast<double>(moved);
      auto const action = Java_app_organicmaps_wear_core_RouterNative_nativeRebuildOnPosition(
          env, nullptr, handle, step.m_seconds, north, lon, step.m_flag, step.m_hasMap);
      TEST_EQUAL(action,
                 static_cast<jint>(core.OnPosition(step.m_seconds, ms::LatLon(north, lon), step.m_flag, step.m_hasMap)),
                 (step.m_seconds));
      TEST_EQUAL(Java_app_organicmaps_wear_core_RouterNative_nativeRebuildNoMap(env, nullptr, handle) != 0,
                 core.GetReason() == wearable::RouteRebuild::Reason::NoMap, (step.m_seconds));
      break;
    }
    case Kind::Built:
      Java_app_organicmaps_wear_core_RouterNative_nativeRebuildOnBuilt(env, nullptr, handle, step.m_seconds,
                                                                       step.m_flag);
      core.OnBuilt(step.m_seconds, step.m_flag);
      break;
    case Kind::Reset:
      Java_app_organicmaps_wear_core_RouterNative_nativeRebuildReset(env, nullptr, handle);
      core.Reset();
      break;
    case Kind::Retry:
      Java_app_organicmaps_wear_core_RouterNative_nativeRebuildRetry(env, nullptr, handle);
      core.Retry();
      break;
    }
    TEST_EQUAL(Java_app_organicmaps_wear_core_RouterNative_nativeRebuildCouldNot(env, nullptr, handle) != 0,
               core.CouldNotRebuild(), (step.m_seconds));
  }
  Java_app_organicmaps_wear_core_RouterNative_nativeRebuildDestroy(env, nullptr, handle);
}
// The rests through the JNI as Guide.kt and RouterThread.kt call them: the outing of the session's journaled state,
// learned for the way of travel followed only, kept in the pace's text and read back, the arrival at the buffer's end.
UNIT_TEST(WearBridge_RestsAreTheCore)
{
  FakeJni jni;
  JNIEnv * env = jni.Env();
  wearable::WearableFramework framework({});
  wear::WearRouter router(framework.GetDataSource());
  auto const handle = reinterpret_cast<jlong>(&router);

  wearable::RestRatio foot;
  foot.SetOuting({1, 3 * 3600, 2400});
  foot.SetOuting({2, 0, 0});
  auto const footText = wearable::ToKeptText({}, foot);
  Java_app_organicmaps_wear_core_RouterNative_nativeSetPaces(env, nullptr, handle, jni.String(footText),
                                                             jni.String(""));
  TEST_EQUAL(FakeJni::Text(Java_app_organicmaps_wear_core_RouterNative_nativePace(env, nullptr, handle, false)),
             footText, ());

  // A ride along a track: its outing teaches the rides' rests, not the walks'.
  std::vector<float> track;
  for (auto const & point : TrackWalkPoints())
  {
    auto const latLon = mercator::ToLatLon(point);
    track.insert(track.end(), {static_cast<float>(latLon.m_lat), static_cast<float>(latLon.m_lon)});
  }
  TEST_EQUAL(Java_app_organicmaps_wear_core_RouterNative_nativeFollowTrack(env, nullptr, handle, 1, jni.Floats(track),
                                                                           track[0], track[1], false, false),
             0, ());
  // The planned arrival, last in the route's data (RouteData.read): the route's time with a first ride's rests.
  auto const planned = [&]
  {
    auto const & bytes =
        FakeJni::Bytes(Java_app_organicmaps_wear_core_RouterNative_nativeRouteData(env, nullptr, handle));
    double value = 0;
    std::memcpy(&value, bytes.data() + bytes.size() - sizeof(double), sizeof(double));
    return value;
  };
  double const routeSeconds = Java_app_organicmaps_wear_core_RouterNative_nativeSeconds(env, nullptr, handle, 0, 1e9);
  TEST_GREATER(routeSeconds, 0, ());
  TEST_ALMOST_EQUAL_ABS(planned(), routeSeconds * (1 + wearable::RestRatio::kPrior), 1e-6, ("a first ride"));

  // The outing of a session, as Workout.kt reads it: an hour's ride, a stop of 10 min.
  auto const session = Java_app_organicmaps_wear_core_SessionNative_nativeCreate(
      env, nullptr, 2 /* ride */, 1 /* bicycle */, true, false, 0, 5, jni.String(""), jni.String(""), 0,
      1'766'000'000'000);
  for (double t = 0; t < 1800; t += 1)
  {
    auto const latLon = mercator::ToLatLon(mercator::FromLatLon(46.62, 14.30) + m2::PointD(t * 5e-5, 0));
    Java_app_organicmaps_wear_core_SessionNative_nativeFix(env, nullptr, session, t, latLon.m_lat, latLon.m_lon, kNaN,
                                                           5, kNaN, 5, 0.3, kNaN, kNaN, false);
  }
  Java_app_organicmaps_wear_core_SessionNative_nativeSetPaused(env, nullptr, session, 1800, true);
  Java_app_organicmaps_wear_core_SessionNative_nativeSetPaused(env, nullptr, session, 2400, false);
  auto const outing =
      FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeOuting(env, nullptr, session, 2400));
  auto const core = wearable::RestRatio::GetOuting(*reinterpret_cast<wearable::WorkoutSession *>(session), 2400);
  TEST_EQUAL(outing.size(), 4, ());
  TEST_EQUAL(static_cast<int64_t>(outing[0]), core.m_id, ());
  TEST_EQUAL(outing[1], core.m_movingSeconds, ());
  TEST_EQUAL(outing[2], core.m_restSeconds, ());
  TEST_EQUAL(outing[3], core.m_doneMeters, ());
  TEST_EQUAL(core.m_restSeconds, 600.0, ());
  Java_app_organicmaps_wear_core_SessionNative_nativeDestroy(env, nullptr, session);

  Java_app_organicmaps_wear_core_RouterNative_nativeSetOuting(env, nullptr, handle, core.m_id, core.m_movingSeconds,
                                                              core.m_restSeconds, core.m_doneMeters);
  wearable::RestRatio rides;
  rides.SetOuting(core);
  TEST_ALMOST_EQUAL_ABS(planned(), routeSeconds * (1 + rides.Get()), 1e-6, ());
  auto const & way =
      FakeJni::Doubles(Java_app_organicmaps_wear_core_RouterNative_nativeWayTo(env, nullptr, handle, 500));
  TEST_EQUAL(way.size(), 2, ());
  TEST_EQUAL(way[0], 500, ());
  TEST_ALMOST_EQUAL_ABS(
      way[1],
      Java_app_organicmaps_wear_core_RouterNative_nativeSeconds(env, nullptr, handle, 0, 500) * (1 + rides.Get()), 1e-9,
      ());
  TEST_EQUAL(FakeJni::Text(Java_app_organicmaps_wear_core_RouterNative_nativePace(env, nullptr, handle, true)),
             wearable::ToKeptText({}, rides), ());
  TEST_EQUAL(FakeJni::Text(Java_app_organicmaps_wear_core_RouterNative_nativePace(env, nullptr, handle, false)),
             footText, ("the walks' rests untouched"));

  // The guidance's arrival, last in its buffer: the moving time left with the rides' rests.
  auto const & bytes = FakeJni::Bytes(Java_app_organicmaps_wear_core_RouterNative_nativeUpdate(
      env, nullptr, handle, 100, track[0], track[1], 5, 5, -1));
  // The flags, the notice, the turns and the exit; the meters to the turn and left; the seconds left.
  size_t at = 5 * sizeof(int32_t) + 2 * sizeof(double);
  double const leftSeconds = Take<double>(bytes, at);
  double arrival = 0;
  std::memcpy(&arrival, bytes.data() + bytes.size() - sizeof(double), sizeof(double));
  TEST_GREATER(leftSeconds, 0, ());
  TEST_ALMOST_EQUAL_ABS(arrival, leftSeconds * (1 + rides.Get()), 1e-6, ());
  // Paused: 5 min more of rest, no position; the arrival counts it (Guide.kt's tick while paused).
  auto paused = core;
  paused.m_restSeconds += 300;
  rides.SetOuting(paused);
  TEST_ALMOST_EQUAL_ABS(
      Java_app_organicmaps_wear_core_RouterNative_nativeArrivalSeconds(
          env, nullptr, handle, paused.m_id, paused.m_movingSeconds, paused.m_restSeconds, paused.m_doneMeters),
      leftSeconds * (1 + rides.Get()), 1e-6, ());
}
// A route planned is the way again, guided as before, when another asked for in its place does not come: as
// Navigator.kt calls the router. Planned with the ruler, which needs no map; by the roads none is found without one.
UNIT_TEST(WearBridge_PlannedRouteIsBackWhenAnotherIsNotBuilt)
{
  FakeJni jni;
  JNIEnv * env = jni.Env();
  wearable::WearableFramework framework({});
  wear::WearRouter router(framework.GetDataSource());
  auto const handle = reinterpret_cast<jlong>(&router);
  double constexpr kLat = 46.62;
  double constexpr kLon = 14.30;
  int constexpr kFoot = 0;
  int constexpr kRuler = 4;
  // From the user to the finish this far east, through the stops.
  auto const build = [&](int type, std::vector<double> const & east)
  {
    std::vector<double> lats = {kLat};
    std::vector<double> lons = {kLon};
    for (double const lon : east)
    {
      lats.push_back(kLat);
      lons.push_back(kLon + lon);
    }
    return Java_app_organicmaps_wear_core_RouterNative_nativeBuild(
        env, nullptr, handle, type, jni.Doubles(lats), jni.Doubles(lons), false, 0, 0, false, jni.String(""));
  };
  auto const data = [&]
  { return FakeJni::Bytes(Java_app_organicmaps_wear_core_RouterNative_nativeRouteData(env, nullptr, handle)); };
  auto const putAside = [&] { Java_app_organicmaps_wear_core_RouterNative_nativePutAside(env, nullptr, handle); };
  auto const takeBack = [&] { Java_app_organicmaps_wear_core_RouterNative_nativeTakeBack(env, nullptr, handle); };

  // None planned before: none is back.
  putAside();
  TEST_NOT_EQUAL(build(kFoot, {0.02}), 0, ());
  takeBack();
  TEST(data().empty(), ());

  TEST_EQUAL(build(kRuler, {0.01}), 0, ());
  auto const planned = data();
  TEST(!planned.empty(), ());

  // Another finish, then a stop added: no way to them.
  for (auto const & east : {std::vector<double>{0.02}, std::vector<double>{0.005, 0.01}})
  {
    putAside();
    TEST(data().empty(), ("Not taken for the new one's"));
    TEST_NOT_EQUAL(build(kFoot, east), 0, ());
    takeBack();
    TEST(data() == planned, (east));
  }

  // Given up by the user as it was already built; and one asked for before the last was shown.
  putAside();
  TEST_EQUAL(build(kRuler, {0.03}), 0, ());
  putAside();
  TEST_EQUAL(build(kRuler, {0.04}), 0, ());
  TEST(data() != planned, ());
  takeBack();
  TEST(data() == planned, ());

  // Start guides along it.
  auto const & state = FakeJni::Bytes(Java_app_organicmaps_wear_core_RouterNative_nativeUpdate(
      env, nullptr, handle, 100, kLat, kLon + 0.005, 5, 5, -1));
  size_t at = 5 * sizeof(int32_t) + sizeof(double);
  double const left = Take<double>(state, at);
  TEST_ALMOST_EQUAL_ABS(left, 382.0, 5.0, ("Half of its way"));

  // On the way another one not found leaves it followed, without being put aside.
  TEST_NOT_EQUAL(build(kFoot, {0.02}), 0, ());
  TEST(data() == planned, ());

  // The new one is there: it is the route planned now.
  putAside();
  TEST_EQUAL(build(kRuler, {0.03}), 0, ());
  Java_app_organicmaps_wear_core_RouterNative_nativeDropAside(env, nullptr, handle);
  auto const next = data();
  takeBack();
  TEST(data() == next, ());

  // Dropped by the user: none is back.
  putAside();
  Java_app_organicmaps_wear_core_RouterNative_nativeClear(env, nullptr, handle);
  takeBack();
  TEST(data().empty(), ());
}

// Back asked for on the way and not built: the guidance is as if it was never asked, with what was said.
UNIT_TEST(WearBridge_FollowedRouteGoesOnWhenAnotherIsNotBuilt)
{
  FakeJni jni;
  JNIEnv * env = jni.Env();
  wearable::WearableFramework framework({});
  float constexpr kLat = 46.62f;
  float constexpr kLon = 14.30f;
  int constexpr kFoot = 0;
  int constexpr kRuler = 4;
  auto const build = [&](jlong handle, int type, std::vector<double> const & lats, std::vector<double> const & lons)
  {
    return Java_app_organicmaps_wear_core_RouterNative_nativeBuild(
        env, nullptr, handle, type, jni.Doubles(lats), jni.Doubles(lons), false, 0, 0, false, jni.String(""));
  };
  enum class Asked
  {
    Never,
    NotFound,
    GivenUp
  };
  // East, then north, along a track; asked for on both sides of the turn and right before it.
  auto const walk = [&](Asked asked)
  {
    wear::WearRouter router(framework.GetDataSource());
    auto const handle = reinterpret_cast<jlong>(&router);
    router.SetVoiceLocale("en");
    std::vector<float> const track = {kLat, kLon, kLat, kLon + 0.01f, kLat + 0.005f, kLon + 0.01f};
    TEST_EQUAL(Java_app_organicmaps_wear_core_RouterNative_nativeFollowTrack(
                   env, nullptr, handle, kFoot, jni.Floats(track), kLat, kLon, false, true),
               0, ());
    std::vector<std::vector<jbyte>> states;
    for (int i = 0; i <= 150; ++i)
    {
      double const lat = kLat + std::max(i - 100, 0) * 0.0001;
      double const lon = kLon + std::min(i, 100) * 0.0001;
      states.push_back(FakeJni::Bytes(Java_app_organicmaps_wear_core_RouterNative_nativeUpdate(
          env, nullptr, handle, 100 + i * 6, lat, lon, 5, 1.3, i < 100 ? 90 : 0)));
      if (asked == Asked::Never || (i != 25 && i != 98 && i != 120))
        continue;
      Java_app_organicmaps_wear_core_RouterNative_nativePutAside(env, nullptr, handle);
      if (asked == Asked::NotFound)
        TEST_NOT_EQUAL(build(handle, kFoot, {lat, kLat}, {lon, kLon}), 0, ());
      else
        TEST_EQUAL(build(handle, kRuler, {lat, kLat}, {lon, kLon}), 0, ());
      Java_app_organicmaps_wear_core_RouterNative_nativeTakeBack(env, nullptr, handle);
    }
    return states;
  };
  auto const expected = walk(Asked::Never);
  size_t at = 0;
  TEST(Take<int32_t>(expected.back(), at) & (1 << 1), ("Finished"));
  for (auto const asked : {Asked::NotFound, Asked::GivenUp})
  {
    auto const states = walk(asked);
    for (size_t i = 0; i < expected.size(); ++i)
      TEST(states[i] == expected[i], (static_cast<int>(asked), i));
  }
}

// The barometer's pressure asks for the terrain under the user, as Workout.kt reads it before each position.
UNIT_TEST(WearBridge_WantsTerrainIsTheCore)
{
  FakeJni jni;
  JNIEnv * env = jni.Env();
  auto const session = Java_app_organicmaps_wear_core_SessionNative_nativeCreate(
      env, nullptr, 0 /* walk */, 0 /* on foot */, true, true, 0, 5, jni.String(""), jni.String(""), 0,
      1'766'000'000'000);
  TEST(!Java_app_organicmaps_wear_core_SessionNative_nativeWantsTerrain(env, nullptr, session, 0), ());
  Java_app_organicmaps_wear_core_SessionNative_nativePressure(env, nullptr, session, 1, 95'000);
  TEST(Java_app_organicmaps_wear_core_SessionNative_nativeWantsTerrain(env, nullptr, session, 1), ());
  TEST(!Java_app_organicmaps_wear_core_SessionNative_nativeWantsTerrain(env, nullptr, session,
                                                                        2 + wearable::Barometer::kStaleSeconds),
       ("The barometer stopped"));
  Java_app_organicmaps_wear_core_SessionNative_nativeDestroy(env, nullptr, session);
}

// Review 9 P1-3: where a far trail is entered is chosen before any approach is built. Marienpilgerweg from a park
// in Klagenfurt (its longest line, 63.6 km, starts 70 km away; another of its lines passes 190 m off), on a router
// without the countries to route over: no approach can be built, yet the trail is entered at its nearest point, not
// started at the user as if its start were there.
UNIT_TEST(WearBridge_FarTrailEnteredWhenItsApproachFails)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  wearable::WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  m2::PointD const park = mercator::FromLatLon(46.6215, 14.2990);
  wearable::RouteBuilder builder(framework.GetDataSource());
  builder.SetCountries({name});
  std::optional<FeatureID> trail;
  for (auto const & found : builder.FindTrails(park, 3000, 40))
    if (found.m_name == "Marienpilgerweg")
      trail = found.m_relation;
  TEST(trail, ());

  wear::WearRouter router(framework.GetDataSource());
  TEST_EQUAL(router.FollowTrail(wear::RouteType::Pedestrian, name, trail->m_index, park, {}, false),
             routing::RouterResultCode::NoError, ());
  TEST(router.EntersAtNearest(), ());
  double const nearestSeconds = router.GetSeconds(0, 1e9);
  TEST_EQUAL(
      router.FollowTrail(wear::RouteType::Pedestrian, name, trail->m_index, park, {}, false, true /* fromStart */),
      routing::RouterResultCode::NoError, ());
  TEST(!router.EntersAtNearest(), ("From the start"));
  // The line passing the park the way with more of it ahead, 21.4 km on the map of 2025, not the 63.6 km line.
  TEST_LESS(nearestSeconds, router.GetSeconds(0, 1e9) / 2, ());
}

// Review 9 P1-4: killed 500 m into the approach to a trailhead 6 km away, the user passing 1 km from the trail. Its
// kept line taken up from its first point goes there, as before the kill; chosen anew it would be entered elsewhere.
UNIT_TEST(WearBridge_KilledOnTheApproachKeepsTheStart)
{
  FakeJni jni;
  JNIEnv * env = jni.Env();
  wearable::WearableFramework framework({});
  wear::WearRouter router(framework.GetDataSource());
  auto const handle = reinterpret_cast<jlong>(&router);

  ms::LatLon const start(46.62, 14.30);
  auto const at = [&](double north, double east)
  { return ms::LatLon(start.m_lat + north / 111'200, start.m_lon + east / 76'400); };
  std::vector<float> line;
  for (int i = 0; i <= 20; ++i)
    for (auto const point = at(1000.0 * i, 0); double const value : {point.m_lat, point.m_lon})
      line.push_back(static_cast<float>(value));
  auto const user = at(5500, 1000);

  auto const course = FakeJni::Floats(Java_app_organicmaps_wear_core_SessionNative_nativeResumeCourse(
      env, nullptr, jni.Floats(line), false, true /* waitsForRoute */, 0, user.m_lat, user.m_lon));
  TEST_EQUAL(course[4], 1, ("with the approach"));
  std::vector<float> const kept(course.begin() + 5, course.end());
  TEST_EQUAL(kept, line, ());

  auto const follow = [&](bool fromStart)
  {
    TEST_EQUAL(Java_app_organicmaps_wear_core_RouterNative_nativeFollowTrack(env, nullptr, handle, 0, jni.Floats(kept),
                                                                             user.m_lat, user.m_lon, true, fromStart),
               0, ());
    return Java_app_organicmaps_wear_core_RouterNative_nativeEntersAtNearest(env, nullptr, handle);
  };
  TEST(!follow(true), ("as both watches take a recovered line up"));
  TEST(follow(false), ("chosen anew"));
}

// The marks and the way back through the bridge: the same spot is the same mark, none once ended; the router follows
// the line with its break, tells it, and asks for a new way beside it without an off-route notice.
UNIT_TEST(WearBridge_WayBackIsFollowed)
{
  WearTarget target;
  wearable::activity_journal::Header header;
  header.m_isFree = true;
  header.m_distanceFilterMeters = 5;
  target.Start(header, "", kMonoStart, 1'766'000'000'000);
  FakeJni & jni = target.Jni();
  JNIEnv * env = jni.Env();
  double constexpr kNorth = 1 / 111'320.0;
  double const east = 1 / (111'320.0 * std::cos(46.62 * M_PI / 180));
  auto const at = [&](double e, double n) { return ms::LatLon(46.62 + n * kNorth, 14.30 + e * east); };
  double mono = kMonoStart;
  auto const fix = [&](double e, double n)
  {
    wearable::activity_journal::Fix f;
    f.m_lat = at(e, n).m_lat;
    f.m_lon = at(e, n).m_lon;
    f.m_horizontalAccuracy = 5;
    f.m_speed = 1.4;
    target.Fix(mono, f);
    target.Tick(mono, 1'766'000'000'000 + std::llround((mono - kMonoStart) * 1000));
  };
  auto const drop = [&](double e, double n)
  {
    return FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeDropMark(
        env, nullptr, target.Handle(), mono, at(e, n).m_lat, at(e, n).m_lon));
  };
  for (double n = 0; n <= 420; n += 1.4, ++mono)
    fix(0, n);
  auto const first = drop(0, 420);
  TEST_EQUAL(first.size(), 6, ());
  TEST_EQUAL(first[0], 1, ());
  TEST_EQUAL(first[4], 1, ("new"));
  TEST_EQUAL(first[5], 0, ("not waiting"));
  auto const same = drop(8, 424);
  TEST_EQUAL(std::vector<double>(same.begin(), same.begin() + 4), std::vector<double>(first.begin(), first.begin() + 4),
             ());
  TEST_EQUAL(same[4], 0, ("the same spot"));
  // The mark to tell and the one waiting; its time from the notice that tells it.
  using wearable::screen::Notice;
  auto const toTell = [&]
  {
    return FakeJni::Doubles(
        Java_app_organicmaps_wear_core_SessionNative_nativeMarksToTell(env, nullptr, target.Handle()));
  };
  auto const onNotice = [&](double seconds, Notice notice)
  {
    return Java_app_organicmaps_wear_core_SessionNative_nativeOnNotice(env, nullptr, target.Handle(), mono + seconds,
                                                                       static_cast<jint>(notice));
  };
  TEST_EQUAL(toTell(), (std::vector<double>{1, 0}), ());
  TEST(std::isnan(onNotice(0, Notice::PositionLost)), ("Of no mark: none waits"));
  TEST_EQUAL(onNotice(1, Notice::Mark), wearable::WorkoutSession::kMarkToldSeconds, ());
  TEST(std::isnan(onNotice(1 + wearable::WorkoutSession::kMarkToldSeconds, Notice::Mark)), ());
  TEST_EQUAL(toTell(), (std::vector<double>{0, 0}), ());
  // Lost for five minutes, then 400 m to the east.
  mono += 300;
  // With no position to give, the mark waits for the next one.
  double constexpr kNone = std::numeric_limits<double>::quiet_NaN();
  auto const waiting = FakeJni::Doubles(
      Java_app_organicmaps_wear_core_SessionNative_nativeDropMark(env, nullptr, target.Handle(), mono, kNone, kNone));
  TEST_EQUAL(waiting.size(), 6, ());
  TEST(waiting[0] == 2 && waiting[4] == 1 && waiting[5] == 1, (waiting));
  TEST_EQUAL(toTell(), (std::vector<double>{2, 2}), ());
  for (double n = 420; n <= 840; n += 1.4, ++mono)
    fix(400, n);
  auto const marks =
      FakeJni::Doubles(Java_app_organicmaps_wear_core_SessionNative_nativeMarks(env, nullptr, target.Handle()));
  TEST_EQUAL(marks.size(), 8, ());
  TEST_ALMOST_EQUAL_ABS(marks[6], at(400, 420).m_lon, 1e-6, ());

  auto const back = ReadWayBack(
      FakeJni::Floats(Java_app_organicmaps_wear_core_SessionNative_nativeWayBack(env, nullptr, target.Handle(), 0, 0)));
  TEST(back, ());
  TEST_EQUAL(back->m_breaks.size(), 1, ());

  wearable::WearableFramework framework({});
  wear::WearRouter router(framework.GetDataSource());
  auto const handle = reinterpret_cast<jlong>(&router);
  std::vector<float> line;
  for (auto const & point : back->m_line)
    line.insert(line.end(), {static_cast<float>(point.m_lat), static_cast<float>(point.m_lon)});
  Java_app_organicmaps_wear_core_RouterNative_nativeSetVoiceLocale(env, nullptr, handle, jni.String("en"));
  auto const user = at(400, 840);
  TEST_EQUAL(Java_app_organicmaps_wear_core_RouterNative_nativeFollowWayBack(
                 env, nullptr, handle, 0, jni.Floats(line), jni.Ints({static_cast<jint>(back->m_breaks[0])}),
                 user.m_lat, user.m_lon),
             0, ());
  auto const breaks = FakeJni::Doubles(Java_app_organicmaps_wear_core_RouterNative_nativeBreaks(env, nullptr, handle));
  TEST_EQUAL(breaks.size(), 2, ());
  TEST_ALMOST_EQUAL_ABS(breaks[0], 420.0, 5.0, ());
  TEST_ALMOST_EQUAL_ABS(breaks[1], 820.0, 5.0, ());

  // Down the track, then over the break 100 m south of its straight line.
  int rebuilds = 0, inBreak = 0, offRoute = 0;
  double seconds = 0;
  auto const go = [&](ms::LatLon const & p, double course)
  {
    auto const & bytes = FakeJni::Bytes(Java_app_organicmaps_wear_core_RouterNative_nativeUpdate(
        env, nullptr, handle, seconds++, p.m_lat, p.m_lon, 5, 1.4, course));
    size_t offset = 0;
    auto const flags = Take<int32_t>(bytes, offset);
    auto const notice = static_cast<wearable::RouteFollower::Notice>(Take<int32_t>(bytes, offset));
    TEST_NOT_EQUAL(notice, wearable::RouteFollower::Notice::OffRoute, (seconds));
    // NavigationState's OFF_ROUTE 5, REBUILDS 8 and IN_BREAK 12.
    offRoute += (flags >> 5) & 1;
    rebuilds += (flags >> 8) & 1;
    inBreak += (flags >> 12) & 1;
    TEST(((flags >> 8) & 1) == 0 || ((flags >> 12) & 1) == 1, ("Rebuilt in the break only"));
  };
  for (double n = 840; n >= 320; n -= 1.4)
    go(at(400, n), 180);
  for (double e = 400; e >= 30; e -= 1.4)
    go(at(e, 320), 270);
  TEST_GREATER(rebuilds, 0, ());
  TEST_GREATER(inBreak, 0, ());
  TEST_EQUAL(offRoute, 0, ("Not shown in the break"));
  // Straight from here, within 60 m of the break's end is not: 104 m away, none without a map, the kept way stays.
  TEST_NOT_EQUAL(Java_app_organicmaps_wear_core_RouterNative_nativeRebuildWayBack(env, nullptr, handle,
                                                                                  at(30, 320).m_lat, at(30, 320).m_lon),
                 0, ());
  TEST_EQUAL(FakeJni::Doubles(Java_app_organicmaps_wear_core_RouterNative_nativeBreaks(env, nullptr, handle)), breaks,
             ());

  // Killed at its beginning: the line and the breaks as the app saves them give the same way back.
  auto const & route =
      FakeJni::Bytes(Java_app_organicmaps_wear_core_RouterNative_nativeRouteData(env, nullptr, handle));
  size_t offset = 0;
  std::vector<float> saved(static_cast<size_t>(Take<int32_t>(route, offset)) * 2);
  for (auto & value : saved)
    value = Take<float>(route, offset);
  auto const resumed = ReadWayBack(FakeJni::Floats(Java_app_organicmaps_wear_core_SessionNative_nativeResumeWayBack(
      env, nullptr, jni.Floats(saved), jni.Doubles(breaks), 0, user.m_lat, user.m_lon)));
  TEST(resumed, ());
  TEST_EQUAL(resumed->m_breaks.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(resumed->m_target.m_lat, back->m_target.m_lat, 1e-4, ());
  TEST_ALMOST_EQUAL_ABS(resumed->m_target.m_lon, back->m_target.m_lon, 1e-4, ());

  target.End(mono, 1'766'000'000'000 + std::llround((mono - kMonoStart) * 1000));
  TEST(drop(400, 700).empty(), ("Ended"));
}

// Wear OS run 3, note A: a walker's turn where the track doubles back reaches the watch as the U-turn, its text too.
UNIT_TEST(WearBridge_WalkersUTurn)
{
  wearable::WearableFramework framework({});
  wear::WearRouter router(framework.GetDataSource());
  router.SetVoiceLocale("en");
  auto const at = [](double north) { return mercator::FromLatLon(46.62 + north / 111'200, 14.30); };
  TEST_EQUAL(router.FollowTrack(wear::RouteType::Pedestrian, {at(0), at(500), at(0)}, at(0), false),
             routing::RouterResultCode::NoError, ());
  location::GpsInfo info;
  info.m_horizontalAccuracy = 5;
  auto const update = [&](double north, double time)
  {
    auto const latLon = mercator::ToLatLon(at(north));
    info.m_latitude = latLon.m_lat;
    info.m_longitude = latLon.m_lon;
    info.m_timestamp = time;
    return router.Update(info);
  };
  update(480, 0);
  auto const bytes = update(490, 7);
  // The flags, the notice, the turn (NavigationState.read): Turn.U_TURN_LEFT or U_TURN_RIGHT.
  int32_t values[3];
  TEST_GREATER(bytes.size(), sizeof(values), ());
  std::memcpy(values, bytes.data(), sizeof(values));
  TEST(values[2] == 8 || values[2] == 9, (values[2]));
}

// The side panel and the notices as SidePanelNative.kt asks for them: the fixture's lines are its arrays.
Line AskSidePanel(Line const & in)
{
  FakeJni jni;
  JNIEnv * env = jni.Env();
  double const nan = std::numeric_limits<double>::quiet_NaN();
  auto const & v = in.m_values;
  Line line;
  if (in.m_key == "panel_in")
  {
    line.m_key = "panel";
    std::vector<double> values;
    for (auto const & value : v)
      values.push_back(value.value_or(nan));
    for (double const value : FakeJni::Doubles(
             Java_app_organicmaps_wear_core_SidePanelNative_nativePanel(env, nullptr, jni.Doubles(values))))
      line.m_values.push_back(std::isnan(value) ? std::nullopt : std::optional<double>(value));
  }
  else if (in.m_key == "minimal_in")
  {
    line.m_key = "minimal";
    std::vector<double> values;
    for (auto const & value : v)
      values.push_back(value.value_or(nan));
    values.pop_back();
    for (double const value : FakeJni::Doubles(Java_app_organicmaps_wear_core_SidePanelNative_nativeMinimalPanel(
             env, nullptr, jni.Doubles(values), *v.back() != 0)))
      line.m_values.push_back(std::isnan(value) ? std::nullopt : std::optional<double>(value));
  }
  else if (in.m_key == "map_in")
  {
    line.m_key = "map";
    line.m_values.push_back(Java_app_organicmaps_wear_core_SidePanelNative_nativePanelShow(
        env, nullptr, static_cast<jint>(*v[0]), *v[1] != 0, *v[2] != 0, *v[3] != 0, *v[4] != 0));
  }
  else
  {
    line.m_key = "notice";
    std::vector<jint> waiting;
    for (size_t i = 3; i < v.size(); ++i)
      waiting.push_back(static_cast<jint>(*v[i]));
    line.m_values.push_back(Java_app_organicmaps_wear_core_SidePanelNative_nativeNotice(
        env, nullptr, jni.Ints(waiting), v[0].value_or(nan), *v[1] != 0, *v[2] != 0));
  }
  return line;
}

UNIT_TEST(WearBridge_CardsFollowTheWayBack)
{
  using wearable::screen::Card;
  using wearable::screen::CardItem;
  WearTarget target;
  // As ScreenLists.cards reads them: by two, the card and whether it is enabled.
  auto const read = [&](jlong session, wearable::BackSetting setting, bool countsLaps)
  {
    auto const & values = FakeJni::Ints(Java_app_organicmaps_wear_core_SidePanelNative_nativeCards(
        target.Jni().Env(), nullptr, session, static_cast<jint>(setting), countsLaps));
    std::vector<CardItem> cards;
    for (size_t i = 0; i + 2 <= values.size(); i += 2)
      cards.push_back({static_cast<Card>(values[i]), values[i + 1] != 0});
    return cards;
  };
  TEST_EQUAL(read(0, wearable::BackSetting::Ask, false),
             (std::vector<CardItem>{{Card::Pause, false}, {Card::Mark, false}, {Card::Back, false}, {Card::Stop}}), ());
  TestCards(target,
            [&](wearable::BackSetting setting, bool countsLaps) { return read(target.Handle(), setting, countsLaps); });
}

// Mutations tried, each failing it (2026-12-23): the climb read from the speed, off the route from against it, the
// meters from the start dropped.
UNIT_TEST(WearBridge_SidePanelIsTheCore)
{
  if (RegenerationFolder())
    return;
  side_panel_cases::TestFixture("Wear OS", &AskSidePanel);
  // What the Kotlin side checks its own enums and layouts against.
  FakeJni jni;
  TEST_EQUAL(FakeJni::Ints(Java_app_organicmaps_wear_core_SidePanelNative_nativeSizes(jni.Env(), nullptr)),
             (std::vector<jint>{6, 14, 4, static_cast<jint>(wearable::Metric::Count), 24, 17, 2, 7, 9}), ());
  auto const color = [&jni](wearable::View view, wearable::screen::MinimalState state)
  {
    return static_cast<uint32_t>(Java_app_organicmaps_wear_core_SidePanelNative_nativeMinimalColor(
        jni.Env(), nullptr, static_cast<jint>(view), static_cast<jint>(state)));
  };
  TEST_EQUAL(color(wearable::View::NeonBlue, wearable::screen::MinimalState::OffRoute),
             wearable::GetLook(wearable::View::NeonBlue).m_danger, ());
  TEST_EQUAL(color(wearable::View::NeonBlue, wearable::screen::MinimalState::Usual), 0, ());
  TEST_EQUAL(
      FakeJni::Text(Java_app_organicmaps_wear_core_SidePanelNative_nativeSpeedText(jni.Env(), nullptr, 15 / 3.6)),
      wearable::screen::GetSpeedText(15 / 3.6, measurement_utils::GetMeasurementUnits()), ());
  for (bool const is24Hours : {false, true})
    TEST_EQUAL(FakeJni::Text(Java_app_organicmaps_wear_core_SidePanelNative_nativeArrivalText(
                   jni.Env(), nullptr, 1'798'000'000, 3600, is24Hours)),
               wearable::screen::GetArrivalText(1'798'000'000, 3600, is24Hours), ());
}

// What is not known comes to the bridge and leaves it as NaN, in an optimized build too: -ffast-math alone turns it
// into some number ("off the route, 0 m"). By the bits, whatever this file itself is built with.
UNIT_TEST(WearBridge_NotKnownStaysNotKnown)
{
  uint64_t constexpr kNaNBits = 0x7ff8000000000000;
  std::vector<double> values(24, 0.0);
  values[11] = values[12] = 1;  // Recording, on a route.
  for (size_t const i : {1, 2, 3, 4, 5, 13, 19, 20, 21, 22, 23})
    std::memcpy(&values[i], &kNaNBits, sizeof(double));
  FakeJni jni;
  auto const & panel = FakeJni::Doubles(
      Java_app_organicmaps_wear_core_SidePanelNative_nativePanel(jni.Env(), nullptr, jni.Doubles(values)));
  // The heart rate, its zone, the meters to the turn, the progress, the meters to the route.
  for (size_t const i : {1, 2, 4, 14, 16})
  {
    uint64_t bits;
    std::memcpy(&bits, &panel[i], sizeof(bits));
    TEST_GREATER(bits << 1, uint64_t{0x7ff} << 53, (i));
  }
}

class FakeMeasurer : public cpu_render::TextMeasurer
{
public:
  m2::PointF Measure(std::string const & text, float fontSize) const override
  {
    return {fontSize * 0.5f * text.size(), fontSize};
  }
};

// The labels of a frame by the layout LabelPainter.kt reads.
struct Labels
{
  struct Label
  {
    std::string m_text;
    m2::PointF m_center;
    float m_angle = 0;
    // Of a name along a bend.
    std::string m_letters;
    std::vector<m2::PointF> m_offsets;
  };
  struct Badge
  {
    bool m_isDot = false;
    m2::PointF m_center;
  };

  explicit Labels(std::vector<uint8_t> const & bytes)
  {
    size_t at = 0;
    auto const read = [&]<typename T>(T & value)
    {
      TEST_LESS_OR_EQUAL(at + sizeof(T), bytes.size(), ());
      std::memcpy(&value, bytes.data() + at, sizeof(T));
      at += sizeof(T);
    };
    auto const integer = [&]()
    {
      int32_t value = 0;
      read(value);
      return value;
    };
    auto const number = [&]()
    {
      float value = 0;
      read(value);
      return value;
    };
    auto const skip = [&](size_t count) { at += count * sizeof(float); };
    auto const point = [&]()
    {
      float const x = number();
      return m2::PointF(x, number());
    };
    auto const string = [&]()
    {
      auto const size = static_cast<size_t>(integer());
      TEST_LESS_OR_EQUAL(at + size, bytes.size(), ());
      std::string const result(reinterpret_cast<char const *>(bytes.data()) + at, size);
      at += size;
      return result;
    };
    auto const label = [&]()
    {
      Label result;
      result.m_text = string();
      skip(3);  // the size and the colors
      result.m_center = point();
      result.m_angle = number();
      for (int32_t i = integer(); i > 0; --i)
      {
        result.m_letters += string();
        result.m_offsets.push_back(point());
        skip(1);  // the angle
      }
      return result;
    };
    auto const capsule = [&]()
    {
      auto result = label();
      skip(5);  // the width, the height, the fill and the edge's color and width
      return result;
    };

    ++at;  // the moved flag
    for (int32_t i = integer(); i > 0; --i)
    {
      skip(4);
      float const minX = number(), minY = number(), maxX = number(), maxY = number();
      m_icons.emplace_back((minX + maxX) / 2, (minY + maxY) / 2);
    }
    for (int32_t i = integer(); i > 0; --i)
      m_texts.push_back(label());
    for (int32_t i = integer(); i > 0; --i)
      m_capsules.push_back(capsule());
    for (int32_t i = integer(); i > 0; --i)
    {
      Badge badge;
      uint8_t isDot = 0;
      read(isDot);
      badge.m_isDot = isDot != 0;
      badge.m_center = point();
      skip(4);  // the radius, the symbol's size and the colors
      m_badges.push_back(badge);
    }
    uint8_t hasWayName = 0;
    read(hasWayName);
    if (hasWayName)
      m_wayName = capsule();
    TEST_EQUAL(at, bytes.size(), ("Read to the end"));
  }

  std::vector<m2::PointF> m_icons;
  std::vector<Label> m_texts;
  std::vector<Label> m_capsules;
  std::vector<Badge> m_badges;
  std::optional<Label> m_wayName;
};

// The numbers of WearMap's answer, as PickedPoint.read and PickMarkPart.read take them.
class Bytes
{
public:
  explicit Bytes(std::vector<uint8_t> const & bytes) : m_bytes(bytes) {}

  template <typename T>
  T Get()
  {
    T value{};
    TEST_LESS_OR_EQUAL(m_at + sizeof(T), m_bytes.size(), ());
    std::memcpy(&value, m_bytes.data() + m_at, sizeof(T));
    m_at += sizeof(T);
    return value;
  }

  std::string GetString()
  {
    std::string value(static_cast<size_t>(Get<int32_t>()), ' ');
    for (char & c : value)
      c = Get<char>();
    return value;
  }

  bool IsAtEnd() const { return m_at == m_bytes.size(); }

private:
  std::vector<uint8_t> m_bytes;
  size_t m_at = 0;
};

UNIT_TEST(WearBridge_PickIsTheCore)
{
  if (RegenerationFolder())
    return;
  wear::WearMap map(2 /* visualScale */, "en");
  auto file = platform::LocalCountryFile::MakeForTesting("minsk-pass");
  TEST_EQUAL(map.GetDataSource().RegisterMap(file).second, MwmSet::RegResult::Success, ());
  wear::View const view{53.8983673, 27.560646, 17, 454, 454};
  auto const tiles = map.GetVisibleTiles(view);
  for (size_t i = 5; i + 6 < tiles.size(); i += 7)
    map.RenderTile(static_cast<int>(tiles[i]), static_cast<int>(tiles[i + 1]), static_cast<int>(tiles[i + 2]));
  map.PlaceOverlays(view, FakeMeasurer());

  ms::LatLon const user(view.m_lat - 0.001, view.m_lon);
  std::vector<size_t> kinds(3);
  for (int i = -8; i <= 8; ++i)
  {
    for (int j = -8; j <= 8; ++j)
    {
      ms::LatLon const mark(view.m_lat + i * 1e-4, view.m_lon + j * 1e-4);
      map.ResetPick();
      Bytes bytes(map.Pick(mark.m_lat, mark.m_lon, view.m_zoom, user));
      auto const kind = bytes.Get<uint8_t>();
      TEST_LESS(kind, kinds.size(), ());
      ++kinds[kind];
      auto const name = bytes.GetString();
      wearable::PickedPoint picked;
      auto const lat = bytes.Get<double>();
      picked.m_point = mercator::FromLatLon(lat, bytes.Get<double>());
      TEST_EQUAL(bytes.GetString(), wearable::GetPickDetail(picked, mercator::FromLatLon(user)), ());
      bool const isObject = bytes.Get<uint8_t>() != 0;
      TEST(bytes.IsAtEnd(), ());
      TEST_EQUAL(isObject, !map.GetPickedInfo("en").empty(), ());
      if (kind == static_cast<uint8_t>(wearable::PickedPoint::Kind::Point))
        TEST(name.empty() && !isObject, ());
      // Slid there, the mark stays on it.
      ms::LatLon const target = mercator::ToLatLon(picked.m_point);
      TEST_EQUAL(Bytes(map.Pick(target.m_lat, target.m_lon, view.m_zoom, {})).Get<uint8_t>(), kind, (name));
    }
  }
  TEST(std::ranges::all_of(kinds, [](size_t count) { return count > 0; }), (kinds));

  // A stop of the route goes before what is there; once it is passed, that is told again.
  std::vector<wearable::PickStop> const stops = {{mercator::FromLatLon(view.m_lat, view.m_lon), "Stop"}};
  map.ResetPick();
  Bytes stop(map.Pick(view.m_lat + 1e-6, view.m_lon, view.m_zoom, user, stops));
  TEST_EQUAL(stop.Get<uint8_t>(), static_cast<uint8_t>(wearable::PickedPoint::Kind::Stop), ());
  TEST_EQUAL(stop.GetString(), "Stop", ());
  TEST_ALMOST_EQUAL_ABS(stop.Get<double>(), view.m_lat, 1e-9, ());
  TEST_NOT_EQUAL(Bytes(map.Pick(view.m_lat, view.m_lon, view.m_zoom, user)).Get<uint8_t>(),
                 static_cast<uint8_t>(wearable::PickedPoint::Kind::Stop), ());

  // So does the point of a direction.
  Bytes direction(map.Pick(view.m_lat + 1e-6, view.m_lon, view.m_zoom, user, {},
                           wearable::PointDirection::Target{{view.m_lat, view.m_lon}, "Hut"}));
  TEST_EQUAL(direction.Get<uint8_t>(), static_cast<uint8_t>(wearable::PickedPoint::Kind::Direction), ());
  TEST_EQUAL(direction.GetString(), "Hut", ());
}

// Points and routes of them as RoutePoints.kt writes them.
void Write(wear::ByteWriter & w, wearable::RoutePoint const & point)
{
  auto const place = mercator::ToLatLon(point.m_point);
  w.Raw(place.m_lat);
  w.Raw(place.m_lon);
  w.String(point.m_name);
}

void Write(wear::ByteWriter & w, std::optional<wearable::RoutePoint> const & point)
{
  w.Raw<uint8_t>(point ? 1 : 0);
  if (point)
    Write(w, *point);
}

jbyteArray ToJava(FakeJni & jni, std::optional<wearable::RoutePoint> const & point)
{
  wear::ByteWriter w;
  if (point)
    Write(w, *point);
  return jni.Bytes(w.Take());
}

jbyteArray ToJava(FakeJni & jni, wearable::RoutePoints const & route)
{
  wear::ByteWriter w;
  Write(w, route.m_start);
  w.Raw(static_cast<int32_t>(route.m_stops.size()));
  for (auto const & stop : route.m_stops)
    Write(w, stop);
  Write(w, route.m_finish);
  return jni.Bytes(w.Take());
}

Bytes FromJava(jbyteArray array)
{
  auto const & bytes = FakeJni::Bytes(array);
  return Bytes({bytes.begin(), bytes.end()});
}

// As RoutePoints.kt reads them.
wearable::RoutePoint ReadPoint(Bytes & bytes)
{
  auto const lat = bytes.Get<double>();
  auto const lon = bytes.Get<double>();
  return {mercator::FromLatLon(lat, lon), bytes.GetString()};
}

wearable::RoutePoints ReadRoute(jbyteArray array)
{
  auto bytes = FromJava(array);
  wearable::RoutePoints route;
  if (bytes.Get<uint8_t>() != 0)
    route.m_start = ReadPoint(bytes);
  route.m_stops.resize(bytes.Get<int32_t>());
  for (auto & stop : route.m_stops)
    stop = ReadPoint(bytes);
  if (bytes.Get<uint8_t>() != 0)
    route.m_finish = ReadPoint(bytes);
  TEST(bytes.IsAtEnd(), ());
  return route;
}

// Driven and read as DraftNative.kt and DraftState.kt do it.
class BridgedDraft : public route_draft_cases::Target
{
public:
  using Mark = route_draft_cases::Mark;

  ~BridgedDraft() override { Java_app_organicmaps_wear_core_DraftNative_nativeDestroy(Env(), nullptr, m_draft); }

  void Start(ms::LatLon const & place, std::string const & name) override
  {
    Java_app_organicmaps_wear_core_DraftNative_nativeDestroy(Env(), nullptr, m_draft);
    m_draft = Java_app_organicmaps_wear_core_DraftNative_nativeCreate(Env(), nullptr, To(place, name));
  }
  bool SetUser(ms::LatLon const & user) override
  {
    return Java_app_organicmaps_wear_core_DraftNative_nativeSetUser(Env(), nullptr, m_draft, user.m_lat, user.m_lon);
  }
  void SetCanLocate(bool canLocate) override
  {
    Java_app_organicmaps_wear_core_DraftNative_nativeSetCanLocate(Env(), nullptr, m_draft, canLocate);
  }
  void SetStartsAtUser(bool startsAtUser) override
  {
    Java_app_organicmaps_wear_core_DraftNative_nativeSetStartsAtUser(Env(), nullptr, m_draft, startsAtUser);
  }
  void Tap(ms::LatLon const & finger, double radiusMeters, ms::LatLon const & place, std::string const & name) override
  {
    Java_app_organicmaps_wear_core_DraftNative_nativeTap(Env(), nullptr, m_draft, finger.m_lat, finger.m_lon,
                                                         radiusMeters, To(place, name));
  }
  void Put(ms::LatLon const & place, std::string const & name) override
  {
    Java_app_organicmaps_wear_core_DraftNative_nativePut(Env(), nullptr, m_draft, To(place, name));
  }
  void Accept() override { Java_app_organicmaps_wear_core_DraftNative_nativeAccept(Env(), nullptr, m_draft); }
  void Remove() override { Java_app_organicmaps_wear_core_DraftNative_nativeRemove(Env(), nullptr, m_draft); }
  void Back() override { Java_app_organicmaps_wear_core_DraftNative_nativeBack(Env(), nullptr, m_draft); }
  bool SetLeg(uint32_t id, wearable::RouteDraft::Leg && leg) override
  {
    // As RouterNative.nativeFindDraftLeg gives it.
    auto const found = reinterpret_cast<jlong>(new wearable::RouteDraft::Leg(std::move(leg)));
    return Java_app_organicmaps_wear_core_DraftNative_nativeSetLeg(Env(), nullptr, m_draft, static_cast<jint>(id),
                                                                   found);
  }
  void ForgetLegs() override { Java_app_organicmaps_wear_core_DraftNative_nativeForgetLegs(Env(), nullptr, m_draft); }
  void WaitForUser(bool isRound) override
  {
    Java_app_organicmaps_wear_core_DraftNative_nativeWaitForUser(Env(), nullptr, m_draft, isRound);
  }
  void StopWaiting() override { Java_app_organicmaps_wear_core_DraftNative_nativeStopWaiting(Env(), nullptr, m_draft); }
  std::optional<bool> TakeAwaited() override
  {
    auto const isRound = Java_app_organicmaps_wear_core_DraftNative_nativeTakeAwaited(Env(), nullptr, m_draft);
    return isRound < 0 ? std::nullopt : std::optional(isRound != 0);
  }
  std::vector<Mark> MakeRoute(bool isRound, bool isFromFirstPoint) override
  {
    auto const route = ReadRoute(
        Java_app_organicmaps_wear_core_DraftNative_nativeMakeRoute(Env(), nullptr, m_draft, isRound, isFromFirstPoint));
    std::vector<Mark> marks;
    if (route.m_start)
      marks.push_back(ToMark(*route.m_start));
    for (auto const & stop : route.m_stops)
      marks.push_back(ToMark(stop));
    TEST(route.m_finish, ());
    marks.push_back(ToMark(*route.m_finish));
    return marks;
  }

  bool CanPut() override { return ReadState().m_canPut; }
  bool IsEmpty() override { return ReadState().m_isEmpty; }
  bool StartsAtUser() override { return ReadState().m_startsAtUser; }
  bool AsksForStart() override { return ReadState().m_asksForStart; }
  bool IsWaiting() override { return ReadState().m_isWaiting; }
  bool IsRoundAwaited() override { return ReadState().m_isRoundAwaited; }
  wearable::RouteDraft::Cross GetCross() override { return ReadState().m_cross; }
  wearable::RouteDraft::Card GetCard() override { return ReadState().m_card; }
  std::vector<Mark> GetMarks() override { return ReadState().m_marks; }
  std::optional<Mark> GetPin() override { return ReadState().m_pin; }
  std::optional<route_draft_cases::Leg> GetLegToFind() override { return ReadState().m_leg; }

  // The layout WearMapNative.nativeSetDraft reads.
  std::vector<route_draft_cases::Line> GetLines() override
  {
    auto bytes = FromJava(Java_app_organicmaps_wear_core_DraftNative_nativeLines(Env(), nullptr, m_draft));
    std::vector<route_draft_cases::Line> lines(bytes.Get<int32_t>());
    for (auto & line : lines)
    {
      line.m_isDashed = bytes.Get<uint8_t>() != 0;
      line.m_points.resize(bytes.Get<int32_t>());
      for (auto & point : line.m_points)
      {
        point.m_lat = bytes.Get<float>();
        point.m_lon = bytes.Get<float>();
      }
    }
    TEST(bytes.IsAtEnd(), ());
    return lines;
  }
  std::vector<ms::LatLon> GetOutline() override
  {
    auto const & values =
        FakeJni::Floats(Java_app_organicmaps_wear_core_DraftNative_nativeOutline(Env(), nullptr, m_draft));
    std::vector<ms::LatLon> places;
    for (size_t i = 0; i + 1 < values.size(); i += 2)
      places.emplace_back(values[i], values[i + 1]);
    return places;
  }
  std::vector<Mark> GetRoute(bool isRound) override
  {
    auto bytes = FromJava(Java_app_organicmaps_wear_core_DraftNative_nativeRoute(Env(), nullptr, m_draft, isRound));
    std::vector<Mark> route(bytes.Get<int32_t>());
    for (auto & point : route)
      point = ToMark(ReadPoint(bytes));
    TEST(bytes.IsAtEnd(), ());
    return route;
  }
  bool IsAwaited(uint32_t id) override
  {
    return Java_app_organicmaps_wear_core_DraftNative_nativeIsAwaited(Env(), nullptr, m_draft, static_cast<jint>(id));
  }

private:
  // As DraftState.read.
  struct State
  {
    bool m_canPut, m_isEmpty, m_startsAtUser, m_asksForStart, m_isWaiting, m_isRoundAwaited;
    wearable::RouteDraft::Cross m_cross;
    wearable::RouteDraft::Card m_card;
    std::vector<Mark> m_marks;
    std::optional<Mark> m_pin;
    std::optional<route_draft_cases::Leg> m_leg;
  };

  State ReadState()
  {
    auto bytes = FromJava(Java_app_organicmaps_wear_core_DraftNative_nativeState(Env(), nullptr, m_draft));
    auto const flag = [&bytes] { return bytes.Get<uint8_t>() != 0; };
    State state;
    for (bool * value : {&state.m_canPut, &state.m_isEmpty, &state.m_startsAtUser, &state.m_asksForStart,
                         &state.m_isWaiting, &state.m_isRoundAwaited})
      *value = flag();
    using Card = wearable::RouteDraft::Card;
    state.m_cross = bytes.Get<wearable::RouteDraft::Cross>();
    auto & card = state.m_card;
    card.m_title = bytes.Get<Card::Title>();
    card.m_details = bytes.Get<Card::Details>();
    card.m_button = bytes.Get<Card::Button>();
    card.m_isEnabled = flag();
    card.m_otherStart = bytes.Get<Card::OtherStart>();
    card.m_canGoBack = flag();
    card.m_isFromUser = flag();
    card.m_isLocating = flag();
    card.m_letter = bytes.GetString();
    card.m_length = bytes.GetString();
    card.m_text = bytes.GetString();
    auto const place = [&bytes]
    {
      auto const lat = bytes.Get<double>();
      return ms::LatLon(lat, bytes.Get<double>());
    };
    auto const mark = [&]
    {
      auto const at = place();
      auto const letter = bytes.GetString();
      return Mark{at, letter, flag()};
    };
    state.m_marks.resize(bytes.Get<int32_t>());
    for (auto & m : state.m_marks)
      m = mark();
    if (flag())
      state.m_pin = mark();
    if (flag())
    {
      auto const id = bytes.Get<uint32_t>();
      auto const from = place();
      state.m_leg = route_draft_cases::Leg{id, from, place()};
    }
    TEST(bytes.IsAtEnd(), ());
    return state;
  }

  JNIEnv * Env() { return m_jni.Env(); }
  jbyteArray To(ms::LatLon const & place, std::string const & name)
  {
    return ToJava(m_jni, wearable::RoutePoint{mercator::FromLatLon(place), name});
  }
  static Mark ToMark(wearable::RoutePoint const & point) { return {mercator::ToLatLon(point.m_point), point.m_name}; }

  FakeJni m_jni;
  jlong m_draft = 0;
};

UNIT_TEST(WearBridge_RouteDraftIsTheCore)
{
  BridgedDraft draft;
  route_draft_cases::TestScenario(draft);
}

UNIT_TEST(WearBridge_RouteEndsAreTheCore)
{
  using namespace wearable;
  FakeJni jni;
  auto * env = jni.Env();
  auto const point = [](int east)
  { return RoutePoint{mercator::FromLatLon(46.6, 14.3 + 0.001 * east), "P" + std::to_string(east)}; };
  RoutePoint const user{point(0).m_point, "me"};
  auto const picked = point(9);
  for (auto const & at : {std::optional(user), std::optional<RoutePoint>()})
  {
    for (RoutePoints const & route :
         {RoutePoints{{}, {}, point(5)}, RoutePoints{{}, {point(2), point(3)}, point(5)}, RoutePoints{point(1), {}, {}},
          RoutePoints{point(1), {point(2)}, point(5)}, RoutePoints{point(5), {}, user}})
    {
      auto const reversed = GetReversed(route, at);
      auto * const other = Java_app_organicmaps_wear_core_RouteEndsNative_nativeReversed(
          env, nullptr, ToJava(jni, route), ToJava(jni, at));
      TEST_EQUAL(FakeJni::Bytes(other).empty(), !reversed, (route));
      if (reversed)
        TEST_EQUAL(DebugPrint(ReadRoute(other)), DebugPrint(*reversed), (route));

      // The draft takes the route's points: they are the same coming back.
      auto const draft = Java_app_organicmaps_wear_core_DraftNative_nativeCreate(env, nullptr, ToJava(jni, point(1)));
      Java_app_organicmaps_wear_core_DraftNative_nativeSetRoute(env, nullptr, draft, ToJava(jni, route));
      auto bytes = FromJava(Java_app_organicmaps_wear_core_DraftNative_nativeRoute(env, nullptr, draft, false));
      std::vector<std::string> names(bytes.Get<int32_t>()), expected;
      for (auto & name : names)
        name = ReadPoint(bytes).m_name;
      Java_app_organicmaps_wear_core_DraftNative_nativeDestroy(env, nullptr, draft);
      if (route.m_start)
        expected.push_back(route.m_start->m_name);
      for (auto const & stop : route.m_stops)
        expected.push_back(stop.m_name);
      if (route.m_finish)
        expected.push_back(route.m_finish->m_name);
      TEST_EQUAL(names, expected, (route));

      for (auto const end : {RouteEnd::Start, RouteEnd::Finish, RouteEnd::Next})
      {
        for (bool const canLocate : {false, true})
        {
          auto answer = FromJava(Java_app_organicmaps_wear_core_RouteEndsNative_nativeRows(
              env, nullptr, static_cast<jint>(end), ToJava(jni, route), ToJava(jni, at), canLocate));
          std::vector<EndRow> rows(answer.Get<int32_t>());
          for (auto & row : rows)
          {
            row.m_choice = answer.Get<EndChoice>();
            row.m_isInUse = answer.Get<uint8_t>() != 0;
            row.m_name = answer.GetString();
            row.m_letter = answer.GetString();
          }
          TEST(answer.IsAtEnd(), ());
          TEST_EQUAL(rows, GetEndRows(end, route, at, canLocate), (route, end));
          for (auto const & row : rows)
          {
            auto const set = ReadRoute(Java_app_organicmaps_wear_core_RouteEndsNative_nativeSet(
                env, nullptr, ToJava(jni, route), static_cast<jint>(end), static_cast<jint>(row.m_choice),
                ToJava(jni, picked), ToJava(jni, at)));
            TEST_EQUAL(DebugPrint(set), DebugPrint(SetRouteEnd(route, end, row.m_choice, picked, at)),
                       (route, end, row));
          }
        }
      }
    }
  }
  TEST(Java_app_organicmaps_wear_core_RouteEndsNative_nativeIsSamePlace(env, nullptr, 46.6, 14.3, 46.6001, 14.3), ());
  TEST(!Java_app_organicmaps_wear_core_RouteEndsNative_nativeIsSamePlace(env, nullptr, 46.6, 14.3, 46.601, 14.3), ());
}

UNIT_TEST(WearBridge_PickMarkIsTheCore)
{
  auto const parts = wearable::GetPickMark(wearable::View::Roadster, true);
  Bytes bytes(wear::WearMap::GetPickMark(wearable::View::Roadster, true));
  TEST_EQUAL(bytes.Get<int32_t>(), static_cast<int32_t>(parts.size()), ());
  for (auto const & part : parts)
  {
    TEST_EQUAL(bytes.Get<uint32_t>(), part.m_color, ());
    TEST_EQUAL(bytes.Get<float>(), static_cast<float>(part.m_width), ());
    TEST_EQUAL(bytes.Get<int32_t>(), static_cast<int32_t>(part.m_line.size()), ());
    for (auto const & p : part.m_line)
    {
      TEST_EQUAL(bytes.Get<float>(), static_cast<float>(p.x), ());
      TEST_EQUAL(bytes.Get<float>(), static_cast<float>(p.y), ());
    }
  }
  TEST(bytes.IsAtEnd(), ());
}

UNIT_TEST(WearBridge_CompassIsTheCore)
{
  compass_cases::Test("Wear OS", [](double north, int side)
  { return Java_app_organicmaps_wear_core_CompassNative_nativeSide(nullptr, nullptr, north, side); },
                      [](double north, int turn)
  { return Java_app_organicmaps_wear_core_CompassNative_nativeTurn(nullptr, nullptr, north, turn); });
}

UNIT_TEST(WearBridge_GlidePictureIsTheCore)
{
  FakeJni jni;
  JNIEnv * env = jni.Env();
  auto const toJava = [&](std::vector<double> const & values)
  {
    jdoubleArray array = env->NewDoubleArray(static_cast<jsize>(values.size()));
    env->SetDoubleArrayRegion(array, 0, static_cast<jsize>(values.size()), values.data());
    return array;
  };
  // GlidePicture.kt: the center, the zoom, the heading, the offset, the tilt, the position and the latest one, the
  // accuracy, the dot, the arrow, its offset, its angle, the edge, dimmed.
  std::vector<double> const drawn = {46.62, 14.30, 16, 0, 0, 0, 0, 46.62, 14.30, 46.62, 14.30, 0, 0, 9, 0, 90, 1.5, 0};
  auto const screen = toJava({384, 384, 1, 2, 512});
  auto const isSeen = [&](size_t field, double change)
  {
    auto next = drawn;
    next[field] += change;
    return Java_app_organicmaps_wear_core_GlideNative_nativeIsShiftSeen(env, nullptr, toJava(drawn), toJava(next),
                                                                        screen) != 0;
  };
  // By half a pixel at least, the smaller changes not.
  struct Case
  {
    size_t m_field;
    double m_hidden;
    double m_seen;
  };
  for (auto const & c : std::vector<Case>{{0, 1e-7, 1e-4},
                                          {1, 1e-7, 1e-4},
                                          {2, 0.001, 0.01},
                                          {3, 0.05, 0.2},
                                          {4, 0.4, 0.6},
                                          {5, 0.4, 0.6},
                                          {6, 0, 1},
                                          {7, 1e-7, 1e-4},
                                          {8, 1e-7, 1e-4},
                                          {9, 0, 1e-4},
                                          {10, 0, 1e-4},
                                          {11, 0, 20},
                                          {12, 0, 1},
                                          {13, 0.1, 0.5},
                                          {14, 0.1, 0.5},
                                          {15, 1, 2},
                                          {17, 0, 1}})
  {
    TEST(!isSeen(c.m_field, c.m_hidden), (c.m_field));
    TEST(isSeen(c.m_field, c.m_seen), (c.m_field));
  }
  // The position lost to nothing.
  TEST(isSeen(7, std::numeric_limits<double>::quiet_NaN()), ());

  // GlideAim.kt: how the map turns, an outing, followed, turned, where to, the route's course, the view.
  wearable::PositionHeading heading;
  heading.OnCompass(90, 0);
  heading.OnCompass(100, 0.1);
  wearable::PositionMarker marker;
  auto const step = [&](double from, double to)
  {
    Java_app_organicmaps_wear_core_GlideNative_nativeStep(env, nullptr, reinterpret_cast<jlong>(&marker),
                                                          reinterpret_cast<jlong>(&heading),
                                                          toJava({0, 1, 1, 0, 0, -1, 0}), from, to);
    return marker.Get(wearable::View::Light).m_angle;
  };
  double const angle = step(0.1, 0.2);
  auto next = drawn;
  next[15] = angle;
  double const pause = Java_app_organicmaps_wear_core_GlideNative_nativePause(
      env, nullptr, toJava(next), toJava(next), reinterpret_cast<jlong>(&heading), reinterpret_cast<jlong>(&marker),
      toJava({0, 1, 1, 0, 0, -1, 0}), 0.2, screen);
  TEST(pause >= 0 && pause < 0.2, (pause));
  TEST_GREATER(step(0.2, 3), angle, ("To where the watch looks"));
}

UNIT_TEST(WearBridge_LoopRequestIsTheCore)
{
  loop_cases::Test("Wear OS", [](loop_cases::Case const & c, ms::LatLon const & start, double meters)
  {
    auto const type = c.m_isBicycle ? wear::RouteType::Bicycle : wear::RouteType::Pedestrian;
    double constexpr kNone = std::numeric_limits<double>::quiet_NaN();
    return wear::ToLoopRequest(type, start, meters, c.m_climb, c.m_surface, c.m_side,
                               c.m_towards.value_or(ms::LatLon(kNone, kNone)));
  });
}

// The router's bytes as they are read by the layouts of Kotlin, and as WearMap::SetOtherWays reads them.
class OtherWaysRouter
{
public:
  explicit OtherWaysRouter(wear::WearRouter & router) : m_router(router) {}

  bool Build(bool isRuler, m2::PointD const & start, std::string const & knownRoads)
  {
    return m_router.Build(isRuler ? wear::RouteType::Ruler : wear::RouteType::Pedestrian,
                          {start, other_ways_cases::kTo}, {}, false /* isGoingOn */,
                          knownRoads) == routing::RouterResultCode::NoError;
  }
  std::string GetKnownRoads() { return m_router.GetKnownRoads(); }
  void ClearRoute() { m_router.Clear(); }
  bool MayHaveOtherWays() { return m_router.MayHaveOtherWays(); }
  bool FindOtherWay() { return m_router.FindOtherWay(); }
  std::vector<other_ways_cases::Way> GetOtherWays()
  {
    wear::ByteReader reader(m_router.GetOtherWays());
    std::vector<other_ways_cases::Way> ways(static_cast<size_t>(reader.Raw<int32_t>()));
    for (auto & way : ways)
    {
      way.m_line = reader.LatLons();
      way.m_ownParts.resize(static_cast<size_t>(reader.Raw<int32_t>()));
      for (auto & part : way.m_ownParts)
        part = reader.LatLons();
      way.m_moreMinutes = reader.Raw<int32_t>();
    }
    TEST(reader.IsEmpty(), ());
    return ways;
  }
  void Choose(size_t index) { m_router.ChooseOtherWay(index); }
  void Clear() { m_router.ClearOtherWays(); }
  void PutAside() { m_router.PutAside(); }
  void TakeBack() { m_router.TakeBack(); }
  std::vector<m2::PointD> GetRoute() { return wear::ByteReader(m_router.GetRouteData()).LatLons(); }
  double GetSeconds()
  {
    wear::ByteReader reader(m_router.GetRouteData());
    reader.LatLons();
    reader.Raw<double>();
    return reader.Raw<double>();
  }

private:
  wear::WearRouter & m_router;
};

UNIT_TEST(WearBridge_OtherWaysAreTheCore)
{
  other_ways_cases::MapFile const file;
  wearable::WearableFramework framework({});
  TEST(framework.RegisterMap(file.GetPath()), ());
  wear::WearRouter router(framework.GetDataSource());
  router.SetCountries({other_ways_cases::kCountry});
  other_ways_cases::Test("Wear OS", OtherWaysRouter(router));

  // On the map with their labels, found by a tap at them.
  TEST(router.FindOtherWay() && router.FindOtherWay(), ());
  wear::WearMap map(2 /* visualScale */, "en");
  FakeMeasurer const measurer;
  ms::LatLon const middle = mercator::ToLatLon((other_ways_cases::kFrom + other_ways_cases::kTo) / 2);
  wear::View const view{middle.m_lat, middle.m_lon, 13.5, 454, 454};
  map.SetOtherWaysScreen({m2::RectD(0, 0, 454, 454), true /* isRound */, {}, 2});
  map.SetOtherWays(router.GetOtherWays(), {"+9 min", "0 min"});
  Labels const labels(map.PlaceOverlays(view, measurer));
  TEST_EQUAL(labels.m_capsules.size(), 2, ());
  for (int i = 0; i < 2; ++i)
  {
    auto const & center = labels.m_capsules[i].m_center;
    TEST_EQUAL(map.GetOtherWayAt(center.x, center.y, 10), i, ());
  }
  TEST_EQUAL(map.GetOtherWayAt(5, 5, 10), -1, ());
  map.SetOtherWays({}, {});
  TEST(Labels(map.PlaceOverlays(view, measurer)).m_capsules.empty(), ());
}

UNIT_TEST(WearBridge_DirectionIsTheCore)
{
  wear::WearMap const map(2 /* visualScale */, "en");
  wear::View view{53.8983673, 27.560646, 16, 454, 454, 40, {0, 30}, 25};
  wearable::screen::Screen const screen{m2::RectD(0, 0, 454, 454), true /* isRound */, {}, 2};
  m2::PointD const textSize(90, 32);
  wearable::WearableFramework const framework({.m_visualScale = 2});
  wearable::Viewport viewport{mercator::FromLatLon(view.m_lat, view.m_lon), view.m_zoom, 454, 454};
  viewport.m_heading = math::DegToRad(view.m_headingDegrees);
  viewport.m_centerOffsetPx = view.m_centerOffsetPx;
  viewport.m_tilt = wearable::MakeTilt(view.m_tiltDegrees, 454);
  ms::LatLon const user(view.m_lat, view.m_lon);
  for (ms::LatLon const & target : {ms::LatLon(view.m_lat + 1e-4, view.m_lon), ms::LatLon(view.m_lat + 1, 28)})
  {
    for (auto const & position : {std::optional(user), std::optional<ms::LatLon>()})
    {
      m2::RectD const wayName(180, 230, 330, 270);
      auto const values = map.GetDirectionMarks(view, target, position, screen, 0.3, textSize, wayName);
      std::optional<m2::PointD> point;
      if (position)
        point = mercator::FromLatLon(*position);
      auto const marks =
          framework.GetDirectionMarks(viewport, mercator::FromLatLon(target), point, screen, 0.3, textSize, wayName);
      TEST_EQUAL(values.size(), 10, ());
      auto const test = [&](size_t at, std::optional<m2::PointD> const & mark)
      {
        TEST_EQUAL(values[at], mark ? 1 : 0, (at));
        if (mark)
          TEST_LESS(mark->Length({values[at + 1], values[at + 2]}), 1e-3, (at));
      };
      test(0, marks.m_target);
      test(3, marks.m_edge);
      test(6, marks.m_text);
      if (marks.m_edge)
        TEST_ALMOST_EQUAL_ABS(values[9], marks.m_angle, 1e-3, ());
    }
  }

  for (bool const isEdge : {false, true})
  {
    auto const parts = isEdge ? wearable::GetDirectionEdgeMark(wearable::View::Dark)
                              : wearable::GetDirectionTargetMark(wearable::View::Dark);
    Bytes bytes(wear::WearMap::GetDirectionMark(wearable::View::Dark, isEdge));
    TEST_EQUAL(bytes.Get<int32_t>(), static_cast<int32_t>(parts.size()), ());
    TEST_EQUAL(bytes.Get<uint32_t>(), parts[0].m_color, ());
  }
}

UNIT_TEST(WearBridge_NamesAlongBends)
{
  if (RegenerationFolder())
    return;
  wear::WearMap map(2 /* visualScale */, "en");
  auto file = platform::LocalCountryFile::MakeForTesting("minsk-pass");
  TEST_EQUAL(map.GetDataSource().RegisterMap(file).second, MwmSet::RegResult::Success, ());
  FakeMeasurer const measurer;
  size_t bent = 0;
  for (double const zoom : {14.0, 15.0, 16.0})
  {
    wear::View const view{53.8983673, 27.560646, zoom, 800, 800};
    auto const tiles = map.GetVisibleTiles(view);
    for (size_t i = 5; i + 6 < tiles.size(); i += 7)
      map.RenderTile(static_cast<int>(tiles[i]), static_cast<int>(tiles[i + 1]), static_cast<int>(tiles[i + 2]));
    for (auto const & text : Labels(map.PlaceOverlays(view, measurer)).m_texts)
    {
      if (text.m_offsets.empty())
        continue;
      ++bent;
      std::string name = text.m_text;
      std::erase(name, ' ');
      TEST_EQUAL(text.m_letters, name, ());
      TEST_LESS(text.m_offsets.front().x, 0, (name));
      TEST_GREATER(text.m_offsets.back().x, 0, (name));
    }
  }
  TEST_GREATER(bent, 0, ());
}

// What an outing hides is not found by a tap where it was; what it shows is.
UNIT_TEST(WearBridge_MapLabelsOfAnOuting)
{
  if (RegenerationFolder())
    return;
  wear::WearMap map(2 /* visualScale */, "en");
  // Not by WearMap::RegisterMap: that asks the watch's catalog for the regions.
  auto file = platform::LocalCountryFile::MakeForTesting("minsk-pass");
  TEST_EQUAL(map.GetDataSource().RegisterMap(file).second, MwmSet::RegResult::Success, ());
  FakeMeasurer const measurer;
  wear::View const view{53.8983673, 27.560646, 17, 454, 454};
  // The square, then x, y, zoom and the rect of each tile.
  auto const tiles = map.GetVisibleTiles(view);
  for (size_t i = 5; i + 6 < tiles.size(); i += 7)
    map.RenderTile(static_cast<int>(tiles[i]), static_cast<int>(tiles[i + 1]), static_cast<int>(tiles[i + 2]));

  auto const isFound = [&](m2::PointF const & p) { return map.PlaceAt(p.x, p.y, 0, 0)[0] != 0; };
  Labels const before(map.PlaceOverlays(view, measurer));
  TEST(!before.m_icons.empty() && !before.m_texts.empty(), ());
  TEST(before.m_capsules.empty() && before.m_badges.empty() && !before.m_wayName, ());
  auto const found = std::count_if(before.m_icons.begin(), before.m_icons.end(), isFound);
  TEST_GREATER(found, 0, ());

  wearable::Outing const outing{true, mercator::FromLatLon(view.m_lat, view.m_lon), 454};
  TEST(map.SetOuting(outing), ());
  TEST(!map.SetOuting(outing), ("The same again places nothing"));
  Labels const during(map.PlaceOverlays(view, measurer));
  // Only the icons of the places a hiker needs.
  TEST(during.m_texts.empty() && during.m_badges.empty(), (during.m_texts.size(), during.m_badges.size()));
  TEST_LESS(during.m_icons.size(), before.m_icons.size(), ());
  for (auto const & icon : before.m_icons)
  {
    // Unless a shown one is there now.
    auto const isNear = [&](auto const & shown) { return shown.m_center.Length(icon) < 100; };
    if (std::none_of(during.m_capsules.begin(), during.m_capsules.end(), isNear) &&
        std::none_of(during.m_icons.begin(), during.m_icons.end(),
                     [&](m2::PointF const & shown) { return shown.Length(icon) < 100; }))
      TEST(!isFound(icon), (icon));
  }
  for (auto const & capsule : during.m_capsules)
    TEST(isFound(capsule.m_center), (capsule.m_text));
  for (auto const & icon : during.m_icons)
    TEST(isFound(icon), (icon));
  // The finish of a route in Roadster is a dot: no symbol.
  auto const at = [&](double lon) { return mercator::FromLatLon(view.m_lat, lon); };
  map.SetStyle(true /* outdoors */, wearable::View::Roadster);
  map.SetRoute({at(view.m_lon), at(view.m_lon + 0.001)}, {});
  Labels const guided(map.PlaceOverlays(view, measurer));
  TEST_EQUAL(guided.m_badges.size(), 1, ());
  TEST(guided.m_badges[0].m_isDot, ());
  map.SetRoute({}, {});
  // A mark dropped on the outing: a badge at once.
  map.SetOutingMarks({at(view.m_lon + 0.001)});
  Labels const marked(map.PlaceOverlays(view, measurer));
  TEST_EQUAL(marked.m_badges.size(), 1, ());
  map.SetOutingMarks({});
  map.SetStyle(false /* outdoors */, wearable::View::Light);
  for (size_t i = 5; i + 6 < tiles.size(); i += 7)
    map.RenderTile(static_cast<int>(tiles[i]), static_cast<int>(tiles[i + 1]), static_cast<int>(tiles[i + 2]));

  TEST(map.SetOuting({}), ());
  Labels const after(map.PlaceOverlays(view, measurer));
  TEST_EQUAL(after.m_icons.size(), before.m_icons.size(), ());
  TEST_EQUAL(after.m_texts.size(), before.m_texts.size(), ());
}
}  // namespace wear_bridge_tests
