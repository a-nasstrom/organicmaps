#include "app/organicmaps/wear/core/Bytes.hpp"
#include "app/organicmaps/wear/core/WearMap.hpp"
#include "app/organicmaps/wear/core/WearPlatform.hpp"

#include "wearable/list_icons.hpp"
#include "wearable/look.hpp"
#include "wearable/navigation_screen.hpp"
#include "wearable/point_direction.hpp"
#include "wearable/position_heading.hpp"
#include "wearable/position_mark.hpp"
#include "wearable/power_policy.hpp"
#include "wearable/scale_ring.hpp"
#include "wearable/screen_lists.hpp"
#include "wearable/side_panel.hpp"
#include "wearable/tile_plan.hpp"
#include "wearable/wearable_framework.hpp"

#include "wearable/place_info.hpp"

#include "platform/distance.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <optional>

#include <jni.h>

#include <bit>
#include <string>
#include <vector>

namespace
{
// The values of a core enum as the numbers of a Kotlin enum in the same order.
template <typename T>
jintArray ToIntArray(JNIEnv * env, std::vector<T> const & values)
{
  std::vector<jint> numbers;
  numbers.reserve(values.size());
  for (auto const value : values)
    numbers.push_back(static_cast<jint>(value));
  jintArray array = env->NewIntArray(static_cast<jsize>(numbers.size()));
  env->SetIntArrayRegion(array, 0, static_cast<jsize>(numbers.size()), numbers.data());
  return array;
}

// WearMapNative.TextMeasurer.measure, looked up once.
jmethodID g_measureMethod = nullptr;

std::string ToString(JNIEnv * env, jstring s)
{
  char const * chars = env->GetStringUTFChars(s, nullptr);
  std::string result(chars);
  env->ReleaseStringUTFChars(s, chars);
  return result;
}

jdoubleArray ToDoubles(JNIEnv * env, std::vector<double> const & values)
{
  jdoubleArray array = env->NewDoubleArray(static_cast<jsize>(values.size()));
  env->SetDoubleArrayRegion(array, 0, static_cast<jsize>(values.size()), values.data());
  return array;
}

jbyteArray ToBytes(JNIEnv * env, void const * data, size_t size)
{
  jbyteArray array = env->NewByteArray(static_cast<jsize>(size));
  env->SetByteArrayRegion(array, 0, static_cast<jsize>(size), static_cast<jbyte const *>(data));
  return array;
}

// The group and the glyph's rect, nothing without an icon.
jintArray ToIntArray(JNIEnv * env, std::optional<wearable::ListIcon> const & icon)
{
  if (!icon)
    return ToIntArray(env, std::vector<int>());
  auto const rect = wearable::GetListGlyphRect(*icon);
  return ToIntArray(
      env, std::vector<float>{static_cast<float>(icon->m_group), rect.minX(), rect.minY(), rect.maxX(), rect.maxY()});
}

wear::WearMap & Map(jlong handle)
{
  return *reinterpret_cast<wear::WearMap *>(handle);
}

wearable::PointDirection & Direction(jlong direction)
{
  return *reinterpret_cast<wearable::PointDirection *>(direction);
}

wear::View MakeView(jdouble lat, jdouble lon, jdouble zoom, jint width, jint height, jdouble heading,
                    jfloat centerOffsetXPx, jfloat centerOffsetYPx, jdouble tiltDegrees, jint marginPx)
{
  return {lat,
          lon,
          zoom,
          static_cast<uint32_t>(width),
          static_cast<uint32_t>(height),
          heading,
          {centerOffsetXPx, centerOffsetYPx},
          tiltDegrees,
          static_cast<uint32_t>(marginPx)};
}

wearable::screen::Screen MakeScreen(JNIEnv * env, jfloatArray controls, jfloatArray screenArray)
{
  std::vector<float> values(env->GetArrayLength(controls));
  env->GetFloatArrayRegion(controls, 0, static_cast<jsize>(values.size()), values.data());
  float screen[4];
  env->GetFloatArrayRegion(screenArray, 0, 4, screen);
  wearable::screen::Screen result{m2::RectD(0, 0, screen[0], screen[1]), screen[2] != 0, {}, screen[3]};
  for (size_t i = 0; i + 3 < values.size(); i += 4)
  {
    result.m_controls.emplace_back(values[i], values[i + 1], std::max(values[i], values[i + 2]),
                                   std::max(values[i + 1], values[i + 3]));
  }
  return result;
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
  JNIEnv * env = nullptr;
  if (vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK || !wear::SetJavaVM(vm, env))
    return JNI_ERR;
  jclass const measurer = env->FindClass("app/organicmaps/wear/core/WearMapNative$TextMeasurer");
  if (!measurer)
    return JNI_ERR;
  g_measureMethod = env->GetMethodID(measurer, "measure", "(Ljava/lang/String;F)J");
  env->DeleteLocalRef(measurer);
  return g_measureMethod ? JNI_VERSION_1_6 : JNI_ERR;
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeInitPlatform(
    JNIEnv * env, jclass, jstring apkPath, jstring writableDir, jstring tmpDir, jstring languageTag)
{
  wear::WearPlatform::Instance().Initialize(ToString(env, apkPath), ToString(env, writableDir), ToString(env, tmpDir),
                                            ToString(env, languageTag));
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
    jdouble heading, jfloat centerOffsetXPx, jfloat centerOffsetYPx, jdouble tiltDegrees, jint marginPx)
{
  std::vector<float> const tiles = Map(handle).GetVisibleTiles(
      MakeView(lat, lon, zoom, width, height, heading, centerOffsetXPx, centerOffsetYPx, tiltDegrees, marginPx));
  jfloatArray array = env->NewFloatArray(static_cast<jsize>(tiles.size()));
  env->SetFloatArrayRegion(array, 0, static_cast<jsize>(tiles.size()), tiles.data());
  return array;
}

JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTilePlan(
    JNIEnv * env, jclass, jlong handle, jdouble lat, jdouble lon, jdouble zoom, jint width, jint height,
    jdouble heading, jfloat centerOffsetXPx, jfloat centerOffsetYPx, jdouble tiltDegrees, jint marginPx, jint step,
    jintArray rendered)
{
  std::vector<int32_t> keys(env->GetArrayLength(rendered));
  env->GetIntArrayRegion(rendered, 0, static_cast<jsize>(keys.size()), keys.data());
  std::vector<int32_t> const plan = Map(handle).GetTilePlan(
      MakeView(lat, lon, zoom, width, height, heading, centerOffsetXPx, centerOffsetYPx, tiltDegrees, marginPx),
      static_cast<wearable::TileStep>(step), keys);
  jintArray array = env->NewIntArray(static_cast<jsize>(plan.size()));
  env->SetIntArrayRegion(array, 0, static_cast<jsize>(plan.size()), plan.data());
  return array;
}

// Which tiles it is time for (wearable::TilePacer); never freed.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTilePacerCreate(JNIEnv *, jclass)
{
  return reinterpret_cast<jlong>(new wearable::TilePacer());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTilePacerOnZoom(JNIEnv *, jclass, jlong pacer,
                                                                                          jdouble now)
{
  reinterpret_cast<wearable::TilePacer *>(pacer)->OnZoom(now);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTilePacerOnDrag(JNIEnv *, jclass, jlong pacer,
                                                                                          jdouble now)
{
  reinterpret_cast<wearable::TilePacer *>(pacer)->OnDrag(now);
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTilePacerStep(JNIEnv *, jclass, jlong pacer,
                                                                                        jdouble now, jboolean isSaving)
{
  return static_cast<jint>(reinterpret_cast<wearable::TilePacer *>(pacer)->GetStep(now, isSaving));
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTilePacerSecondsToNext(JNIEnv *, jclass,
                                                                                                    jlong pacer,
                                                                                                    jdouble now,
                                                                                                    jboolean isSaving)
{
  return reinterpret_cast<wearable::TilePacer *>(pacer)->GetSecondsToNext(now, isSaving);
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
    jdouble heading, jfloat centerOffsetXPx, jfloat centerOffsetYPx, jdouble tiltDegrees, jint marginPx,
    jobject measurer)
{
  wear::WearMap & map = Map(handle);
  JavaTextMeasurer const javaMeasurer(env, measurer, map.GetTextSizes());
  std::vector<uint8_t> const bytes = map.PlaceOverlays(
      MakeView(lat, lon, zoom, width, height, heading, centerOffsetXPx, centerOffsetYPx, tiltDegrees, marginPx),
      javaMeasurer);
  return ToBytes(env, bytes.data(), bytes.size());
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetStyle(JNIEnv *, jclass, jlong handle,
                                                                                       jboolean outdoors, jint view)
{
  return Map(handle).SetStyle(outdoors, static_cast<wearable::View>(view));
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetOuting(
    JNIEnv *, jclass, jlong handle, jboolean isActive, jboolean hasPosition, jdouble lat, jdouble lon,
    jfloat freeWidthPx, jboolean isRoundScreen, jint widthPx, jint heightPx)
{
  wearable::Outing outing{static_cast<bool>(isActive),
                          {},
                          freeWidthPx,
                          static_cast<bool>(isRoundScreen),
                          {static_cast<float>(widthPx), static_cast<float>(heightPx)}};
  if (hasPosition)
    outing.m_position = mercator::FromLatLon(lat, lon);
  return Map(handle).SetOuting(outing);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetTrails(JNIEnv *, jclass, jlong handle,
                                                                                    jboolean hiking, jboolean cycling)
{
  Map(handle).SetTrails(hiking, cycling);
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

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeInvalidateTiles(JNIEnv *, jclass,
                                                                                          jlong handle)
{
  Map(handle).InvalidateTiles();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetImperialUnits(JNIEnv *, jclass,
                                                                                           jboolean imperial)
{
  wearable::WearableFramework::SetImperialUnits(imperial);
}

// The view now (wearable::View) by the appearance setting at the place, NaN when none is known, and in how many seconds
// to ask again, 0 for never (MWMWatchMap.currentView).
JNIEXPORT jlongArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeCurrentView(JNIEnv * env, jclass,
                                                                                            jint appearance,
                                                                                            jdouble lat, jdouble lon)
{
  time_t const now = time(nullptr);
  std::optional<ms::LatLon> place;
  if (!std::isnan(lat))
    place.emplace(lat, lon);
  auto const current = wearable::GetCurrentView(static_cast<wearable::Appearance>(appearance), place, now);
  jlong const values[] = {static_cast<jlong>(current.m_view),
                          current.m_until ? static_cast<jlong>(*current.m_until - now) : 0};
  jlongArray const result = env->NewLongArray(2);
  env->SetLongArrayRegion(result, 0, 2, values);
  return result;
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetMarks(
    JNIEnv * env, jclass, jlong handle, jdoubleArray lats, jdoubleArray lons, jintArray colors, jobjectArray names,
    jintArray shapes, jbooleanArray routePoints, jint chosen)
{
  jsize const count = env->GetArrayLength(lats);
  std::vector<double> latValues(count), lonValues(count);
  std::vector<jint> colorValues(count), shapeValues(count);
  std::vector<jboolean> routePointValues(count);
  env->GetBooleanArrayRegion(routePoints, 0, count, routePointValues.data());
  env->GetDoubleArrayRegion(lats, 0, count, latValues.data());
  env->GetDoubleArrayRegion(lons, 0, count, lonValues.data());
  env->GetIntArrayRegion(colors, 0, count, colorValues.data());
  env->GetIntArrayRegion(shapes, 0, count, shapeValues.data());
  std::vector<wearable::UserMark> marks;
  marks.reserve(count);
  for (jsize i = 0; i < count; ++i)
  {
    auto const name = static_cast<jstring>(env->GetObjectArrayElement(names, i));
    marks.push_back({mercator::FromLatLon(latValues[i], lonValues[i]), static_cast<uint32_t>(colorValues[i]),
                     ToString(env, name), routePointValues[i] != 0, static_cast<wearable::MarkShape>(shapeValues[i]),
                     i == chosen});
    env->DeleteLocalRef(name);
  }
  Map(handle).SetMarks(std::move(marks));
}

// The legs of a route by points, from DraftNative.nativeLines; empty bytes clear them.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetDraft(JNIEnv * env, jclass, jlong handle,
                                                                                   jbyteArray lines)
{
  std::vector<uint8_t> bytes(static_cast<size_t>(env->GetArrayLength(lines)));
  env->GetByteArrayRegion(lines, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte *>(bytes.data()));
  wear::ByteReader reader(std::move(bytes));
  std::vector<wearable::DraftLine> draft(reader.IsEmpty() ? 0 : static_cast<size_t>(reader.Raw<int32_t>()));
  for (auto & line : draft)
  {
    line.m_isDashed = reader.Raw<uint8_t>() != 0;
    line.m_points = reader.LatLons();
  }
  Map(handle).SetDraft(std::move(draft));
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeUserFrame(
    JNIEnv * env, jclass, jlong handle, jdouble lat, jdouble lon, jdouble zoom, jint width, jint height,
    jdouble heading, jfloat centerOffsetXPx, jfloat centerOffsetYPx, jdouble tiltDegrees, jint marginPx)
{
  std::vector<uint8_t> const bytes = Map(handle).GetUserFrame(
      MakeView(lat, lon, zoom, width, height, heading, centerOffsetXPx, centerOffsetYPx, tiltDegrees, marginPx));
  return ToBytes(env, bytes.data(), bytes.size());
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePlaceAt(JNIEnv * env, jclass,
                                                                                        jlong handle, jfloat x,
                                                                                        jfloat y, jfloat radiusPx,
                                                                                        jfloat iconRadiusPx)
{
  std::vector<uint8_t> const bytes = Map(handle).PlaceAt(x, y, radiusPx, iconRadiusPx);
  return ToBytes(env, bytes.data(), bytes.size());
}

// The controls and the screen as nativeFreeArea has them.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_OtherWaysNative_nativeSetControls(JNIEnv * env, jclass,
                                                                                        jlong handle,
                                                                                        jfloatArray controls,
                                                                                        jfloatArray screen)
{
  Map(handle).SetOtherWaysScreen(MakeScreen(env, controls, screen));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_OtherWaysNative_nativeAt(JNIEnv *, jclass, jlong handle, jfloat x,
                                                                               jfloat y, jfloat radiusPx)
{
  return Map(handle).GetOtherWayAt(x, y, radiusPx);
}

// The position is NaN while not known. `stops`: the latitude and the longitude of each in turn. `direction`: those of
// the point the direction to which is shown, empty without one.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePick(
    JNIEnv * env, jclass, jlong handle, jdouble lat, jdouble lon, jdouble zoom, jdouble positionLat,
    jdouble positionLon, jdoubleArray stops, jobjectArray stopNames, jdoubleArray direction, jstring directionName)
{
  std::optional<ms::LatLon> position;
  if (!std::isnan(positionLat))
    position.emplace(positionLat, positionLon);
  std::vector<double> points(env->GetArrayLength(stops));
  env->GetDoubleArrayRegion(stops, 0, static_cast<jsize>(points.size()), points.data());
  std::vector<wearable::PickStop> pickStops;
  for (jsize i = 0; i < env->GetArrayLength(stopNames); ++i)
  {
    auto const name = static_cast<jstring>(env->GetObjectArrayElement(stopNames, i));
    pickStops.push_back({mercator::FromLatLon(points[2 * i], points[2 * i + 1]), ToString(env, name)});
    env->DeleteLocalRef(name);
  }
  std::optional<wearable::PointDirection::Target> target;
  if (env->GetArrayLength(direction) != 0)
  {
    std::array<double, 2> point;
    env->GetDoubleArrayRegion(direction, 0, point.size(), point.data());
    target = {{point[0], point[1]}, ToString(env, directionName)};
  }
  std::vector<uint8_t> const bytes = Map(handle).Pick(lat, lon, zoom, position, pickStops, target);
  return ToBytes(env, bytes.data(), bytes.size());
}

// wearable::MayRemoveStop.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMayRemoveStop(JNIEnv *, jclass,
                                                                                            jboolean isRoutePlanned,
                                                                                            jboolean isRouteFollowed,
                                                                                            jboolean isAlongTrack)
{
  return wearable::MayRemoveStop(isRoutePlanned, isRouteFollowed, isAlongTrack);
}

// `way`: the latitude and the longitude in turn of the start, the stops and the finish.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeStopIndex(JNIEnv * env, jclass,
                                                                                    jdoubleArray way, jdouble lat,
                                                                                    jdouble lon)
{
  std::vector<double> values(env->GetArrayLength(way));
  CHECK_GREATER_OR_EQUAL(values.size(), 4, ("The start and the finish"));
  env->GetDoubleArrayRegion(way, 0, static_cast<jsize>(values.size()), values.data());
  std::vector<m2::PointD> points;
  for (size_t i = 0; i + 1 < values.size(); i += 2)
    points.push_back(mercator::FromLatLon(values[i], values[i + 1]));
  std::vector<m2::PointD> const stops(points.begin() + 1, points.end() - 1);
  return static_cast<jint>(
      wearable::GetStopIndex(points.front(), stops, points.back(), mercator::FromLatLon(lat, lon)));
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeStopLetter(JNIEnv * env, jclass,
                                                                                        jint index,
                                                                                        jboolean isStartMarked)
{
  return env->NewStringUTF(wearable::GetStopLetter(static_cast<size_t>(index), isStartMarked == JNI_TRUE).c_str());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeResetPick(JNIEnv *, jclass, jlong handle)
{
  Map(handle).ResetPick();
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePickMark(JNIEnv * env, jclass,
                                                                                         jint view, jboolean hasTarget)
{
  std::vector<uint8_t> const bytes =
      wear::WearMap::GetPickMark(static_cast<wearable::View>(view), static_cast<bool>(hasTarget));
  return ToBytes(env, bytes.data(), bytes.size());
}

// The direction to a point (wearable::PointDirection), from what was saved; never freed.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDirectionCreate(JNIEnv * env, jclass,
                                                                                           jstring saved)
{
  return reinterpret_cast<jlong>(new wearable::PointDirection(wearable::PointDirection::Restore(ToString(env, saved))));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDirectionSet(JNIEnv * env, jclass,
                                                                                       jlong direction, jdouble lat,
                                                                                       jdouble lon, jstring name)
{
  Direction(direction).Set({lat, lon}, ToString(env, name));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDirectionClear(JNIEnv *, jclass,
                                                                                         jlong direction)
{
  Direction(direction).Clear();
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDirectionSave(JNIEnv * env, jclass,
                                                                                           jlong direction)
{
  return env->NewStringUTF(Direction(direction).Save().c_str());
}

// Latitude and longitude, empty without a target.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDirectionTarget(JNIEnv * env, jclass,
                                                                                                  jlong direction)
{
  auto const & target = Direction(direction).GetTarget();
  if (!target)
    return ToDoubles(env, {});
  return ToDoubles(env, {target->m_point.m_lat, target->m_point.m_lon});
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDirectionName(JNIEnv * env, jclass,
                                                                                           jlong direction)
{
  auto const & target = Direction(direction).GetTarget();
  return env->NewStringUTF(target ? target->m_name.c_str() : "");
}

// `marks`: of the target's mark and of the one at the edge in turn, whether it is shown, x, y.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIsOnDirectionMark(JNIEnv * env, jclass,
                                                                                                jdoubleArray marks,
                                                                                                jfloat x, jfloat y,
                                                                                                jfloat radiusPx)
{
  std::array<double, 6> values;
  CHECK_EQUAL(env->GetArrayLength(marks), static_cast<jsize>(values.size()), ());
  env->GetDoubleArrayRegion(marks, 0, values.size(), values.data());
  wearable::DirectionMarks shown;
  if (values[0] != 0)
    shown.m_target = {values[1], values[2]};
  if (values[3] != 0)
    shown.m_edge = {values[4], values[5]};
  return wearable::IsOnDirectionMark(shown, {x, y}, radiusPx);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDirectionOnPosition(JNIEnv *, jclass,
                                                                                                  jlong direction,
                                                                                                  jdouble lat,
                                                                                                  jdouble lon)
{
  return Direction(direction).OnPosition({lat, lon});
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDirectionDistance(JNIEnv * env, jclass,
                                                                                               jlong direction,
                                                                                               jdouble lat, jdouble lon)
{
  return env->NewStringUTF(Direction(direction).GetDistance({lat, lon}).c_str());
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDirectionMark(JNIEnv * env, jclass,
                                                                                              jint view,
                                                                                              jboolean isEdge)
{
  std::vector<uint8_t> const bytes =
      wear::WearMap::GetDirectionMark(static_cast<wearable::View>(view), static_cast<bool>(isEdge));
  return ToBytes(env, bytes.data(), bytes.size());
}

// `points`: the target's latitude and longitude, then the position's once it is known. `text`: its width and height,
// then the frame of the way's name when there is one.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDirectionMarks(
    JNIEnv * env, jclass, jlong handle, jdouble lat, jdouble lon, jdouble zoom, jint width, jint height,
    jdouble heading, jfloat centerOffsetXPx, jfloat centerOffsetYPx, jdouble tiltDegrees, jdoubleArray points,
    jfloatArray controls, jfloatArray screen, jdouble panelWidth, jfloatArray text)
{
  double p[4];
  bool const hasPosition = env->GetArrayLength(points) == 4;
  env->GetDoubleArrayRegion(points, 0, hasPosition ? 4 : 2, p);
  std::optional<ms::LatLon> position;
  if (hasPosition)
    position.emplace(p[2], p[3]);
  float t[6];
  bool const hasName = env->GetArrayLength(text) == 6;
  env->GetFloatArrayRegion(text, 0, hasName ? 6 : 2, t);
  std::optional<m2::RectD> wayName;
  if (hasName)
    wayName.emplace(t[2], t[3], t[4], t[5]);
  return ToDoubles(env, Map(handle).GetDirectionMarks(MakeView(lat, lon, zoom, width, height, heading, centerOffsetXPx,
                                                               centerOffsetYPx, tiltDegrees, 0 /* marginPx */),
                                                      {p[0], p[1]}, position, MakeScreen(env, controls, screen),
                                                      panelWidth, m2::PointD(t[0], t[1]), wayName));
}

// wearable::kPickStepSeconds.
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePickStepSeconds(JNIEnv *, jclass)
{
  return wearable::kPickStepSeconds;
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePickedInfo(JNIEnv * env, jclass,
                                                                                           jlong handle,
                                                                                           jstring language)
{
  std::vector<uint8_t> const bytes = Map(handle).GetPickedInfo(ToString(env, language));
  return ToBytes(env, bytes.data(), bytes.size());
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeElevation(JNIEnv *, jclass, jlong handle,
                                                                                       jdouble lat, jdouble lon)
{
  return Map(handle).GetElevation(lat, lon);
}

// The point in the phone's place page formats (wearable::FormatCoordinates).
JNIEXPORT jobjectArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeFormatCoordinates(JNIEnv * env,
                                                                                                    jclass, jdouble lat,
                                                                                                    jdouble lon)
{
  std::vector<std::string> const formats = wearable::FormatCoordinates({lat, lon});
  jclass const stringClass = env->FindClass("java/lang/String");
  jobjectArray array = env->NewObjectArray(static_cast<jsize>(formats.size()), stringClass, nullptr);
  for (size_t i = 0; i < formats.size(); ++i)
  {
    jstring const s = env->NewStringUTF(formats[i].c_str());
    env->SetObjectArrayElement(array, static_cast<jsize>(i), s);
    env->DeleteLocalRef(s);
  }
  env->DeleteLocalRef(stringClass);
  return array;
}

// Whether it is open now (wearable::OpeningHoursStatus::State) and the time of the next change in seconds, 0 when
// not known.
JNIEXPORT jlongArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeOpeningHoursStatus(JNIEnv * env, jclass,
                                                                                                   jstring hours,
                                                                                                   jlong now)
{
  auto const status = wearable::GetOpeningHoursStatus(ToString(env, hours), static_cast<std::time_t>(now));
  jlong const values[] = {static_cast<jlong>(status.m_state), static_cast<jlong>(status.m_nextChange)};
  jlongArray array = env->NewLongArray(2);
  env->SetLongArrayRegion(array, 0, 2, values);
  return array;
}

// The week from today (osmoh::Weekday, Sunday 1): per row the first and last day, all day, the shifts' count and
// their minutes from midnight; null when the hours cannot be listed so.
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeWeekSchedule(JNIEnv * env, jclass,
                                                                                            jstring hours, jint today)
{
  auto const rows = wearable::GetWeekSchedule(ToString(env, hours), static_cast<osmoh::Weekday>(today));
  if (!rows)
    return nullptr;
  std::vector<jint> values;
  for (auto const & row : *rows)
  {
    values.insert(values.end(), {static_cast<jint>(row.m_firstDay), static_cast<jint>(row.m_lastDay),
                                 row.m_allDay ? 1 : 0, static_cast<jint>(row.m_shifts.size())});
    for (auto const & [from, to] : row.m_shifts)
      values.insert(values.end(), {from, to});
  }
  jintArray array = env->NewIntArray(static_cast<jsize>(values.size()));
  env->SetIntArrayRegion(array, 0, static_cast<jsize>(values.size()), values.data());
  return array;
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeRegisterMap(JNIEnv * env, jclass,
                                                                                          jlong handle, jstring path)
{
  return Map(handle).RegisterMap(ToString(env, path));
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDeregisterMap(JNIEnv * env, jclass,
                                                                                            jlong handle, jstring path)
{
  return Map(handle).DeregisterMap(ToString(env, path));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDeregisterTerrain(JNIEnv * env, jclass,
                                                                                            jlong handle,
                                                                                            jobjectArray ids)
{
  std::vector<std::string> blockIds;
  for (jsize i = 0; i < env->GetArrayLength(ids); ++i)
  {
    auto const id = static_cast<jstring>(env->GetObjectArrayElement(ids, i));
    blockIds.push_back(ToString(env, id));
    env->DeleteLocalRef(id);
  }
  Map(handle).DeregisterTerrain(blockIds);
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMapVersions(JNIEnv * env, jclass,
                                                                                            jlong handle)
{
  std::vector<uint8_t> const bytes = Map(handle).GetMapVersions();
  return ToBytes(env, bytes.data(), bytes.size());
}

JNIEXPORT jobjectArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeBrokenMaps(JNIEnv * env, jclass,
                                                                                             jlong handle)
{
  std::vector<std::string> const ids = Map(handle).GetBrokenMaps();
  jclass const stringClass = env->FindClass("java/lang/String");
  jobjectArray array = env->NewObjectArray(static_cast<jsize>(ids.size()), stringClass, nullptr);
  for (size_t i = 0; i < ids.size(); ++i)
  {
    jstring const s = env->NewStringUTF(ids[i].c_str());
    env->SetObjectArrayElement(array, static_cast<jsize>(i), s);
    env->DeleteLocalRef(s);
  }
  env->DeleteLocalRef(stringClass);
  return array;
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMissingMapAt(JNIEnv * env, jclass,
                                                                                             jlong handle, jdouble lat,
                                                                                             jdouble lon)
{
  std::vector<uint8_t> const bytes = Map(handle).GetMissingMapAt(lat, lon);
  return ToBytes(env, bytes.data(), bytes.size());
}

// As the phone formats a distance and a height in the units of the settings.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeFormatDistance(JNIEnv * env, jclass,
                                                                                            jdouble meters)
{
  return env->NewStringUTF(platform::Distance::CreateFormatted(meters).ToString().c_str());
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDistanceBetween(
    JNIEnv * env, jclass, jdouble fromLat, jdouble fromLon, jdouble toLat, jdouble toLon)
{
  return env->NewStringUTF(wearable::FormatDistance({fromLat, fromLon}, {toLat, toLon}).c_str());
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeFormatAltitude(JNIEnv * env, jclass,
                                                                                            jdouble meters)
{
  return env->NewStringUTF(wearable::screen::GetHeightText(meters).c_str());
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeKeepSign(JNIEnv * env, jclass,
                                                                                      jstring text)
{
  return env->NewStringUTF(wearable::screen::KeepSign(ToString(env, text)).c_str());
}

// The sensors and the frames for what the app does (wearable::GetPowerPlan): location accuracy (0 off, 1 coarse,
// 2 browse, 3 precise), distance filter, background location, compass, heading filter, draws the map, the least
// seconds between frames, follows the accuracy, the map rests.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePowerPlan(
    JNIEnv * env, jclass, jboolean isVisible, jboolean isAlwaysOn, jboolean isMapShown, jboolean isMapCovered,
    jboolean isActive, jboolean isStationary, jboolean isLowPower, jint thermal, jint gpsMode)
{
  wearable::PowerState state;
  state.m_isVisible = isVisible;
  state.m_isAlwaysOn = isAlwaysOn;
  state.m_isMapShown = isMapShown;
  state.m_isMapCovered = isMapCovered;
  state.m_isActive = isActive;
  state.m_isStationary = isStationary;
  state.m_isLowPower = isLowPower;
  state.m_thermal = static_cast<wearable::Thermal>(thermal);
  state.m_gpsMode = static_cast<wearable::GpsMode>(gpsMode);
  wearable::PowerPlan const plan = wearable::GetPowerPlan(state);
  double const values[] = {
      static_cast<double>(plan.m_location), plan.m_distanceFilterMeters,        plan.m_backgroundLocation ? 1.0 : 0.0,
      plan.m_compass ? 1.0 : 0.0,           plan.m_headingFilterDegrees,        plan.m_drawsMap ? 1.0 : 0.0,
      plan.m_minFrameIntervalSeconds,       plan.m_followsAccuracy ? 1.0 : 0.0, plan.m_mapRests ? 1.0 : 0.0};
  jdoubleArray array = env->NewDoubleArray(std::size(values));
  env->SetDoubleArrayRegion(array, 0, std::size(values), values);
  return array;
}

// The user's position on the map (wearable/position_mark.hpp): the dot off navigation, the arrow navigating while
// moving, dimmed when lost; moving and lost by the workout's own stop (wearable::PositionTracker).
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTrackerCreate(JNIEnv *, jclass)
{
  return reinterpret_cast<jlong>(new wearable::PositionTracker());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTrackerBicycle(JNIEnv *, jclass,
                                                                                         jlong tracker,
                                                                                         jboolean bicycle)
{
  reinterpret_cast<wearable::PositionTracker *>(tracker)->SetBicycle(bicycle);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTrackerPlan(JNIEnv *, jclass, jlong tracker,
                                                                                      jdouble meters, jboolean resting,
                                                                                      jdouble seconds)
{
  reinterpret_cast<wearable::PositionTracker *>(tracker)->SetPlan(meters, resting, seconds);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTrackerMotion(JNIEnv *, jclass, jlong tracker,
                                                                                        jint motion)
{
  // 1 still, 0 moving, -1 not known (SessionNative.motionCode).
  reinterpret_cast<wearable::PositionTracker *>(tracker)->SetMotion(motion < 0 ? std::nullopt
                                                                               : std::optional<bool>(motion == 1));
}

// NaN for an unknown speed or accuracy.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTrackerFix(JNIEnv *, jclass, jlong tracker,
                                                                                     jdouble lat, jdouble lon,
                                                                                     jdouble seconds, jdouble accuracy,
                                                                                     jdouble speed,
                                                                                     jdouble speedAccuracy)
{
  auto const known = [](double value) { return std::isnan(value) ? std::nullopt : std::optional<double>(value); };
  reinterpret_cast<wearable::PositionTracker *>(tracker)->OnFix(lat, lon, seconds, std::isnan(accuracy) ? -1 : accuracy,
                                                                known(speed), known(speedAccuracy));
}

// At the time, after a stop by the silence due: 1 moving, 1 lost, the next change's seconds (NaN for none).
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTrackerState(JNIEnv * env, jclass,
                                                                                               jlong tracker,
                                                                                               jdouble seconds)
{
  auto & t = *reinterpret_cast<wearable::PositionTracker *>(tracker);
  t.Tick(seconds);
  double const values[] = {t.IsMoving(seconds) ? 1.0 : 0.0, t.IsLost(seconds) ? 1.0 : 0.0,
                           t.GetNextChange(seconds).value_or(std::nan(""))};
  jdoubleArray array = env->NewDoubleArray(3);
  env->SetDoubleArrayRegion(array, 0, 3, values);
  return array;
}

// Which mark is at the position (wearable::PositionMarker); never freed.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMarkerCreate(JNIEnv *, jclass)
{
  return reinterpret_cast<jlong>(new wearable::PositionMarker());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMarkerAim(JNIEnv *, jclass, jlong marker,
                                                                                    jboolean isOuting,
                                                                                    jdouble wayCourse, jdouble look,
                                                                                    jdouble lastWay,
                                                                                    jboolean isMapTurned)
{
  reinterpret_cast<wearable::PositionMarker *>(marker)->Aim(isOuting, wayCourse, look, lastWay, isMapTurned);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMarkerStep(JNIEnv *, jclass, jlong marker,
                                                                                     jdouble seconds)
{
  reinterpret_cast<wearable::PositionMarker *>(marker)->Step(seconds);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMarkerIsSettled(JNIEnv *, jclass,
                                                                                              jlong marker)
{
  return reinterpret_cast<wearable::PositionMarker *>(marker)->IsSettled();
}

// The latest fix's accuracy in meters, not positive when not known; whether the circle changed.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMarkerSetAccuracy(JNIEnv *, jclass,
                                                                                                jlong marker,
                                                                                                jdouble meters,
                                                                                                jdouble seconds)
{
  return reinterpret_cast<wearable::PositionMarker *>(marker)->SetAccuracy(meters, seconds);
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeAccuracyRadius(JNIEnv *, jclass,
                                                                                            jdouble radius,
                                                                                            jdouble width,
                                                                                            jdouble height)
{
  return wearable::GetAccuracyRadius(radius, width, height);
}

// The fields of wearable::PositionMark in their order, the meters of the circle of the accuracy, 0 for none.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMarkerGet(JNIEnv * env, jclass,
                                                                                            jlong marker, jint view)
{
  auto const & positionMarker = *reinterpret_cast<wearable::PositionMarker *>(marker);
  auto const mark = positionMarker.Get(static_cast<wearable::View>(view));
  double const values[] = {mark.m_dotRadius,   mark.m_arrowSize,
                           mark.m_arrowOffset, mark.m_angle,
                           mark.m_edge,        mark.m_hasAccuracy ? positionMarker.GetAccuracyMeters() : 0.0};
  jdoubleArray array = env->NewDoubleArray(std::size(values));
  env->SetDoubleArrayRegion(array, 0, std::size(values), values);
  return array;
}

// What both watch apps list and in which order (wearable/screen_lists.hpp): numbers of the core's enums.
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMenu(
    JNIEnv * env, jclass, jboolean isActive, jboolean hasPhoneRoute, jboolean isPhoneGuiding, jboolean isRecording,
    jboolean hasPosition, jboolean hasDirection)
{
  return ToIntArray(env, wearable::screen::GetMenu({.m_isActive = static_cast<bool>(isActive),
                                                    .m_hasPhoneRoute = static_cast<bool>(hasPhoneRoute),
                                                    .m_isPhoneGuiding = static_cast<bool>(isPhoneGuiding),
                                                    .m_isRecording = static_cast<bool>(isRecording),
                                                    .m_hasPosition = static_cast<bool>(hasPosition),
                                                    .m_hasDirection = static_cast<bool>(hasDirection)}));
}

JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeOutingMenu(
    JNIEnv * env, jclass, jboolean isPhoneGuiding, jboolean hasPosition, jboolean hasDirection, jboolean canSkipStop)
{
  return ToIntArray(env, wearable::screen::GetOutingMenu({.m_isPhoneGuiding = static_cast<bool>(isPhoneGuiding),
                                                          .m_hasPosition = static_cast<bool>(hasPosition),
                                                          .m_hasDirection = static_cast<bool>(hasDirection),
                                                          .m_canSkipStop = static_cast<bool>(canSkipStop)}));
}

JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePlaceActions(
    JNIEnv * env, jclass, jint phase, jboolean isRecording, jboolean isAlongTrack, jint wantedEnd,
    jboolean isRoutePoint, jboolean isDirectionTarget, jboolean hasPhoneRoute, jboolean isMarked,
    jboolean canGoByPoints, jboolean isOnPage)
{
  auto const end = wantedEnd < 0 ? std::nullopt : std::optional(static_cast<wearable::RouteEnd>(wantedEnd));
  return ToIntArray(env,
                    wearable::screen::GetPlaceActions({.m_phase = static_cast<wearable::screen::OutingPhase>(phase),
                                                       .m_isRecording = static_cast<bool>(isRecording),
                                                       .m_isAlongTrack = static_cast<bool>(isAlongTrack),
                                                       .m_wantedEnd = end,
                                                       .m_isRoutePoint = static_cast<bool>(isRoutePoint),
                                                       .m_isDirectionTarget = static_cast<bool>(isDirectionTarget),
                                                       .m_hasPhoneRoute = static_cast<bool>(hasPhoneRoute),
                                                       .m_canGoByPoints = static_cast<bool>(canGoByPoints),
                                                       .m_isOnPage = static_cast<bool>(isOnPage),
                                                       .m_isMarked = static_cast<bool>(isMarked)}));
}

JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSettings(JNIEnv * env, jclass)
{
  return ToIntArray(env, wearable::screen::GetSettings(true /* hasHealthConnect */));
}

JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativePages(JNIEnv * env, jclass,
                                                                                     jboolean hasAhead,
                                                                                     jboolean hasMoreFields,
                                                                                     jboolean hasRouteHeights,
                                                                                     jint heights, jint heartRates)
{
  return ToIntArray(env, wearable::screen::GetPages({.m_hasAhead = static_cast<bool>(hasAhead),
                                                     .m_hasMoreFields = static_cast<bool>(hasMoreFields),
                                                     .m_hasRouteHeights = static_cast<bool>(hasRouteHeights),
                                                     .m_heights = static_cast<size_t>(heights),
                                                     .m_heartRates = static_cast<size_t>(heartRates)}));
}

// What tells a round trip apart in its list: the name of its stop nearest the middle of its way; empty for none.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeLoopPlace(JNIEnv * env, jclass,
                                                                                       jobjectArray stopNames)
{
  std::vector<std::string> names;
  jsize const count = env->GetArrayLength(stopNames);
  for (jsize i = 0; i < count; ++i)
  {
    auto const name = static_cast<jstring>(env->GetObjectArrayElement(stopNames, i));
    char const * chars = env->GetStringUTFChars(name, nullptr);
    names.emplace_back(chars);
    env->ReleaseStringUTFChars(name, chars);
    env->DeleteLocalRef(name);
  }
  return env->NewStringUTF(wearable::screen::GetLoopPlace(names).c_str());
}

// The numbers of the wheels (wearable::screen::GetLoopLengths and the others).
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeLoopLengths(JNIEnv * env, jclass,
                                                                                           jboolean isBicycle)
{
  return ToIntArray(env, wearable::screen::GetLoopLengths(isBicycle));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeLoopLength(JNIEnv *, jclass,
                                                                                     jboolean isBicycle, jint length)
{
  return wearable::screen::GetLoopLength(isBicycle, length);
}

JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMaxHeartRates(JNIEnv * env, jclass)
{
  return ToIntArray(env, wearable::screen::GetMaxHeartRates());
}

// The watch's look and the user's way, smoothed as on watchOS (wearable::PositionHeading); never freed.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingCreate(JNIEnv *, jclass)
{
  return reinterpret_cast<jlong>(new wearable::PositionHeading());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingCompassFilter(JNIEnv *, jclass,
                                                                                               jlong heading,
                                                                                               jdouble degrees)
{
  reinterpret_cast<wearable::PositionHeading *>(heading)->SetCompassFilter(degrees);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingDistanceFilter(JNIEnv *, jclass,
                                                                                                jlong heading,
                                                                                                jdouble meters)
{
  reinterpret_cast<wearable::PositionHeading *>(heading)->SetDistanceFilter(meters);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingCompass(JNIEnv *, jclass,
                                                                                             jlong heading,
                                                                                             jdouble degrees,
                                                                                             jdouble seconds)
{
  return reinterpret_cast<wearable::PositionHeading *>(heading)->OnCompass(degrees, seconds);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingStopCompass(JNIEnv *, jclass,
                                                                                             jlong heading)
{
  reinterpret_cast<wearable::PositionHeading *>(heading)->StopCompass();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingMoving(JNIEnv *, jclass, jlong heading,
                                                                                        jboolean isMoving,
                                                                                        jdouble seconds)
{
  reinterpret_cast<wearable::PositionHeading *>(heading)->SetMoving(static_cast<bool>(isMoving), seconds);
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingWayCourse(JNIEnv *, jclass,
                                                                                              jlong heading,
                                                                                              jdouble routeCourse)
{
  return reinterpret_cast<wearable::PositionHeading *>(heading)->GetWayCourse(routeCourse);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingStillAlong(JNIEnv *, jclass,
                                                                                                jlong heading,
                                                                                                jdouble routeCourse)
{
  return reinterpret_cast<wearable::PositionHeading const *>(heading)->IsStillAlong(routeCourse);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingOuting(JNIEnv *, jclass, jlong heading,
                                                                                        jboolean isOuting)
{
  reinterpret_cast<wearable::PositionHeading *>(heading)->SetOuting(isOuting);
}

// NaN for an unknown accuracy, course or speed.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingFix(JNIEnv *, jclass, jlong heading,
                                                                                     jdouble lat, jdouble lon,
                                                                                     jdouble accuracy, jdouble course,
                                                                                     jdouble speed, jdouble seconds)
{
  auto const known = [](double value) { return std::isnan(value) ? -1.0 : value; };
  reinterpret_cast<wearable::PositionHeading *>(heading)->OnFix(lat, lon, known(accuracy), known(course), known(speed),
                                                                seconds);
}

// At the time: the look, the speed, the last way (each negative when not known), 1 when settled.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeHeadingState(JNIEnv * env, jclass,
                                                                                               jlong heading,
                                                                                               jdouble seconds)
{
  auto & h = *reinterpret_cast<wearable::PositionHeading *>(heading);
  h.Advance(seconds);
  double const values[] = {h.GetLook().value_or(-1), h.GetSpeed(), h.GetLastWay().value_or(-1),
                           h.IsSettled() ? 1.0 : 0.0};
  jdoubleArray array = env->NewDoubleArray(std::size(values));
  env->SetDoubleArrayRegion(array, 0, std::size(values), values);
  return array;
}

// How the map turns, a wearable::MapTurn (wearable::GetMapTurn).
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMapTurn(JNIEnv *, jclass, jboolean isOuting,
                                                                                  jboolean isHeadingUp)
{
  return static_cast<jint>(wearable::GetMapTurn(isOuting, isHeadingUp));
}

// Whether the position button turns the map (wearable::MayTurnMap).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMayTurnMap(JNIEnv *, jclass,
                                                                                         jboolean isOuting,
                                                                                         jboolean usesCompass)
{
  return wearable::MayTurnMap(isOuting, usesCompass);
}

// The map's heading after a change (wearable::TurnMap).
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTurnMap(JNIEnv *, jclass, jint turn,
                                                                                     jdouble current, jdouble wayCourse,
                                                                                     jdouble look, jboolean force)
{
  return wearable::TurnMap(static_cast<wearable::MapTurn>(turn), current, wayCourse, look, force);
}

// Whether the map is turned along a direction, not before the first one is known (wearable::IsMapTurned).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIsMapTurned(JNIEnv *, jclass, jint turn,
                                                                                          jboolean wasTurned,
                                                                                          jdouble wayCourse,
                                                                                          jdouble look)
{
  return wearable::IsMapTurned(static_cast<wearable::MapTurn>(turn), wasTurned, wayCourse, look);
}

// The next turn in full, not only its sign (wearable::screen::IsTurnPanelDue); secondsSinceTold negative when untold.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIsTurnPanelDue(JNIEnv *, jclass,
                                                                                             jdouble metersToTurn,
                                                                                             jboolean isBicycle,
                                                                                             jdouble secondsSinceTold)
{
  return wearable::screen::IsTurnPanelDue(metersToTurn, isBicycle, secondsSinceTold);
}

// How long a notice told once stays over the map (wearable::screen::kOnceNoticeSeconds).
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeOnceNoticeSeconds(JNIEnv *, jclass)
{
  return wearable::screen::kOnceNoticeSeconds;
}

// Near the next turn: the dimmed screen is drawn anew at each position (wearable::screen::IsTurnNear).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIsTurnNear(JNIEnv *, jclass,
                                                                                         jdouble metersToTurn)
{
  return wearable::screen::IsTurnNear(metersToTurn);
}

// A tap or a long tap on the map may open a card (wearable::screen::MayMapTapOpenCard).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMayMapTapOpenCard(JNIEnv *, jclass,
                                                                                                jboolean isOnOuting)
{
  return wearable::screen::MayMapTapOpenCard(isOnOuting);
}

namespace
{
// The screen less the controls over the map: the controls as fours of left, top, right, bottom in pixels; the screen
// as its width, height, round (1) or not and pixels per dp.
m2::RectD ToRect(JNIEnv * env, jfloatArray rect)
{
  float v[4];
  env->GetFloatArrayRegion(rect, 0, 4, v);
  return m2::RectD(v[0], v[1], std::max(v[0], v[2]), std::max(v[1], v[3]));
}
}  // namespace

// The largest rectangle clear of the controls (wearable::screen::GetFreeArea): left, top, right, bottom in pixels.
// Its search is long: found when the controls change, and kept.
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeFreeArea(JNIEnv * env, jclass,
                                                                                          jfloatArray controls,
                                                                                          jfloatArray screen)
{
  auto const free = wearable::screen::GetFreeArea(MakeScreen(env, controls, screen));
  float const result[] = {static_cast<float>(free.minX()), static_cast<float>(free.minY()),
                          static_cast<float>(free.maxX()), static_cast<float>(free.maxY())};
  jfloatArray array = env->NewFloatArray(4);
  env->SetFloatArrayRegion(array, 0, 4, result);
  return array;
}

// The zoom button, its + and its - (wearable::screen::GetZoomDial): the middles of the target and of what is drawn in
// it for each, x and y in pixels; null when there is no room.
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeZoomDial(
    JNIEnv * env, jclass, jfloatArray controls, jfloatArray screen, jfloatArray request, jfloatArray ownPlace)
{
  float asked[4];
  env->GetFloatArrayRegion(request, 0, 4, asked);
  std::optional<m2::PointD> own;
  if (ownPlace)
  {
    float place[2];
    env->GetFloatArrayRegion(ownPlace, 0, 2, place);
    own.emplace(place[0], place[1]);
  }
  auto const dial =
      wearable::screen::GetZoomDial(MakeScreen(env, controls, screen), {asked[0], asked[1]}, asked[2], asked[3], own);
  if (!dial)
    return nullptr;
  std::vector<float> result;
  for (auto const * button : {&dial->m_main, &dial->m_in, &dial->m_out})
    for (auto const * p : {&button->m_target, &button->m_circle})
      result.insert(result.end(), {static_cast<float>(p->x), static_cast<float>(p->y)});
  jfloatArray array = env->NewFloatArray(static_cast<jsize>(result.size()));
  env->SetFloatArrayRegion(array, 0, static_cast<jsize>(result.size()), result.data());
  return array;
}

// The camera that shows the area (south, west, north, east) whole, the marks (latitude and longitude pairs) clear of
// the controls (wearable::screen::FitOnScreen): latitude, longitude, zoom. The screen's fifth number is the tiles'
// size. The rest tells the map's tilt (wearable::GetTiltDegrees).
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeFitOnScreen(
    JNIEnv * env, jclass, jdoubleArray bounds, jdoubleArray marks, jfloatArray controls, jfloatArray freeArea,
    jfloatArray screen, jboolean isOuting, jboolean isBicycle, jdouble tiltSetting)
{
  double area[4];
  env->GetDoubleArrayRegion(bounds, 0, 4, area);
  std::vector<double> values(env->GetArrayLength(marks));
  env->GetDoubleArrayRegion(marks, 0, static_cast<jsize>(values.size()), values.data());
  std::vector<ms::LatLon> points;
  for (size_t i = 0; i + 1 < values.size(); i += 2)
    points.emplace_back(values[i], values[i + 1]);
  float tileSizePx;
  env->GetFloatArrayRegion(screen, 4, 1, &tileSizePx);
  auto const camera = wearable::screen::FitOnScreen({area[0], area[1]}, {area[2], area[3]}, points,
                                                    MakeScreen(env, controls, screen), ToRect(env, freeArea),
                                                    tileSizePx, wearable::WearableFramework::kMinZoom, [&](double zoom)
  { return wearable::GetTiltDegrees(isOuting, isBicycle, zoom, tiltSetting); });
  double const result[] = {camera.m_center.m_lat, camera.m_center.m_lon, camera.m_zoom};
  jdoubleArray array = env->NewDoubleArray(3);
  env->SetDoubleArrayRegion(array, 0, 3, result);
  return array;
}

// How far to move the map so that the point (x, y) comes clear of the controls, x and y in pixels: zero while it is
// (wearable::screen::GetMoveClear); isLeast: no farther than it needs (GetLeastMoveClear).
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMoveClear(
    JNIEnv * env, jclass, jfloatArray point, jfloatArray controls, jfloatArray freeArea, jfloatArray screen,
    jboolean isLeast)
{
  float xy[2];
  env->GetFloatArrayRegion(point, 0, 2, xy);
  auto const seen = MakeScreen(env, controls, screen);
  auto const move = isLeast ? wearable::screen::GetLeastMoveClear({xy[0], xy[1]}, seen)
                            : wearable::screen::GetMoveClear({xy[0], xy[1]}, seen, ToRect(env, freeArea));
  float const result[] = {static_cast<float>(move.x), static_cast<float>(move.y)};
  jfloatArray array = env->NewFloatArray(2);
  env->SetFloatArrayRegion(array, 0, 2, result);
  return array;
}

// A change of the controls this long after the last fit and after a view was shown moves the map to fit it again
// (wearable::screen::FollowsControls).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeFollowsControls(JNIEnv *, jclass,
                                                                                              jdouble sinceFit,
                                                                                              jdouble sinceShown)
{
  return wearable::screen::FollowsControls(sinceFit, sinceShown);
}

// Whether a place's name is whole there or hidden, in pixels (wearable::screen::IsNameWhole).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIsNameWhole(
    JNIEnv *, jclass, jint widthPx, jint heightPx, jboolean isRound, jfloat panelPx, jfloat clockPx, jfloat left,
    jfloat top, jfloat right, jfloat bottom)
{
  return wearable::screen::IsNameWhole(m2::PointD(static_cast<double>(widthPx), static_cast<double>(heightPx)), isRound,
                                       panelPx, clockPx, {left, top, right, bottom});
}

// Whether a place's name leaves the position's mark alone, in pixels (wearable::screen::IsNameClearOf).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIsNameClearOf(JNIEnv *, jclass, jfloat x,
                                                                                            jfloat y, jfloat radiusPx,
                                                                                            jfloat left, jfloat top,
                                                                                            jfloat right, jfloat bottom)
{
  return wearable::screen::IsNameClearOf(m2::PointD(x, y), radiusPx, {left, top, right, bottom});
}

// Whether the followed position is low on the screen (wearable::screen::IsPositionLow).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIsPositionLow(JNIEnv *, jclass,
                                                                                            jboolean isOuting,
                                                                                            jboolean isFollowing,
                                                                                            jboolean isMapTurned)
{
  return wearable::screen::IsPositionLow(isOuting, isFollowing, isMapTurned);
}

// The position's place while the map follows it, as fractions of the screen (wearable::screen::GetFollowedAnchor).
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeFollowedAnchor(
    JNIEnv * env, jclass, jint widthPx, jint heightPx, jboolean isRound, jdouble panelWidth, jboolean isLow,
    jboolean isOverCard)
{
  m2::PointD const anchor = wearable::screen::GetFollowedAnchor(
      m2::PointD(static_cast<double>(widthPx), static_cast<double>(heightPx)), isRound, panelWidth, isLow, isOverCard);
  return ToDoubles(env, {anchor.x, anchor.y});
}

// The zoom once the card asks about a stop passed by, for it to be seen over the card (wearable::screen::GetAskedZoom);
// the tilt is nativeTiltDegrees' on an outing.
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeAskedZoom(
    JNIEnv *, jclass, jdouble zoom, jdouble lat, jdouble lon, jdouble stopLat, jdouble stopLon, jdouble heading,
    jint widthPx, jint heightPx, jboolean isRound, jdouble panelWidth, jdouble cardTopPx, jint tileSizePx,
    jboolean isBicycle, jdouble tiltSetting, jdouble secondsSinceZoom)
{
  return wearable::screen::GetAskedZoom(zoom,
                                        {.m_position = {lat, lon},
                                         .m_stop = {stopLat, stopLon},
                                         .m_heading = heading,
                                         .m_sizePx = {static_cast<double>(widthPx), static_cast<double>(heightPx)},
                                         .m_isRound = static_cast<bool>(isRound),
                                         .m_panelWidth = panelWidth,
                                         .m_cardTopPx = cardTopPx,
                                         .m_tileSizePx = static_cast<double>(tileSizePx)},
                                        secondsSinceZoom, [&](double z)
  { return wearable::GetTiltDegrees(true /* isOuting */, isBicycle, z, tiltSetting); });
}

// The angle the map is leaned back to, degrees (wearable::GetTiltDegrees).
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTiltDegrees(JNIEnv *, jclass,
                                                                                         jboolean isOuting,
                                                                                         jboolean isBicycle,
                                                                                         jdouble zoom, jdouble setting)
{
  return wearable::GetTiltDegrees(isOuting, isBicycle, zoom, setting);
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeStepTilt(JNIEnv *, jclass, jdouble shown,
                                                                                      jdouble target, jdouble seconds)
{
  return wearable::StepTilt(shown, target, seconds);
}

// The matrix of the tilt and its inverse, row by row (wearable::Tilt).
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeTiltMatrices(JNIEnv * env, jclass,
                                                                                               jdouble degrees,
                                                                                               jint screenHeightPx)
{
  auto const tilt = wearable::MakeTilt(degrees, screenHeightPx);
  auto const matrix = tilt.GetMatrix(), inverse = tilt.GetInverse();
  std::vector<double> values(matrix.begin(), matrix.end());
  values.insert(values.end(), inverse.begin(), inverse.end());
  return ToDoubles(env, values);
}

// The frame composed for a screen, see WearMap::GetFrame.
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeFrame(
    JNIEnv * env, jclass, jint width, jint height, jfloat centerOffsetXPx, jfloat centerOffsetYPx, jdouble tiltDegrees,
    jint marginPx)
{
  std::vector<float> const frame = wear::WearMap::GetFrame(
      MakeView(0, 0, 0, width, height, 0, centerOffsetXPx, centerOffsetYPx, tiltDegrees, marginPx));
  jfloatArray array = env->NewFloatArray(static_cast<jsize>(frame.size()));
  env->SetFloatArrayRegion(array, 0, static_cast<jsize>(frame.size()), frame.data());
  return array;
}

// Whether the points of that frame, two numbers each, are where its tiles are, see WearMap::IsSeen.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIsSeen(
    JNIEnv * env, jclass, jint width, jint height, jfloat centerOffsetXPx, jfloat centerOffsetYPx, jdouble tiltDegrees,
    jint marginPx, jfloatArray points, jfloat sparePx)
{
  std::vector<float> px(env->GetArrayLength(points));
  env->GetFloatArrayRegion(points, 0, static_cast<jsize>(px.size()), px.data());
  return wear::WearMap::IsSeen(
      MakeView(0, 0, 0, width, height, 0, centerOffsetXPx, centerOffsetYPx, tiltDegrees, marginPx), px, sparePx);
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeGuidedZoom(JNIEnv *, jclass,
                                                                                        jboolean isBicycle,
                                                                                        jdouble speedMps)
{
  return wearable::screen::GetGuidedZoom(isBicycle, speedMps);
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeAutoZoom(JNIEnv *, jclass, jdouble zoom,
                                                                                      jboolean isBicycle,
                                                                                      jdouble speedMps,
                                                                                      jdouble secondsSinceZoom)
{
  return wearable::screen::GetAutoZoom(zoom, isBicycle, speedMps, secondsSinceZoom);
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeGlideZoom(JNIEnv *, jclass, jdouble shown,
                                                                                       jdouble target, jdouble seconds)
{
  return wearable::screen::GlideZoom(shown, target, seconds);
}

// `last` is NaN before the first frame.
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeFrameZoom(JNIEnv *, jclass, jdouble shown,
                                                                                       jdouble target, jdouble last)
{
  return wearable::screen::GetFrameZoom(shown, target, std::isnan(last) ? std::nullopt : std::optional(last));
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeDoubleTapZoom(JNIEnv *, jclass,
                                                                                           jdouble zoom,
                                                                                           jboolean isRouteWhole)
{
  return wearable::screen::GetDoubleTapZoom(zoom, isRouteWhole);
}

// The enums' sizes, by their last entries: Kotlin's enums follow them by number.
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeListSizes(JNIEnv * env, jclass)
{
  using namespace wearable::screen;
  std::vector<int> const sizes = {static_cast<int>(MenuEntry::Settings) + 1, static_cast<int>(SettingsRow::Version) + 1,
                                  static_cast<int>(Page::HeartRate) + 1};
  return ToIntArray(env, sizes);
}

// The colors of every view in the views' order (wearable/look.hpp): Kotlin's Palette follows them by number.
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeLooks(JNIEnv * env, jclass)
{
  std::vector<wearable::Look::Color> looks;
  for (int view = 0; view < static_cast<int>(wearable::View::Count); ++view)
  {
    auto const colors = wearable::GetColors(wearable::GetLook(static_cast<wearable::View>(view)));
    looks.insert(looks.end(), colors.begin(), colors.end());
  }
  return ToIntArray(env, looks);
}

// The map's icons in the lists (wearable/list_icons.hpp).
JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeAheadIcon(JNIEnv * env, jclass,
                                                                                         jint kind)
{
  return ToIntArray(env, wearable::GetListIcon(static_cast<wearable::AheadKind>(kind)));
}

JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeCategoryIcon(JNIEnv * env, jclass,
                                                                                            jstring key)
{
  return ToIntArray(env, wearable::GetListIcon(ToString(env, key)));
}

JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIconColors(JNIEnv * env, jclass,
                                                                                          jint view, jint group)
{
  auto const colors =
      wearable::GetIconColors(static_cast<wearable::View>(view), static_cast<wearable::IconGroup>(group));
  return ToIntArray(
      env, std::vector<wearable::IconColors::Color>{colors.m_surface, colors.m_rim, colors.m_glyph, colors.m_onBlack});
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIconGlyphSize(JNIEnv *, jclass)
{
  return wearable::kIconGlyphSize;
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeIconRimWidth(JNIEnv *, jclass, jint view)
{
  return wearable::GetIconRimWidth(static_cast<wearable::View>(view));
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeListGlyphsPng(JNIEnv * env, jclass)
{
  std::string const png = wearable::ReadListGlyphsPng();
  return ToBytes(env, png.data(), png.size());
}

// The ring of scale while the user zooms (wearable/scale_ring.hpp).
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeMetersPerPx(JNIEnv *, jclass, jdouble lat,
                                                                                         jdouble zoom, jint tileSizePx)
{
  return wearable::GetMetersPerPixel(lat, zoom, tileSizePx);
}

// `radius` holds one number: the meters of the ring shown now, 0 for none, then of the one to show.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeScaleRing(JNIEnv * env, jclass,
                                                                                       jdouble metersPerPx,
                                                                                       jdouble sidePx,
                                                                                       jdoubleArray radiusPx)
{
  auto const ring = wearable::GetScaleRing(metersPerPx, sidePx, measurement_utils::GetMeasurementUnits());
  env->SetDoubleArrayRegion(radiusPx, 0, 1, &ring.m_radiusPx);
  return env->NewStringUTF(ring.m_text.c_str());
}

// How much of the ring is seen (wearable::ScaleRingFader); never freed.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeRingFaderCreate(JNIEnv *, jclass)
{
  return reinterpret_cast<jlong>(new wearable::ScaleRingFader());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeRingFaderAim(JNIEnv *, jclass, jlong fader)
{
  reinterpret_cast<wearable::ScaleRingFader *>(fader)->Aim();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeRingFaderStep(JNIEnv *, jclass, jlong fader,
                                                                                        jdouble seconds)
{
  reinterpret_cast<wearable::ScaleRingFader *>(fader)->Step(seconds);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeRingFaderIsSettled(JNIEnv *, jclass,
                                                                                                 jlong fader)
{
  return reinterpret_cast<wearable::ScaleRingFader *>(fader)->IsSettled();
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeRingFaderGet(JNIEnv *, jclass, jlong fader)
{
  return reinterpret_cast<wearable::ScaleRingFader *>(fader)->Get();
}

// The ring on the screen (wearable::GetScaleRingShape): x and y of its text's middle, then of its line's points.
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeScaleRingShape(
    JNIEnv * env, jclass, jdouble centerX, jdouble centerY, jdouble radiusPx, jdouble tiltDegrees, jdouble anchorX,
    jdouble anchorY, jfloat textWidth, jfloat textHeight, jfloatArray controls, jfloatArray screenArray)
{
  auto const screen = MakeScreen(env, controls, screenArray);
  auto const shape =
      wearable::GetScaleRingShape({centerX, centerY}, radiusPx, wearable::MakeTilt(tiltDegrees, screen.m_rect.SizeY()),
                                  {anchorX, anchorY}, m2::PointD(textWidth, textHeight), screen);
  std::vector<float> values;
  values.reserve(2 * shape.m_line.size() + 2);
  auto const add = [&](m2::PointD const & point)
  {
    values.push_back(static_cast<float>(point.x));
    values.push_back(static_cast<float>(point.y));
  };
  add(shape.m_textCenter);
  for (auto const & point : shape.m_line)
    add(point);
  jfloatArray array = env->NewFloatArray(static_cast<jsize>(values.size()));
  env->SetFloatArrayRegion(array, 0, static_cast<jsize>(values.size()), values.data());
  return array;
}

// Where the ring is on the screen and the side of its room (wearable::GetScaleRingRoom); `followed` is null once the
// map is moved.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeScaleRingRoom(
    JNIEnv * env, jclass, jint widthPx, jint heightPx, jboolean isRound, jdouble panelWidth, jfloatArray followed)
{
  std::optional<m2::PointD> position;
  if (followed != nullptr)
  {
    float xy[2];
    env->GetFloatArrayRegion(followed, 0, 2, xy);
    position.emplace(xy[0], xy[1]);
  }
  auto const room = wearable::GetScaleRingRoom(m2::PointD(widthPx, heightPx), isRound, panelWidth, position);
  return ToDoubles(env, {room.m_center.x, room.m_center.y, room.m_sidePx});
}
}  // extern "C"
