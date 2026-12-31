#include "wearable/personal_pace.hpp"
#include "wearable/side_panel.hpp"
#include "wearable/start_countdown.hpp"
#include "wearable/way_back.hpp"
#include "wearable/workout_route.hpp"
#include "wearable/workout_session.hpp"

#include "app/organicmaps/wear/core/WearRouter.hpp"

#include <jni.h>

#include <cmath>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <vector>

// A workout's state from its journaled inputs (SessionNative.kt): wearable::WorkoutSession. Unknown values are NaN
// both ways. Main thread.
namespace session_jni
{
using wearable::WorkoutSession;

double constexpr kNaN = std::numeric_limits<double>::quiet_NaN();

WorkoutSession & Get(jlong handle)
{
  return *reinterpret_cast<WorkoutSession *>(handle);
}

std::optional<double> FromJava(jdouble value)
{
  if (std::isnan(value))
    return {};
  return value;
}

double ToJava(std::optional<double> const & value)
{
  return value ? *value : kNaN;
}

jdoubleArray ToJava(JNIEnv * env, std::vector<double> const & values)
{
  auto const result = env->NewDoubleArray(static_cast<jsize>(values.size()));
  env->SetDoubleArrayRegion(result, 0, static_cast<jsize>(values.size()), values.data());
  return result;
}

// Six values each: the type, the effective session seconds, 1 by the user, the lap's number, meters and seconds.
std::vector<double> ToJava(std::vector<WorkoutSession::Event> const & events)
{
  std::vector<double> values;
  for (auto const & e : events)
  {
    values.insert(values.end(), {static_cast<double>(e.m_type), e.m_seconds, e.m_byUser ? 1.0 : 0.0,
                                 static_cast<double>(e.m_lap.m_number), e.m_lap.m_meters, e.m_lap.m_seconds});
  }
  return values;
}

// SessionNative.MARK_SIZE values: the number, latitude, longitude and the wall time in ms.
void AddMark(std::vector<double> & values, WorkoutSession const & session, WorkoutSession::Mark const & mark)
{
  values.insert(values.end(), {static_cast<double>(mark.m_number), mark.m_position.m_lat, mark.m_position.m_lon,
                               static_cast<double>(session.ToWallMs(mark.m_seconds))});
}

std::string ToNative(JNIEnv * env, jstring text)
{
  if (!text)
    return {};
  char const * chars = env->GetStringUTFChars(text, nullptr);
  std::string result(chars);
  env->ReleaseStringUTFChars(text, chars);
  return result;
}

std::vector<ms::LatLon> ToLatLons(JNIEnv * env, jfloatArray latLons)
{
  jsize const size = env->GetArrayLength(latLons);
  std::vector<float> values(static_cast<size_t>(size));
  env->GetFloatArrayRegion(latLons, 0, size, values.data());
  std::vector<ms::LatLon> line;
  line.reserve(values.size() / 2);
  for (size_t i = 0; i + 1 < values.size(); i += 2)
    line.emplace_back(values[i], values[i + 1]);
  return line;
}

// See SessionNative.WayBack for the layout.
jfloatArray ToJava(JNIEnv * env, wearable::WayBack const & back)
{
  std::vector<float> values = {static_cast<float>(back.m_target.m_lat), static_cast<float>(back.m_target.m_lon),
                               static_cast<float>(back.m_breaks.size())};
  for (size_t const at : back.m_breaks)
    values.push_back(static_cast<float>(at));
  for (auto const & point : back.m_line)
    values.insert(values.end(), {static_cast<float>(point.m_lat), static_cast<float>(point.m_lon)});
  jfloatArray result = env->NewFloatArray(static_cast<jsize>(values.size()));
  env->SetFloatArrayRegion(result, 0, static_cast<jsize>(values.size()), values.data());
  return result;
}
}  // namespace session_jni

