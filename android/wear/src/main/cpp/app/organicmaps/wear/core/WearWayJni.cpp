#include "wearable/workout_route.hpp"

#include "app/organicmaps/wear/core/WearRouter.hpp"

#include <jni.h>

// The way done (WayNative.kt): which positions make it and how long it is, wearable::WorkoutRouteFilter.
namespace way_jni
{
wearable::WorkoutRouteFilter & Filter(jlong handle)
{
  return *reinterpret_cast<wearable::WorkoutRouteFilter *>(handle);
}
}  // namespace way_jni

extern "C"
{
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_WayNative_nativeCreate(JNIEnv *, jclass, jint type)
{
  return reinterpret_cast<jlong>(
      new wearable::WorkoutRouteFilter(wear::ToTrackVehicle(static_cast<wear::RouteType>(type))));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WayNative_nativeDestroy(JNIEnv *, jclass, jlong handle)
{
  delete &way_jni::Filter(handle);
}

// True when the position is kept for the way.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WayNative_nativeAdd(JNIEnv *, jclass, jlong handle,
                                                                              jdouble timestamp, jdouble lat,
                                                                              jdouble lon, jdouble accuracy)
{
  location::GpsInfo info;
  info.m_timestamp = timestamp;
  info.m_latitude = lat;
  info.m_longitude = lon;
  info.m_horizontalAccuracy = accuracy;
  return way_jni::Filter(handle).Add(info);
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WayNative_nativeMeters(JNIEnv *, jclass, jlong handle)
{
  return way_jni::Filter(handle).GetDistanceMeters();
}
}  // extern "C"
