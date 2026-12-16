#include "wearable/power_policy.hpp"

#include "geometry/mercator.hpp"

#include <jni.h>

// Whether the user rests (RestNative.kt): wearable::StationaryDetector, the times in seconds of a clock that goes on
// while the watch sleeps.
namespace rest_jni
{
wearable::StationaryDetector & Detector(jlong handle)
{
  return *reinterpret_cast<wearable::StationaryDetector *>(handle);
}
}  // namespace rest_jni

extern "C"
{
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_RestNative_nativeCreate(JNIEnv *, jclass)
{
  return reinterpret_cast<jlong>(new wearable::StationaryDetector());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RestNative_nativeDestroy(JNIEnv *, jclass, jlong handle)
{
  delete &rest_jni::Detector(handle);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RestNative_nativeOnMotion(JNIEnv *, jclass, jlong handle,
                                                                                jboolean isStill, jdouble seconds)
{
  rest_jni::Detector(handle).OnMotion(isStill, seconds);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RestNative_nativeOnPosition(JNIEnv *, jclass, jlong handle,
                                                                                  jdouble lat, jdouble lon,
                                                                                  jdouble accuracy, jdouble seconds)
{
  rest_jni::Detector(handle).OnPosition(mercator::FromLatLon(lat, lon), accuracy, seconds);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RestNative_nativeTick(JNIEnv *, jclass, jlong handle,
                                                                            jdouble seconds)
{
  rest_jni::Detector(handle).Tick(seconds);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RestNative_nativeIsResting(JNIEnv *, jclass, jlong handle)
{
  return rest_jni::Detector(handle).IsStationary();
}
}  // extern "C"
