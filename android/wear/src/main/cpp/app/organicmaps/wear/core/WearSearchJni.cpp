#include "app/organicmaps/wear/core/WearMap.hpp"
#include "app/organicmaps/wear/core/WearPlatform.hpp"

#include "wearable/place_search.hpp"

#include "geometry/mercator.hpp"

#include <jni.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

// The phone's search for the Kotlin side (WearMapNative.nativeSearch): results come on the search engine's thread
// and go to the listener of the latest search as little-endian buffers.
namespace search_jni
{
// MWMWatchSearch: the map's center with 5 km around it is the viewport of the search.
double constexpr kViewportMeters = 5000;

std::mutex g_mutex;
// The latest search's listener and the places it got, for nativePickFound.
jobject g_listener = nullptr;
jmethodID g_onResults = nullptr;
std::vector<wearable::FoundPlace> g_found;

std::string ToStdString(JNIEnv * env, jstring s)
{
  char const * chars = env->GetStringUTFChars(s, nullptr);
  std::string result(chars);
  env->ReleaseStringUTFChars(s, chars);
  return result;
}

// Per place: name, type, address, latitude, longitude, closed now, a map object.
std::vector<uint8_t> Write(std::vector<wearable::FoundPlace> const & places)
{
  std::vector<uint8_t> bytes;
  auto const raw = [&bytes](auto value)
  {
    auto const * p = reinterpret_cast<uint8_t const *>(&value);
    bytes.insert(bytes.end(), p, p + sizeof(value));
  };
  auto const str = [&](std::string const & s)
  {
    raw(static_cast<int32_t>(s.size()));
    bytes.insert(bytes.end(), s.begin(), s.end());
  };
  raw(static_cast<int32_t>(places.size()));
  for (auto const & place : places)
  {
    str(place.m_name);
    str(place.m_type);
    str(place.m_address);
    ms::LatLon const latLon = mercator::ToLatLon(place.m_point);
    raw(latLon.m_lat);
    raw(latLon.m_lon);
    bytes.push_back(place.m_isClosed ? 1 : 0);
    bytes.push_back(place.m_featureId.IsValid() ? 1 : 0);
  }
  return bytes;
}

// On the engine's thread.
void Deliver(std::vector<wearable::FoundPlace> results, bool finished)
{
  std::lock_guard lock(g_mutex);
  g_found = std::move(results);
  if (!g_listener)
    return;
  JNIEnv * env = wear::GetAttachedEnv();
  if (!env)
    return;
  auto const bytes = Write(g_found);
  jbyteArray array = env->NewByteArray(static_cast<jsize>(bytes.size()));
  env->SetByteArrayRegion(array, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte const *>(bytes.data()));
  env->CallVoidMethod(g_listener, g_onResults, array, static_cast<jboolean>(finished));
  env->DeleteLocalRef(array);
}
}  // namespace search_jni

extern "C"
{
// Keys of the phone's categories, in its order: their translated names are the queries.
JNIEXPORT jobjectArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeCategoryKeys(JNIEnv * env, jclass)
{
  auto const & keys = wearable::PlaceSearch::GetCategoryKeys();
  jclass const stringClass = env->FindClass("java/lang/String");
  jobjectArray array = env->NewObjectArray(static_cast<jsize>(keys.size()), stringClass, nullptr);
  for (size_t i = 0; i < keys.size(); ++i)
  {
    jstring const s = env->NewStringUTF(keys[i].c_str());
    env->SetObjectArrayElement(array, static_cast<jsize>(i), s);
    env->DeleteLocalRef(s);
  }
  env->DeleteLocalRef(stringClass);
  return array;
}

// Cancels the previous search; the listener gets this one's results.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSearch(JNIEnv * env, jclass, jlong handle,
                                                                                 jstring query, jboolean isCategory,
                                                                                 jboolean hasPosition, jdouble lat,
                                                                                 jdouble lon, jdouble centerLat,
                                                                                 jdouble centerLon, jobject listener)
{
  {
    std::lock_guard lock(search_jni::g_mutex);
    if (search_jni::g_listener)
      env->DeleteGlobalRef(search_jni::g_listener);
    search_jni::g_listener = env->NewGlobalRef(listener);
    jclass const listenerClass = env->GetObjectClass(listener);
    search_jni::g_onResults = env->GetMethodID(listenerClass, "onResults", "([BZ)V");
    env->DeleteLocalRef(listenerClass);
    search_jni::g_found.clear();
  }
  std::optional<m2::PointD> position;
  if (hasPosition)
    position = mercator::FromLatLon(lat, lon);
  auto const viewport =
      mercator::RectByCenterXYAndSizeInMeters(mercator::FromLatLon(centerLat, centerLon), search_jni::kViewportMeters);
  reinterpret_cast<wear::WearMap *>(handle)->GetSearch().Search(search_jni::ToStdString(env, query), isCategory,
                                                                position, viewport, &search_jni::Deliver);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeCancelSearch(JNIEnv * env, jclass,
                                                                                       jlong handle)
{
  reinterpret_cast<wear::WearMap *>(handle)->GetSearch().Cancel();
  std::lock_guard lock(search_jni::g_mutex);
  if (search_jni::g_listener)
    env->DeleteGlobalRef(search_jni::g_listener);
  search_jni::g_listener = nullptr;
}

// The found place at the point is picked for its page; false when it is not a map object.
// What an outing of the history is called (wearable::GetOutingName): its own name when it tells something, else the
// place nearest its start; empty where neither. On the map's thread.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeOutingName(JNIEnv * env, jclass,
                                                                                        jlong handle, jstring name,
                                                                                        jdouble lat, jdouble lon)
{
  auto & map = *reinterpret_cast<wear::WearMap *>(handle);
  auto const result =
      wearable::GetOutingName(map.GetDataSource(), search_jni::ToStdString(env, name), mercator::FromLatLon(lat, lon));
  return env->NewStringUTF(result.c_str());
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePickFound(JNIEnv *, jclass, jlong handle,
                                                                                        jdouble lat, jdouble lon)
{
  std::lock_guard lock(search_jni::g_mutex);
  m2::PointD const point = mercator::FromLatLon(lat, lon);
  for (auto const & place : search_jni::g_found)
  {
    if (place.m_featureId.IsValid() && place.m_point.EqualDxDy(point, mercator::kPointEqualityEps))
    {
      reinterpret_cast<wear::WearMap *>(handle)->SetPicked(place.m_featureId);
      return true;
    }
  }
  return false;
}
}  // extern "C"
