#include "app/organicmaps/wear/core/WearMap.hpp"
#include "app/organicmaps/wear/core/WearPlatform.hpp"

#include "wearable/power_policy.hpp"
#include "wearable/wearable_framework.hpp"

#include "base/sunrise_sunset.hpp"

#include <ctime>

#include <jni.h>

#include <bit>
#include <string>
#include <vector>

namespace
{
// WearMapNative.TextMeasurer.measure, looked up once.
jmethodID g_measureMethod = nullptr;

std::string ToString(JNIEnv * env, jstring s)
{
  char const * chars = env->GetStringUTFChars(s, nullptr);
  std::string result(chars);
  env->ReleaseStringUTFChars(s, chars);
  return result;
}

jbyteArray ToBytes(JNIEnv * env, void const * data, size_t size)
{
  jbyteArray array = env->NewByteArray(static_cast<jsize>(size));
  env->SetByteArrayRegion(array, 0, static_cast<jsize>(size), static_cast<jbyte const *>(data));
  return array;
}

wear::WearMap & Map(jlong handle)
{
  return *reinterpret_cast<wear::WearMap *>(handle);
}

wear::View MakeView(jdouble lat, jdouble lon, jdouble zoom, jint width, jint height, jdouble heading,
                    jfloat centerOffsetPx)
{
  return {lat, lon, zoom, static_cast<uint32_t>(width), static_cast<uint32_t>(height), heading, centerOffsetPx};
}

// Measures with the Paint that draws the labels (WearMapNative.TextMeasurer), on the render thread that
// called into the core; sizes are kept by the map between frames.
class JavaTextMeasurer : public cpu_render::TextMeasurer
{
public:
  JavaTextMeasurer(JNIEnv * env, jobject measurer, std::map<std::pair<std::string, float>, m2::PointF> & cache)
    : m_env(env)
    , m_measurer(measurer)
    , m_cache(cache)
  {}

  m2::PointF Measure(std::string const & text, float fontSize) const override
  {
    auto const key = std::make_pair(text, fontSize);
    if (auto const it = m_cache.find(key); it != m_cache.end())
      return it->second;
    if (m_cache.size() > 4096)
      m_cache.clear();
    jstring const jtext = m_env->NewStringUTF(text.c_str());
    jlong const packed = m_env->CallLongMethod(m_measurer, g_measureMethod, jtext, fontSize);
    m_env->DeleteLocalRef(jtext);
    // Width in the high 32 bits, height in the low ones, as float bits.
    m2::PointF const size(std::bit_cast<float>(static_cast<uint32_t>(static_cast<uint64_t>(packed) >> 32)),
                          std::bit_cast<float>(static_cast<uint32_t>(packed & 0xFFFFFFFF)));
    m_cache.emplace(key, size);
    return size;
  }

private:
  JNIEnv * m_env;
  jobject m_measurer;
  std::map<std::pair<std::string, float>, m2::PointF> & m_cache;
};
}  // namespace

