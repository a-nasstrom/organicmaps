#include "wearable/workout_analysis.hpp"
#include "wearable/workout_metrics.hpp"

#include <jni.h>

#include <cmath>
#include <limits>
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

// The summary of the samples: the seconds in each zone, the meters up and down, the fastest speed, the index of the
// fastest split (-1 for none), then the splits: the meters, the seconds and the average heart rate of each, NaN when it
// is not known.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_MetricsNative_nativeAnalysis(
    JNIEnv * env, jclass, jdoubleArray times, jdoubleArray distances, jdoubleArray altitudes, jdoubleArray heartRates,
    jdouble unitMeters, jdouble maxHeartRate)
{
  using namespace wearable;
  auto const seconds = metrics_jni::Doubles(env, times);
  auto const meters = metrics_jni::Doubles(env, distances);
  auto const heights = metrics_jni::Doubles(env, altitudes);
  auto const rates = metrics_jni::Doubles(env, heartRates);
  std::vector<WorkoutPoint> points(seconds.size());
  for (size_t i = 0; i < points.size(); ++i)
  {
    points[i].m_time = seconds[i];
    points[i].m_distance = meters[i];
    if (!std::isnan(heights[i]))
      points[i].m_altitude = heights[i];
    if (!std::isnan(rates[i]))
      points[i].m_heartRate = rates[i];
  }

  double constexpr kUnknown = std::numeric_limits<double>::quiet_NaN();
  std::vector<jdouble> values;
  for (double const zone : workout_analysis::GetZoneSeconds(points, maxHeartRate))
    values.push_back(zone);
  auto const terrain = workout_analysis::GetTerrain(points);
  values.push_back(terrain.m_uphillMeters);
  values.push_back(terrain.m_downhillMeters);
  values.push_back(workout_analysis::GetMaxSpeed(points));
  values.push_back(terrain.m_minAltitude.value_or(kUnknown));
  values.push_back(terrain.m_maxAltitude.value_or(kUnknown));
  auto const splits = workout_analysis::GetSplits(points, unitMeters);
  auto const fastest = workout_analysis::GetFastestSplit(splits, unitMeters);
  values.push_back(fastest ? static_cast<jdouble>(*fastest) : -1.0);
  for (auto const & split : splits)
  {
    values.push_back(split.m_meters);
    values.push_back(split.m_seconds);
    values.push_back(split.m_averageHeartRate.value_or(kUnknown));
  }
  auto const size = static_cast<jsize>(values.size());
  auto const result = env->NewDoubleArray(size);
  env->SetDoubleArrayRegion(result, 0, size, values.data());
  return result;
}
}  // extern "C"
