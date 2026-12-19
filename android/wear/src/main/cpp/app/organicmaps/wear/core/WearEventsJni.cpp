#include "wearable/workout_events.hpp"

#include "geometry/mercator.hpp"

#include <jni.h>

#include <optional>

// What a workout notices on its own (EventsNative.kt): wearable::workout_events.
namespace events_jni
{
using namespace wearable::workout_events;

struct Events
{
  std::optional<AutoPause> m_autoPause;
  std::optional<Laps> m_laps;
  std::optional<BackAtStart> m_backAtStart;
};

Events & Get(jlong handle)
{
  return *reinterpret_cast<Events *>(handle);
}

jdoubleArray ToJava(JNIEnv * env, Lap const & lap)
{
  jdouble const values[] = {static_cast<jdouble>(lap.m_number), lap.m_meters, lap.m_seconds};
  auto const result = env->NewDoubleArray(3);
  env->SetDoubleArrayRegion(result, 0, 3, values);
  return result;
}
}  // namespace events_jni

extern "C"
{
// Laps of `lapMeters`, none for 0.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_EventsNative_nativeCreate(JNIEnv *, jclass, jboolean autoPause,
                                                                                 jboolean bicycle, jdouble lapMeters)
{
  auto * events = new events_jni::Events();
  if (autoPause)
    events->m_autoPause.emplace(static_cast<bool>(bicycle));
  if (lapMeters > 0)
    events->m_laps.emplace(lapMeters);
  return reinterpret_cast<jlong>(events);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_EventsNative_nativeDestroy(JNIEnv *, jclass, jlong handle)
{
  delete &events_jni::Get(handle);
}

// AutoPause::Event: 0 none, 1 paused, 2 resumed.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_EventsNative_nativePosition(JNIEnv *, jclass, jlong handle,
                                                                                  jdouble lat, jdouble lon,
                                                                                  jdouble seconds, jdouble speed,
                                                                                  jdouble accuracy)
{
  auto & autoPause = events_jni::Get(handle).m_autoPause;
  return autoPause
             ? static_cast<jint>(autoPause->Update(mercator::FromLatLon(lat, lon), seconds, speed, accuracy).m_event)
             : 0;
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_EventsNative_nativeTick(JNIEnv *, jclass, jlong handle,
                                                                              jdouble seconds)
{
  auto & autoPause = events_jni::Get(handle).m_autoPause;
  return autoPause ? static_cast<jint>(autoPause->Tick(seconds).m_event) : 0;
}

// The number, the meters and the seconds of a lap that ended; null when none did.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_EventsNative_nativeLap(JNIEnv * env, jclass, jlong handle,
                                                                                     jdouble meters, jdouble seconds,
                                                                                     jboolean byHand)
{
  auto & laps = events_jni::Get(handle).m_laps;
  if (!laps)
    return nullptr;
  if (byHand)
    return events_jni::ToJava(env, laps->Mark(meters, seconds));
  auto const lap = laps->Update(meters, seconds);
  return lap ? events_jni::ToJava(env, *lap) : nullptr;
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_EventsNative_nativeSetStart(JNIEnv *, jclass, jlong handle,
                                                                                  jdouble lat, jdouble lon)
{
  events_jni::Get(handle).m_backAtStart.emplace(mercator::FromLatLon(lat, lon));
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_EventsNative_nativeIsBackAtStart(JNIEnv *, jclass,
                                                                                           jlong handle, jdouble lat,
                                                                                           jdouble lon, jdouble seconds)
{
  auto & back = events_jni::Get(handle).m_backAtStart;
  return back && back->Update(mercator::FromLatLon(lat, lon), seconds);
}
}  // extern "C"