extern "C"
{
JNIEXPORT jint JNI_OnLoad(JavaVM * vm, void *)
{
  wear::SetJavaVM(vm);
  JNIEnv * env = nullptr;
  if (vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK)
    return JNI_ERR;
  jclass const measurer = env->FindClass("app/organicmaps/wear/core/WearMapNative$TextMeasurer");
  if (!measurer)
    return JNI_ERR;
  g_measureMethod = env->GetMethodID(measurer, "measure", "(Ljava/lang/String;F)J");
  env->DeleteLocalRef(measurer);
  return g_measureMethod ? JNI_VERSION_1_6 : JNI_ERR;
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeInitPlatform(JNIEnv * env, jclass,
                                                                                       jstring apkPath,
                                                                                       jstring writableDir,
                                                                                       jstring tmpDir, jstring language)
{
  wear::WearPlatform::Instance().Initialize(ToString(env, apkPath), ToString(env, writableDir), ToString(env, tmpDir),
                                            ToString(env, language));
}

JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeCreate(JNIEnv * env, jclass,
                                                                                  jfloat visualScale, jstring language)
{
  return reinterpret_cast<jlong>(new wear::WearMap(visualScale, ToString(env, language)));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDestroy(JNIEnv *, jclass, jlong handle)
{
  delete reinterpret_cast<wear::WearMap *>(handle);
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeRegisterMaps(JNIEnv * env, jclass,
                                                                                       jlong handle, jstring dir)
{
  return static_cast<jint>(Map(handle).RegisterMaps(ToString(env, dir)));
}

JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeCountryMapsBounds(JNIEnv * env,
                                                                                                    jclass,
                                                                                                    jlong handle)
{
  std::vector<double> const bounds = Map(handle).GetCountryMapsBounds();
  jdoubleArray array = env->NewDoubleArray(static_cast<jsize>(bounds.size()));
  env->SetDoubleArrayRegion(array, 0, static_cast<jsize>(bounds.size()), bounds.data());
  return array;
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTileSizePx(JNIEnv *, jclass, jlong handle)
{
  return static_cast<jint>(Map(handle).GetTileSizePx());
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSymbolsPng(JNIEnv * env, jclass,
                                                                                           jlong handle)
{
  std::string const png = Map(handle).GetSymbolsPng();
  return ToBytes(env, png.data(), png.size());
}

JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeVisibleTiles(
    JNIEnv * env, jclass, jlong handle, jdouble lat, jdouble lon, jdouble zoom, jint width, jint height,
    jdouble heading, jfloat centerOffsetPx)
{
  std::vector<float> const tiles =
      Map(handle).GetVisibleTiles(MakeView(lat, lon, zoom, width, height, heading, centerOffsetPx));
  jfloatArray array = env->NewFloatArray(static_cast<jsize>(tiles.size()));
  env->SetFloatArrayRegion(array, 0, static_cast<jsize>(tiles.size()), tiles.data());
  return array;
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeRenderTile(JNIEnv * env, jclass,
                                                                                           jlong handle, jint x, jint y,
                                                                                           jint zoom)
{
  std::vector<uint8_t> const bytes = Map(handle).RenderTile(x, y, zoom);
  return ToBytes(env, bytes.data(), bytes.size());
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePlaceOverlays(
    JNIEnv * env, jclass, jlong handle, jdouble lat, jdouble lon, jdouble zoom, jint width, jint height,
    jdouble heading, jfloat centerOffsetPx, jobject measurer)
{
  wear::WearMap & map = Map(handle);
  JavaTextMeasurer const javaMeasurer(env, measurer, map.GetTextSizes());
  std::vector<uint8_t> const bytes =
      map.PlaceOverlays(MakeView(lat, lon, zoom, width, height, heading, centerOffsetPx), javaMeasurer);
  return ToBytes(env, bytes.data(), bytes.size());
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetStyle(JNIEnv *, jclass, jlong handle,
                                                                                       jboolean outdoors, jboolean dark)
{
  return Map(handle).SetStyle(outdoors, dark);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetTrails(JNIEnv *, jclass, jlong handle,
                                                                                    jboolean hiking, jboolean cycling)
{
  Map(handle).SetTrails(hiking, cycling);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetSubway(JNIEnv *, jclass, jlong handle,
                                                                                    jboolean visible)
{
  Map(handle).SetSubwayVisible(visible);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetTerrain(JNIEnv *, jclass, jlong handle,
                                                                                     jboolean visible)
{
  Map(handle).SetTerrainVisible(visible);
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeRegisterTerrain(JNIEnv * env, jclass,
                                                                                          jlong handle, jstring dir)
{
  return static_cast<jint>(Map(handle).RegisterTerrain(ToString(env, dir)));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetLargeFont(JNIEnv *, jclass, jlong handle,
                                                                                       jboolean large)
{
  Map(handle).SetLargeFont(large);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSet3dBuildings(JNIEnv *, jclass, jlong handle,
                                                                                         jboolean enabled)
{
  Map(handle).Set3dBuildings(enabled);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeInvalidateTiles(JNIEnv *, jclass,
                                                                                          jlong handle)
{
  Map(handle).InvalidateTiles();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetTransliteration(JNIEnv *, jclass,
                                                                                             jboolean enabled)
{
  wearable::WearableFramework::SetTransliteration(enabled);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetImperialUnits(JNIEnv *, jclass,
                                                                                           jboolean imperial)
{
  wearable::WearableFramework::SetImperialUnits(imperial);
}

// Whether the sun is down there now, for the automatic dark style (MWMWatchMap.isNightAt).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIsNight(JNIEnv *, jclass, jdouble lat,
                                                                                      jdouble lon)
{
  switch (GetDayTime(time(nullptr), lat, lon))
  {
  case DayTimeType::Day:
  case DayTimeType::PolarDay: return JNI_FALSE;
  case DayTimeType::Night:
  case DayTimeType::PolarNight: return JNI_TRUE;
  }
  return JNI_FALSE;
}

// The sensors and the frames for what the app does (wearable::GetPowerPlan): location accuracy (0 off, 1 coarse,
// 2 browse, 3 precise), distance filter, background location, compass, heading filter, draws the map, the least
// seconds between frames.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePowerPlan(
    JNIEnv * env, jclass, jboolean isVisible, jboolean isAlwaysOn, jboolean isMapShown, jboolean isActive,
    jboolean isStationary, jboolean isLowPower, jint thermal, jint gpsMode)
{
  wearable::PowerState state;
  state.m_isVisible = isVisible;
  state.m_isAlwaysOn = isAlwaysOn;
  state.m_isMapShown = isMapShown;
  state.m_isActive = isActive;
  state.m_isStationary = isStationary;
  state.m_isLowPower = isLowPower;
  state.m_thermal = static_cast<wearable::Thermal>(thermal);
  state.m_gpsMode = static_cast<wearable::GpsMode>(gpsMode);
  wearable::PowerPlan const plan = wearable::GetPowerPlan(state);
  double const values[] = {static_cast<double>(plan.m_location),  plan.m_distanceFilterMeters,
                           plan.m_backgroundLocation ? 1.0 : 0.0, plan.m_compass ? 1.0 : 0.0,
                           plan.m_headingFilterDegrees,           plan.m_drawsMap ? 1.0 : 0.0,
                           plan.m_minFrameIntervalSeconds};
  jdoubleArray array = env->NewDoubleArray(std::size(values));
  env->SetDoubleArrayRegion(array, 0, std::size(values), values);
  return array;
}
}  // extern "C"