extern "C"
{
using wearable::WorkoutSession;

// The kind of a workout by its way of travel (wearable::workout_session::GetKind), as wearable::WorkoutKind's number.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeKindFor(JNIEnv *, jclass, jint routeType)
{
  return static_cast<jint>(
      wearable::workout_session::GetKind(wear::ToVehicle(static_cast<wear::RouteType>(routeType))));
}

// What a hardware button starts (wearable::workout_session::GetStartKind), as wearable::WorkoutKind's number.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeStartKind(JNIEnv *, jclass, jint lastChosen)
{
  return static_cast<jint>(wearable::workout_session::GetStartKind(lastChosen));
}

// Whether a start waits for 3, 2, 1 (wearable::start_countdown::IsNeeded).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeIsCountdownNeeded(
    JNIEnv *, jclass, jboolean isOn, jboolean isByUser, jboolean isOutingRunning)
{
  return wearable::start_countdown::IsNeeded(isOn, isByUser, isOutingRunning);
}

// See SessionNative.Countdown for the layout.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeCountdownStep(JNIEnv * env, jclass,
                                                                                                jdouble seconds,
                                                                                                jint shown)
{
  auto const step = wearable::start_countdown::GetStep(seconds, shown);
  jdouble const values[] = {static_cast<jdouble>(step.m_number), static_cast<jdouble>(step.m_tap), step.m_nextSeconds,
                            step.m_ringShare};
  jdoubleArray result = env->NewDoubleArray(std::size(values));
  env->SetDoubleArrayRegion(result, 0, std::size(values), values);
  return result;
}

// A new workout writing its journal to `path`; mono in seconds of elapsedRealtime, wall in ms since 1970.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeCreate(
    JNIEnv * env, jclass, jint kind, jint routeType, jboolean autoPause, jboolean isFree, jdouble lapMeters,
    jdouble distanceFilterMeters, jstring routeId, jstring path, jdouble mono, jlong wallMs)
{
  wearable::WorkoutSession::Config config;
  config.m_kind = static_cast<wearable::WorkoutKind>(kind);
  config.m_vehicle = wear::ToVehicle(static_cast<wear::RouteType>(routeType));
  config.m_autoPause = autoPause;
  config.m_isFree = isFree;
  config.m_lapUnitMeters = lapMeters;
  config.m_distanceFilterMeters = distanceFilterMeters;
  config.m_routeId = session_jni::ToNative(env, routeId);
  return reinterpret_cast<jlong>(new wearable::WorkoutSession(config, session_jni::ToNative(env, path), mono, wallMs));
}

// The workout a killed app left; 0 without a usable journal.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeRecover(JNIEnv * env, jclass, jstring path,
                                                                                   jdouble mono, jlong wallMs)
{
  return reinterpret_cast<jlong>(
      wearable::WorkoutSession::Recover(session_jni::ToNative(env, path), mono, wallMs).release());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeDestroy(JNIEnv *, jclass, jlong handle)
{
  delete &session_jni::Get(handle);
}

// A navigation on the approach to its route's start: its journal of the header alone (WorkoutSession::JournalWaiting).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeJournalWaiting(JNIEnv * env, jclass,
                                                                                             jint kind, jint routeType,
                                                                                             jstring routeId,
                                                                                             jstring path, jlong wallMs)
{
  wearable::WorkoutSession::Config config;
  config.m_kind = static_cast<wearable::WorkoutKind>(kind);
  config.m_vehicle = wear::ToVehicle(static_cast<wear::RouteType>(routeType));
  config.m_routeId = session_jni::ToNative(env, routeId);
  return wearable::WorkoutSession::JournalWaiting(config, session_jni::ToNative(env, path), wallMs);
}

// Recovered from the journal of a navigation still on the approach to its route's start.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeWaitsForRoute(JNIEnv *, jclass,
                                                                                            jlong handle)
{
  return session_jni::Get(handle).IsWaitingForRoute();
}

