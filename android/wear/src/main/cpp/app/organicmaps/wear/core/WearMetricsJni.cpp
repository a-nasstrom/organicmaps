#include "wearable/workout_metrics.hpp"

#include <jni.h>

#include <cmath>
#include <string>
#include <vector>

// The metric pages of a workout and its live values (MetricsNative.kt): wearable::workout_metrics.
namespace metrics_jni
{
std::vector<jdouble> Doubles(JNIEnv * env, jdoubleArray array)
{
  std::vector<jdouble> values(env->GetArrayLength(array));
  env->GetDoubleArrayRegion(array, 0, static_cast<jsize>(values.size()), values.data());
  return values;
}
}  // namespace metrics_jni

extern "C"
{
// The pages the user set, or the kind's own when there are none or they are broken.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_MetricsNative_nativePages(JNIEnv * env, jclass, jstring kept,
                                                                                   jint kind, jboolean navigating)
{
  using namespace wearable;
  char const * chars = env->GetStringUTFChars(kept, nullptr);
  std::string const text(chars);
  env->ReleaseStringUTFChars(kept, chars);

  auto const workout = static_cast<WorkoutKind>(kind);
  auto const set = text.empty() ? std::nullopt : workout_metrics::FromString(text, workout, navigating);
  auto const pages = set ? *set : workout_metrics::GetDefaultPages(workout, navigating);
  auto const shown = workout_metrics::ToString(pages);
  return env->NewStringUTF(shown.c_str());
}

// What a field may become.
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_MetricsNative_nativeChoices(JNIEnv * env, jclass, jint kind,
                                                                                       jboolean navigating)
{
  std::vector<jint> choices;
  for (auto const metric : wearable::workout_metrics::GetChoices(static_cast<wearable::WorkoutKind>(kind), navigating))
    choices.push_back(static_cast<jint>(metric));
  auto const size = static_cast<jsize>(choices.size());
  auto const result = env->NewIntArray(size);
  env->SetIntArrayRegion(result, 0, size, choices.data());
  return result;
}

// Meters per second over the last half minute; negative when not known.
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_MetricsNative_nativeCurrentSpeed(JNIEnv * env, jclass,
                                                                                          jdoubleArray times,
                                                                                          jdoubleArray distances)
{
  auto const seconds = metrics_jni::Doubles(env, times);
  auto const meters = metrics_jni::Doubles(env, distances);
  std::vector<wearable::WorkoutPoint> points(seconds.size());
  for (size_t i = 0; i < points.size(); ++i)
  {
    points[i].m_time = seconds[i];
    points[i].m_distance = meters[i];
  }
  return wearable::workout_metrics::GetCurrentSpeed(points).value_or(-1.0);
}

// The climbing and the descending of the heights, NaN where not known; null without two heights.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_MetricsNative_nativeClimbs(JNIEnv * env, jclass,
                                                                                         jdoubleArray altitudes)
{
  std::vector<wearable::WorkoutPoint> points;
  for (auto const altitude : metrics_jni::Doubles(env, altitudes))
    if (!std::isnan(altitude))
      points.emplace_back().m_altitude = altitude;
  auto const climbs = wearable::workout_metrics::GetClimbs(points);
  if (!climbs)
    return nullptr;
  jdouble const values[] = {climbs->m_ascent, climbs->m_descent};
  auto const result = env->NewDoubleArray(2);
  env->SetDoubleArrayRegion(result, 0, 2, values);
  return result;
}

// From 1 to 5; 0 below the first.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_MetricsNative_nativeZone(JNIEnv *, jclass, jdouble heartRate,
                                                                               jdouble maxHeartRate)
{
  return static_cast<jint>(wearable::workout_metrics::GetZone(heartRate, maxHeartRate).value_or(0));
}
}  // extern "C"