// Started without a route, as journaled at the start: a free recording, not a navigation.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeIsFree(JNIEnv *, jclass, jlong handle)
{
  return session_jni::Get(handle).GetHeader().m_isFree;
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeIsNavigation(JNIEnv *, jclass,
                                                                                           jlong handle)
{
  return session_jni::Get(handle).IsNavigation();
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeHasCountedWay(JNIEnv *, jclass,
                                                                                            jlong handle)
{
  return session_jni::Get(handle).HasCountedWay();
}

// The laps' length journaled at the start, 0 for no laps.
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeLapMeters(JNIEnv *, jclass, jlong handle)
{
  return session_jni::Get(handle).GetHeader().m_lapUnitMeters;
}

// The kind journaled at the start.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeKind(JNIEnv *, jclass, jlong handle)
{
  return static_cast<jint>(session_jni::Get(handle).GetHeader().m_kind);
}

// The header's route id: the platform's description of what was followed.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeRouteId(JNIEnv * env, jclass, jlong handle)
{
  return env->NewStringUTF(session_jni::Get(handle).GetHeader().m_routeId.c_str());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeFix(JNIEnv *, jclass, jlong handle,
                                                                              jdouble mono, jdouble lat, jdouble lon,
                                                                              jdouble altitude, jdouble accuracy,
                                                                              jdouble verticalAccuracy, jdouble speed,
                                                                              jdouble speedAccuracy, jdouble course,
                                                                              jdouble demAltitude, jboolean isEarlier)
{
  using session_jni::FromJava;
  wearable::activity_journal::Fix fix;
  fix.m_lat = lat;
  fix.m_lon = lon;
  fix.m_altitude = FromJava(altitude);
  fix.m_horizontalAccuracy = FromJava(accuracy);
  fix.m_verticalAccuracy = FromJava(verticalAccuracy);
  fix.m_speed = FromJava(speed);
  fix.m_speedAccuracy = FromJava(speedAccuracy);
  fix.m_course = FromJava(course);
  fix.m_demAltitude = FromJava(demAltitude);
  session_jni::Get(handle).OnFix(mono, fix, isEarlier);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeHeartRate(JNIEnv *, jclass, jlong handle,
                                                                                    jdouble mono, jdouble bpm)
{
  session_jni::Get(handle).OnHeartRate(mono, bpm);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativePressure(JNIEnv *, jclass, jlong handle,
                                                                                   jdouble mono, jdouble pascals)
{
  session_jni::Get(handle).OnPressure(mono, pascals);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeWantsTerrain(JNIEnv *, jclass,
                                                                                           jlong handle, jdouble mono)
{
  return session_jni::Get(handle).WantsTerrain(mono);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeTerrain(JNIEnv *, jclass, jlong handle,
                                                                                  jdouble mono, jdouble lat,
                                                                                  jdouble lon, jdouble meters)
{
  session_jni::Get(handle).OnTerrain(mono, lat, lon, meters);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeProgress(JNIEnv *, jclass, jlong handle,
                                                                                   jdouble mono, jdouble meters)
{
  session_jni::Get(handle).OnProgress(mono, meters);
}

// The mark's number on a way back, 0 the start; negative for any other route.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeEndsAtArrival(JNIEnv *, jclass,
                                                                                            jlong handle, jdouble mono,
                                                                                            jint backMark)
{
  return session_jni::Get(handle).OnArrival(mono, backMark >= 0 ? std::optional<int>(backMark) : std::nullopt);
}

// Meters along the followed line journaled last; NaN for none.
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_SessionNative_nativePassedMeters(JNIEnv *, jclass,
                                                                                          jlong handle)
{
  return session_jni::ToJava(session_jni::Get(handle).GetPassedMeters());
}

// lat, lon pairs of the followed line: the rest of it a recovered navigation follows (wearable::GetResumeLine).
// How a recovered navigation goes on (wearable::GetResumeCourse), see FollowedRoute.resumeCourse in Kotlin for the
// layout: by the roads, through a start, its lat and lon, with an approach, then the line's lat, lon pairs.
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeResumeCourse(
    JNIEnv * env, jclass, jfloatArray latLons, jboolean byRoads, jboolean waitsForRoute, jdouble passedMeters,
    jdouble userLat, jdouble userLon)
{
  auto const course = wearable::GetResumeCourse(session_jni::ToLatLons(env, latLons), byRoads, waitsForRoute,
                                                passedMeters, ms::LatLon(userLat, userLon));
  auto const start = course.m_start.value_or(ms::LatLon());
  std::vector<float> out = {course.m_byRoads ? 1.f : 0.f, course.m_start ? 1.f : 0.f, static_cast<float>(start.m_lat),
                            static_cast<float>(start.m_lon), course.m_hasApproach ? 1.f : 0.f};
  for (auto const & point : course.m_line)
  {
    out.push_back(static_cast<float>(point.m_lat));
    out.push_back(static_cast<float>(point.m_lon));
  }
  jfloatArray result = env->NewFloatArray(static_cast<jsize>(out.size()));
  env->SetFloatArrayRegion(result, 0, static_cast<jsize>(out.size()), out.data());
  return result;
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeMotion(JNIEnv *, jclass, jlong handle,
                                                                                 jdouble mono, jint motion)
{
  // 1 still, 0 moving, -1 not known (SessionNative.motionCode).
  session_jni::Get(handle).OnMotion(mono, motion < 0 ? std::nullopt : std::optional<bool>(motion == 1));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativePowerPlan(JNIEnv *, jclass, jlong handle,
                                                                                    jdouble mono, jdouble meters,
                                                                                    jboolean resting)
{
  wearable::PowerPlan plan;
  plan.m_distanceFilterMeters = meters;
  plan.m_location = resting ? wearable::LocationAccuracy::Coarse : wearable::LocationAccuracy::Precise;
  session_jni::Get(handle).OnPowerPlan(mono, plan);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeSetPaused(JNIEnv *, jclass, jlong handle,
                                                                                    jdouble mono, jboolean paused)
{
  session_jni::Get(handle).SetPaused(mono, paused);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeIsPauseProvisional(JNIEnv *, jclass,
                                                                                                 jlong handle)
{
  return session_jni::Get(handle).IsPauseProvisional();
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeIsPausedByUser(JNIEnv *, jclass,
                                                                                             jlong handle)
{
  return session_jni::Get(handle).IsPausedByUser();
}

// The number, the meters and the moving seconds of the lap ended by hand.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeMarkLap(JNIEnv * env, jclass,
                                                                                          jlong handle, jdouble mono)
{
  auto const lap = session_jni::Get(handle).MarkLap(mono);
  return session_jni::ToJava(env, {static_cast<double>(lap.m_number), lap.m_meters, lap.m_seconds});
}

// The mark at the position, NaN when none is known (wearable::WorkoutSession::DropMark): its MARK_SIZE values, then 1
// when new, 0 for the last one at the same spot, then 1 when it waits for a position; empty once the workout ended.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeDropMark(JNIEnv * env, jclass,
                                                                                           jlong handle, jdouble mono,
                                                                                           jdouble lat, jdouble lon)
{
  auto & session = session_jni::Get(handle);
  std::vector<double> values;
  std::optional<ms::LatLon> position;
  if (!std::isnan(lat) && !std::isnan(lon))
    position = ms::LatLon(lat, lon);
  if (auto const marked = session.DropMark(mono, position))
  {
    session_jni::AddMark(values, session, marked->m_mark);
    values.insert(values.end(), {marked->m_isNew ? 1.0 : 0.0, marked->m_isWaiting ? 1.0 : 0.0});
  }
  return session_jni::ToJava(env, values);
}

// MARK_SIZE values each, in their order.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeMarks(JNIEnv * env, jclass,
                                                                                        jlong handle)
{
  auto const & session = session_jni::Get(handle);
  std::vector<double> values;
  for (auto const & mark : session.GetMarks())
    session_jni::AddMark(values, session, mark);
  return session_jni::ToJava(env, values);
}

// The number of the mark still to be told (WorkoutSession::GetMarkToTell) and of the one that waits for a position, 0
// for none.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeMarksToTell(JNIEnv * env, jclass,
                                                                                              jlong handle)
{
  auto const & session = session_jni::Get(handle);
  auto const & waiting = session.GetWaitingMark();
  return session_jni::ToJava(env, {static_cast<double>(session.GetMarkToTell().value_or(0)),
                                   static_cast<double>(waiting ? waiting->m_number : 0)});
}

// The notice shown now, a number of screen::Notice: the seconds until the mark it tells is told (OnMarkTold), NaN when
// it tells none.
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeOnNotice(JNIEnv *, jclass, jlong handle,
                                                                                      jdouble mono, jint notice)
{
  auto & session = session_jni::Get(handle);
  bool const isTold =
      wearable::screen::TellsMark(static_cast<wearable::screen::Notice>(notice), session.IsMarkWaiting());
  return session.OnMarkTold(mono, isTold).value_or(std::numeric_limits<double>::quiet_NaN());
}

// What Back offers (wearable::GetBackChoices): BACK_CHOICE_SIZE values each, the mark's number or 0 for the start and
// the mode.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeBackChoices(JNIEnv * env, jclass,
                                                                                              jlong handle,
                                                                                              jint setting)
{
  std::vector<double> values;
  for (auto const & choice :
       wearable::GetBackChoices(session_jni::Get(handle), static_cast<wearable::BackSetting>(setting)))
    values.insert(values.end(), {static_cast<double>(choice.m_mark), static_cast<double>(choice.m_mode)});
  return session_jni::ToJava(env, values);
}

// The way back (wearable::GetWayBack), see SessionNative.WayBack for the layout; empty for none.
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeWayBack(JNIEnv * env, jclass,
                                                                                         jlong handle, jint mark,
                                                                                         jint mode)
{
  auto const back = wearable::GetWayBack(session_jni::Get(handle), {mark, static_cast<wearable::BackMode>(mode)});
  return back ? session_jni::ToJava(env, *back) : env->NewFloatArray(0);
}

// The rest of a way back followed when the app was killed (wearable::GetResumeWayBack), of the route's line, lat, lon
// pairs, and its RouterNative.nativeBreaks: the layout of nativeWayBack.
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeResumeWayBack(
    JNIEnv * env, jclass, jfloatArray latLons, jdoubleArray breaks, jdouble passedMeters, jdouble userLat,
    jdouble userLon)
{
  std::vector<double> meters(static_cast<size_t>(env->GetArrayLength(breaks)));
  env->GetDoubleArrayRegion(breaks, 0, static_cast<jsize>(meters.size()), meters.data());
  std::vector<wearable::RouteBreak> routeBreaks;
  for (size_t i = 0; i + 1 < meters.size(); i += 2)
    routeBreaks.push_back({meters[i], meters[i + 1]});
  return session_jni::ToJava(env, wearable::GetResumeWayBack(session_jni::ToLatLons(env, latLons), routeBreaks,
                                                             passedMeters, ms::LatLon(userLat, userLon)));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeEnd(JNIEnv *, jclass, jlong handle,
                                                                              jdouble mono, jlong wallMs)
{
  session_jni::Get(handle).End(mono, wallMs);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeTick(JNIEnv *, jclass, jlong handle,
                                                                               jdouble mono, jlong wallMs)
{
  session_jni::Get(handle).Tick(mono, wallMs);
}

// Monotonic seconds of the next change without an input (a stop by the silence, the speed gone, the position lost);
// Seconds until the next Tick (wearable::WorkoutSession::GetTickDelay): the auto-pause ticker of both watches.
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeTickDelay(JNIEnv *, jclass, jlong handle,
                                                                                       jdouble mono)
{
  return session_jni::Get(handle).GetTickDelay(mono);
}

// See SessionNative.Snapshot for the layout.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeSnapshot(JNIEnv * env, jclass,
                                                                                           jlong handle, jdouble mono)
{
  using session_jni::ToJava;
  auto const s = session_jni::Get(handle).GetSnapshot(mono);
  return ToJava(env, {static_cast<double>(s.m_state), s.m_movingSeconds, s.m_totalSeconds, s.m_meters,
                      ToJava(s.m_currentSpeed), ToJava(s.m_averageSpeed), ToJava(s.m_altitude), ToJava(s.m_ascent),
                      ToJava(s.m_descent), ToJava(s.m_heartRate), static_cast<double>(s.m_lapCount),
                      s.m_positionLost ? 1.0 : 0.0, s.m_isMoving ? 1.0 : 0.0, s.m_shownMovingSeconds});
}

// The outing so far for the arrival's rests (wearable::RestRatio::GetOuting): its start (wall ms), its moving seconds,
// its rests' seconds and the meters done along the route before a kill.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeOuting(JNIEnv * env, jclass,
                                                                                         jlong handle, jdouble mono)
{
  auto const outing = wearable::RestRatio::GetOuting(session_jni::Get(handle), mono);
  return session_jni::ToJava(
      env, {static_cast<double>(outing.m_id), outing.m_movingSeconds, outing.m_restSeconds, outing.m_doneMeters});
}

// Six values each: the type, the effective session seconds, 1 by the user, the lap's number, meters and seconds.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeTakeEvents(JNIEnv * env, jclass,
                                                                                             jlong handle)
{
  return session_jni::ToJava(env, session_jni::ToJava(session_jni::Get(handle).TakeEvents()));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeSampleCount(JNIEnv *, jclass, jlong handle)
{
  return static_cast<jint>(session_jni::Get(handle).GetSamples().size());
}

// Five values each: the moving seconds, the meters, the height, the heart rate and the wall time in ms.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeSamples(JNIEnv * env, jclass,
                                                                                          jlong handle)
{
  auto const & session = session_jni::Get(handle);
  std::vector<double> values;
  for (auto const & p : session.GetSamples())
  {
    auto const wallMs = session.ToWallMs(session.GetSessionSecondsAtMoving(p.m_time));
    values.insert(values.end(), {p.m_time, p.m_distance, session_jni::ToJava(p.m_altitude),
                                 session_jni::ToJava(p.m_heartRate), static_cast<double>(wallMs)});
  }
  return session_jni::ToJava(env, values);
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeTrackCount(JNIEnv *, jclass, jlong handle)
{
  return static_cast<jint>(session_jni::Get(handle).GetTrack().size());
}

// From the position `from` on, four values each: latitude, longitude, height and the wall time in ms.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeTrack(JNIEnv * env, jclass,
                                                                                        jlong handle, jint from)
{
  auto const & session = session_jni::Get(handle);
  auto const & track = session.GetTrack();
  std::vector<double> values;
  for (size_t i = static_cast<size_t>(std::max(from, 0)); i < track.size(); ++i)
  {
    auto const & p = track[i];
    values.insert(values.end(), {p.m_lat, p.m_lon, session_jni::ToJava(p.m_altitude),
                                 static_cast<double>(session.ToWallMs(p.m_seconds)), p.m_startsStretch ? 1.0 : 0.0});
  }
  return session_jni::ToJava(env, values);
}

// See SessionNative.Summary for the layout.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_SessionNative_nativeSummary(JNIEnv * env, jclass,
                                                                                          jlong handle)
{
  using session_jni::ToJava;
  auto const & session = session_jni::Get(handle);
  auto const s = session.GetSummary();
  std::vector<double> values = {static_cast<double>(s.m_wallStartMs),
                                static_cast<double>(s.m_wallEndMs),
                                s.m_movingSeconds,
                                s.m_totalSeconds,
                                s.m_meters,
                                ToJava(s.m_ascent),
                                ToJava(s.m_descent),
                                ToJava(s.m_averageHeartRate),
                                ToJava(s.m_maxHeartRate),
                                static_cast<double>(s.m_pauses.size())};
  for (auto const & [from, to] : s.m_pauses)
    values.insert(values.end(),
                  {static_cast<double>(session.ToWallMs(from)), static_cast<double>(session.ToWallMs(to))});
  values.push_back(static_cast<double>(s.m_handLaps.size()));
  for (auto const & lap : s.m_handLaps)
    values.insert(values.end(), {lap.m_meters, lap.m_seconds});
  return ToJava(env, values);
}
}  // extern "C"
