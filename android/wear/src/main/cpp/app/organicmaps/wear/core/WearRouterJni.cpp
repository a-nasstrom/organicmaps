#include "app/organicmaps/wear/core/WearMap.hpp"
#include "app/organicmaps/wear/core/WearRouter.hpp"

#include "wearable/daylight.hpp"
#include "wearable/elevation_profile.hpp"
#include "wearable/missed_stop.hpp"
#include "wearable/phone_route.hpp"
#include "wearable/route_rebuild.hpp"

#include "routing/routing_options.hpp"
#include "routing/routing_settings.hpp"

#include "geometry/mercator.hpp"

#include <jni.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The router for the Kotlin side (RouterNative.kt): MWMWatchRouter's planning on watchOS.
namespace router_jni
{
// The results of MWMWatchRouteResult, in its order.
enum class Result : jint
{
  Success,
  Cancelled,
  NeedMoreMaps,
  StartNotFound,
  EndNotFound,
  RouteNotFound,
  Error,
};

Result ToResult(routing::RouterResultCode code)
{
  using routing::RouterResultCode;
  switch (code)
  {
  case RouterResultCode::NoError:
  case RouterResultCode::HasWarnings: return Result::Success;
  case RouterResultCode::Cancelled: return Result::Cancelled;
  case RouterResultCode::NeedMoreMaps:
  case RouterResultCode::FileTooOld:
  case RouterResultCode::PointsInDifferentMWM: return Result::NeedMoreMaps;
  case RouterResultCode::StartPointNotFound:
  case RouterResultCode::NoCurrentPosition: return Result::StartNotFound;
  case RouterResultCode::EndPointNotFound:
  case RouterResultCode::IntermediatePointNotFound: return Result::EndNotFound;
  case RouterResultCode::RouteNotFound:
  case RouterResultCode::RouteNotFoundRedressRouteError:
  case RouterResultCode::TransitRouteNotFoundNoNetwork:
  case RouterResultCode::TransitRouteNotFoundTooLongPedestrian: return Result::RouteNotFound;
  case RouterResultCode::InternalError: return Result::Error;
  }
  return Result::Error;
}

// The watch apps' roads to avoid (MWMWatchRoads), as bits in this order.
// The bits of RouteScreens.kt's list of roads.
routing::RoutingOptions::Road const kRoads[] = {
    routing::RoutingOptions::Road::Ferry,
    routing::RoutingOptions::Road::Dirty,
    routing::RoutingOptions::Road::Steps,
    routing::RoutingOptions::Road::DifficultTrail,
};

jint ToRoads(routing::RoutingOptions::RoadType mask)
{
  jint roads = 0;
  for (size_t i = 0; i < std::size(kRoads); ++i)
    if (mask & kRoads[i])
      roads |= 1 << i;
  return roads;
}

wear::WearRouter & Router(jlong handle)
{
  return *reinterpret_cast<wear::WearRouter *>(handle);
}

wear::RouteType Type(jint type)
{
  return static_cast<wear::RouteType>(type);
}

std::string ToStdString(JNIEnv * env, jstring s)
{
  char const * chars = env->GetStringUTFChars(s, nullptr);
  std::string result(chars);
  env->ReleaseStringUTFChars(s, chars);
  return result;
}

std::vector<m2::PointD> ToPoints(JNIEnv * env, jdoubleArray lats, jdoubleArray lons)
{
  jsize const count = env->GetArrayLength(lats);
  std::vector<double> latValues(count), lonValues(count);
  env->GetDoubleArrayRegion(lats, 0, count, latValues.data());
  env->GetDoubleArrayRegion(lons, 0, count, lonValues.data());
  std::vector<m2::PointD> points;
  points.reserve(count);
  for (jsize i = 0; i < count; ++i)
    points.push_back(mercator::FromLatLon(latValues[i], lonValues[i]));
  return points;
}

std::vector<m2::PointD> FloatLatLonsToPoints(JNIEnv * env, jfloatArray latLons)
{
  jsize const count = env->GetArrayLength(latLons);
  std::vector<float> values(count);
  env->GetFloatArrayRegion(latLons, 0, count, values.data());
  std::vector<m2::PointD> points;
  points.reserve(count / 2);
  for (jsize i = 0; i + 1 < count; i += 2)
    points.push_back(mercator::FromLatLon(values[i], values[i + 1]));
  return points;
}

// Two values each, as nativeBreaks gives them.
std::vector<wearable::RouteBreak> ToBreaks(JNIEnv * env, jdoubleArray values)
{
  std::vector<double> meters(static_cast<size_t>(env->GetArrayLength(values)));
  env->GetDoubleArrayRegion(values, 0, static_cast<jsize>(meters.size()), meters.data());
  std::vector<wearable::RouteBreak> breaks;
  for (size_t i = 0; i + 1 < meters.size(); i += 2)
    breaks.push_back({meters[i], meters[i + 1]});
  return breaks;
}

jbyteArray ToJavaBytes(JNIEnv * env, std::vector<uint8_t> const & bytes)
{
  jbyteArray array = env->NewByteArray(static_cast<jsize>(bytes.size()));
  env->SetByteArrayRegion(array, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte const *>(bytes.data()));
  return array;
}

jobjectArray ToJavaStrings(JNIEnv * env, std::vector<std::string> const & strings)
{
  jclass const stringClass = env->FindClass("java/lang/String");
  jobjectArray array = env->NewObjectArray(static_cast<jsize>(strings.size()), stringClass, nullptr);
  for (size_t i = 0; i < strings.size(); ++i)
  {
    jstring const s = env->NewStringUTF(strings[i].c_str());
    env->SetObjectArrayElement(array, static_cast<jsize>(i), s);
    env->DeleteLocalRef(s);
  }
  env->DeleteLocalRef(stringClass);
  return array;
}

std::vector<std::string> FromJavaStrings(JNIEnv * env, jobjectArray strings)
{
  std::vector<std::string> result;
  for (jsize i = 0; i < env->GetArrayLength(strings); ++i)
  {
    auto const s = static_cast<jstring>(env->GetObjectArrayElement(strings, i));
    result.push_back(ToStdString(env, s));
    env->DeleteLocalRef(s);
  }
  return result;
}
}  // namespace router_jni

extern "C"
{
// When a route is built anew from where the user is (wearable::RouteRebuild): one per guidance.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildCreate(JNIEnv *, jclass)
{
  return reinterpret_cast<jlong>(new wearable::RouteRebuild());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildDestroy(JNIEnv *, jclass, jlong handle)
{
  delete reinterpret_cast<wearable::RouteRebuild *>(handle);
}

// RouteRebuild::Action's ordinal.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildOnPosition(
    JNIEnv *, jclass, jlong handle, jdouble mono, jdouble lat, jdouble lon, jboolean offRoute, jboolean hasMap)
{
  return static_cast<jint>(
      reinterpret_cast<wearable::RouteRebuild *>(handle)->OnPosition(mono, ms::LatLon(lat, lon), offRoute, hasMap));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildOnBuilt(JNIEnv *, jclass, jlong handle,
                                                                                        jdouble mono, jboolean success)
{
  reinterpret_cast<wearable::RouteRebuild *>(handle)->OnBuilt(mono, success);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildReset(JNIEnv *, jclass, jlong handle)
{
  reinterpret_cast<wearable::RouteRebuild *>(handle)->Reset();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildRetry(JNIEnv *, jclass, jlong handle)
{
  reinterpret_cast<wearable::RouteRebuild *>(handle)->Retry();
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildCouldNot(JNIEnv *, jclass,
                                                                                             jlong handle)
{
  return reinterpret_cast<wearable::RouteRebuild *>(handle)->CouldNotRebuild();
}

// Told because the watch has no map at the position (RouteRebuild::Reason::NoMap).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildNoMap(JNIEnv *, jclass,
                                                                                          jlong handle)
{
  return reinterpret_cast<wearable::RouteRebuild *>(handle)->GetReason() == wearable::RouteRebuild::Reason::NoMap;
}

// Whether to ask about the next stop passed by (wearable::MissedStop): one per guide.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedCreate(JNIEnv *, jclass)
{
  return reinterpret_cast<jlong>(new wearable::MissedStop());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedDestroy(JNIEnv *, jclass, jlong handle)
{
  delete reinterpret_cast<wearable::MissedStop *>(handle);
}

// The stop NaN without one that may be taken out, the meters to it NaN when not known.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedOnPosition(
    JNIEnv *, jclass, jlong handle, jdouble lat, jdouble lon, jdouble accuracy, jdouble stopLat, jdouble stopLon,
    jdouble metersToStop, jboolean offRoute)
{
  wearable::MissedStop::Position position;
  position.m_latLon = {lat, lon};
  position.m_accuracyMeters = accuracy;
  if (!std::isnan(stopLat))
    position.m_stop = ms::LatLon(stopLat, stopLon);
  if (!std::isnan(metersToStop))
    position.m_metersToStop = metersToStop;
  position.m_offRoute = offRoute;
  return reinterpret_cast<wearable::MissedStop *>(handle)->OnPosition(position);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedIsAsked(JNIEnv *, jclass,
                                                                                           jlong handle)
{
  return reinterpret_cast<wearable::MissedStop *>(handle)->IsAsked();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedClose(JNIEnv *, jclass, jlong handle)
{
  reinterpret_cast<wearable::MissedStop *>(handle)->Close();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedReset(JNIEnv *, jclass, jlong handle)
{
  reinterpret_cast<wearable::MissedStop *>(handle)->Reset();
}

// The notice's ordinal, RouteFollower::Notice.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissedMutes(JNIEnv *, jclass, jlong handle,
                                                                                         jint notice)
{
  return reinterpret_cast<wearable::MissedStop *>(handle)->Mutes(static_cast<wearable::RouteFollower::Notice>(notice));
}

// The phone's route the watch takes over, the rest forward from the user (wearable::phone_route::GetHandOverLine):
// lat, lon pairs; `metersLeft` negative when not known.
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeHandOverLine(
    JNIEnv * env, jclass, jfloatArray latLons, jdouble metersLeft, jdouble userLat, jdouble userLon)
{
  jsize const size = env->GetArrayLength(latLons);
  std::vector<float> values(static_cast<size_t>(size));
  env->GetFloatArrayRegion(latLons, 0, size, values.data());
  std::vector<ms::LatLon> line;
  line.reserve(values.size() / 2);
  for (size_t i = 0; i + 1 < values.size(); i += 2)
    line.emplace_back(values[i], values[i + 1]);
  auto const rest = wearable::phone_route::GetHandOverLine(line, metersLeft, ms::LatLon(userLat, userLon));
  std::vector<float> out;
  out.reserve(rest.size() * 2);
  for (auto const & point : rest)
  {
    out.push_back(static_cast<float>(point.m_lat));
    out.push_back(static_cast<float>(point.m_lon));
  }
  jfloatArray result = env->NewFloatArray(static_cast<jsize>(out.size()));
  env->SetFloatArrayRegion(result, 0, static_cast<jsize>(out.size()), out.data());
  return result;
}

// The way of travel the watch takes the phone's route of this router as (routing::RouterType, WearRouter's ordinal),
// wear::RouteType's code; -1 for a route the watch does not take (wearable::phone_route::GetWatchVehicle).
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativePhoneRouteType(JNIEnv *, jclass, jint router)
{
  auto const vehicle = wearable::phone_route::GetWatchVehicle(static_cast<routing::RouterType>(router));
  if (!vehicle)
    return -1;
  return static_cast<jint>(*vehicle == routing::VehicleType::Bicycle ? wear::RouteType::Bicycle
                                                                     : wear::RouteType::Pedestrian);
}

// On the map's data, read by the router on its own thread.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeCreate(JNIEnv *, jclass, jlong map)
{
  return reinterpret_cast<jlong>(new wear::WearRouter(reinterpret_cast<wear::WearMap *>(map)->GetDataSource()));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeDestroy(JNIEnv *, jclass, jlong handle)
{
  delete &router_jni::Router(handle);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSetCountries(JNIEnv * env, jclass,
                                                                                      jlong handle,
                                                                                      jobjectArray countries)
{
  router_jni::Router(handle).SetCountries(router_jni::FromJavaStrings(env, countries));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSetPaces(JNIEnv * env, jclass, jlong handle,
                                                                                  jstring foot, jstring bicycle)
{
  router_jni::Router(handle).SetPaces(router_jni::ToStdString(env, foot), router_jni::ToStdString(env, bicycle));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeBuild(JNIEnv * env, jclass, jlong handle,
                                                                               jint type, jdoubleArray lats,
                                                                               jdoubleArray lons, jboolean hasUser,
                                                                               jdouble userLat, jdouble userLon,
                                                                               jboolean isGoingOn, jstring knownRoads)
{
  std::optional<m2::PointD> user;
  if (hasUser)
    user = mercator::FromLatLon(userLat, userLon);
  auto const code = router_jni::Router(handle).Build(router_jni::Type(type), router_jni::ToPoints(env, lats, lons),
                                                     user, isGoingOn, router_jni::ToStdString(env, knownRoads));
  return static_cast<jint>(router_jni::ToResult(code));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeBuildApproach(JNIEnv *, jclass, jlong handle,
                                                                                       jdouble lat, jdouble lon)
{
  return static_cast<jint>(
      router_jni::ToResult(router_jni::Router(handle).BuildApproach(mercator::FromLatLon(lat, lon))));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeFollowTrail(
    JNIEnv * env, jclass, jlong handle, jint type, jstring map, jint relation, jdouble userLat, jdouble userLon,
    jboolean hasEntry, jdouble entryLat, jdouble entryLon, jboolean isReversed, jboolean fromStart)
{
  std::optional<m2::PointD> entry;
  if (hasEntry)
    entry = mercator::FromLatLon(entryLat, entryLon);
  return static_cast<jint>(router_jni::ToResult(router_jni::Router(handle).FollowTrail(
      router_jni::Type(type), router_jni::ToStdString(env, map), static_cast<uint32_t>(relation),
      mercator::FromLatLon(userLat, userLon), entry, isReversed, fromStart)));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeFollowTrack(JNIEnv * env, jclass, jlong handle,
                                                                                     jint type, jfloatArray track,
                                                                                     jdouble userLat, jdouble userLon,
                                                                                     jboolean hasApproach,
                                                                                     jboolean fromStart)
{
  return static_cast<jint>(router_jni::ToResult(
      router_jni::Router(handle).FollowTrack(router_jni::Type(type), router_jni::FloatLatLonsToPoints(env, track),
                                             mercator::FromLatLon(userLat, userLon), hasApproach, fromStart)));
}

// Along a way back: SessionNative.WayBack's line and breaks.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeFollowWayBack(
    JNIEnv * env, jclass, jlong handle, jint type, jfloatArray line, jintArray breaks, jdouble userLat, jdouble userLon)
{
  std::vector<jint> indices(static_cast<size_t>(env->GetArrayLength(breaks)));
  env->GetIntArrayRegion(breaks, 0, static_cast<jsize>(indices.size()), indices.data());
  return static_cast<jint>(router_jni::ToResult(router_jni::Router(handle).FollowWayBack(
      router_jni::Type(type), router_jni::FloatLatLonsToPoints(env, line),
      std::vector<size_t>(indices.begin(), indices.end()), mercator::FromLatLon(userLat, userLon))));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRebuildWayBack(JNIEnv *, jclass, jlong handle,
                                                                                        jdouble userLat,
                                                                                        jdouble userLon)
{
  return static_cast<jint>(
      router_jni::ToResult(router_jni::Router(handle).RebuildWayBack(mercator::FromLatLon(userLat, userLon))));
}

// Two values each: from and to, meters along the route.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeBreaks(JNIEnv * env, jclass,
                                                                                        jlong handle)
{
  std::vector<double> values;
  for (auto const & b : router_jni::Router(handle).GetBreaks())
    values.insert(values.end(), {b.m_fromMeters, b.m_toMeters});
  jdoubleArray result = env->NewDoubleArray(static_cast<jsize>(values.size()));
  env->SetDoubleArrayRegion(result, 0, static_cast<jsize>(values.size()), values.data());
  return result;
}

JNIEXPORT jintArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeGround(JNIEnv * env, jclass, jlong handle)
{
  auto const ground = router_jni::Router(handle).GetGround();
  std::vector<jint> const values(ground.begin(), ground.end());
  jintArray result = env->NewIntArray(static_cast<jsize>(values.size()));
  env->SetIntArrayRegion(result, 0, static_cast<jsize>(values.size()), values.data());
  return result;
}

// The trail or track kept was entered at its nearest point, not its start (run G3).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeEntersAtNearest(JNIEnv *, jclass,
                                                                                             jlong handle)
{
  return router_jni::Router(handle).EntersAtNearest();
}

JNIEXPORT jobjectArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissingMapsAlong(JNIEnv * env, jclass,
                                                                                                  jlong handle,
                                                                                                  jfloatArray line)
{
  return router_jni::ToJavaStrings(
      env, router_jni::Router(handle).FindMissingMapsAlong(router_jni::FloatLatLonsToPoints(env, line)));
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeTrackComposition(JNIEnv * env, jclass,
                                                                                                jlong handle,
                                                                                                jfloatArray track)
{
  return router_jni::ToJavaBytes(
      env, router_jni::Router(handle).GetTrackComposition(router_jni::FloatLatLonsToPoints(env, track)));
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeWayComposition(JNIEnv * env, jclass,
                                                                                              jlong handle,
                                                                                              jfloatArray track,
                                                                                              jintArray starts)
{
  auto const points = router_jni::FloatLatLonsToPoints(env, track);
  std::vector<jint> breaks(env->GetArrayLength(starts));
  env->GetIntArrayRegion(starts, 0, static_cast<jsize>(breaks.size()), breaks.data());
  std::vector<std::vector<m2::PointD>> stretches;
  for (size_t i = 0; i < points.size(); ++i)
  {
    if (stretches.empty() || std::find(breaks.begin(), breaks.end(), static_cast<jint>(i)) != breaks.end())
      stretches.emplace_back();
    stretches.back().push_back(points[i]);
  }
  return router_jni::ToJavaBytes(env, router_jni::Router(handle).GetWayComposition(stretches));
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeFindTrails(JNIEnv * env, jclass,
                                                                                          jlong handle, jdouble lat,
                                                                                          jdouble lon,
                                                                                          jdouble radiusMeters)
{
  return router_jni::ToJavaBytes(env,
                                 router_jni::Router(handle).FindTrails(mercator::FromLatLon(lat, lon), radiusMeters));
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeTrail(JNIEnv * env, jclass, jlong handle,
                                                                                     jstring map, jint relation,
                                                                                     jboolean hasEntry, jdouble lat,
                                                                                     jdouble lon)
{
  std::optional<m2::PointD> entry;
  if (hasEntry)
    entry = mercator::FromLatLon(lat, lon);
  return router_jni::ToJavaBytes(env, router_jni::Router(handle).GetTrail(router_jni::ToStdString(env, map),
                                                                          static_cast<uint32_t>(relation), entry));
}

// Its latitude and longitude and whether the user is on the trail; empty when the trail cannot be read.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeTrailPoint(JNIEnv * env, jclass,
                                                                                            jlong handle, jstring map,
                                                                                            jint relation, jdouble lat,
                                                                                            jdouble lon)
{
  auto const point = router_jni::Router(handle).GetTrailPoint(
      router_jni::ToStdString(env, map), static_cast<uint32_t>(relation), mercator::FromLatLon(lat, lon));
  if (!point)
    return env->NewDoubleArray(0);
  auto const latLon = mercator::ToLatLon(point->m_point);
  std::array<jdouble, 3> const values = {latLon.m_lat, latLon.m_lon, point->IsOnTrail() ? 1.0 : 0.0};
  auto const result = env->NewDoubleArray(values.size());
  env->SetDoubleArrayRegion(result, 0, values.size(), values.data());
  return result;
}

// `progress` is told the share done, on the same thread.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeFindLoops(
    JNIEnv * env, jclass, jlong handle, jint type, jdouble lat, jdouble lon, jdouble lengthMeters, jint climb,
    jint surface, jint side, jdouble towardsLat, jdouble towardsLon, jobject progress)
{
  jmethodID const onProgress = env->GetMethodID(env->GetObjectClass(progress), "onProgress", "(D)V");
  return router_jni::ToJavaBytes(
      env, router_jni::Router(handle).FindLoops(wear::ToLoopRequest(router_jni::Type(type), {lat, lon}, lengthMeters,
                                                                    climb, surface, side, {towardsLat, towardsLon}),
                                                [env, progress, onProgress](double share)
  { env->CallVoidMethod(progress, onProgress, share); }));
}

// A leg of a route by points for DraftNative.nativeSetLeg or nativeDropLeg; 0 when cancelled.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeFindDraftLeg(JNIEnv *, jclass, jlong handle,
                                                                                       jint type, jdouble fromLat,
                                                                                       jdouble fromLon, jdouble toLat,
                                                                                       jdouble toLon)
{
  auto leg = router_jni::Router(handle).FindDraftLeg(router_jni::Type(type), mercator::FromLatLon(fromLat, fromLon),
                                                     mercator::FromLatLon(toLat, toLon));
  return leg ? reinterpret_cast<jlong>(new wearable::RouteDraft::Leg(std::move(*leg))) : 0;
}

// A position while following the route; the speed and the course negative when not known.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeUpdate(JNIEnv * env, jclass,
                                                                                      jlong handle, jdouble timestamp,
                                                                                      jdouble lat, jdouble lon,
                                                                                      jdouble accuracy, jdouble speed,
                                                                                      jdouble course)
{
  location::GpsInfo info;
  info.m_source = location::EAndroidNative;
  info.m_timestamp = timestamp;
  info.m_latitude = lat;
  info.m_longitude = lon;
  info.m_horizontalAccuracy = accuracy;
  if (speed >= 0)
    info.m_speed = speed;
  if (course >= 0)
    info.m_bearing = course;
  return router_jni::ToJavaBytes(env, router_jni::Router(handle).Update(info));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSetVoiceLocale(JNIEnv * env, jclass,
                                                                                        jlong handle, jstring locale)
{
  router_jni::Router(handle).SetVoiceLocale(router_jni::ToStdString(env, locale));
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRecalculatingText(JNIEnv * env, jclass,
                                                                                              jlong handle)
{
  return env->NewStringUTF(router_jni::Router(handle).GetRecalculatingText().c_str());
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeArrivedText(JNIEnv * env, jclass,
                                                                                        jlong handle)
{
  return env->NewStringUTF(router_jni::Router(handle).GetArrivedText().c_str());
}

// What lies ahead on the kept route: the map's places, the user's marks near it, the stops and the finish.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeFindAhead(
    JNIEnv * env, jclass, jlong handle, jdoubleArray markLats, jdoubleArray markLons, jobjectArray markNames,
    jdoubleArray stopLats, jdoubleArray stopLons, jstring language)
{
  auto const points = router_jni::ToPoints(env, markLats, markLons);
  auto const names = router_jni::FromJavaStrings(env, markNames);
  std::vector<wearable::AheadMark> marks;
  for (size_t i = 0; i < points.size(); ++i)
    marks.push_back({points[i], names[i]});
  return router_jni::ToJavaBytes(
      env, router_jni::Router(handle).FindAhead(marks, router_jni::ToPoints(env, stopLats, stopLons),
                                                router_jni::ToStdString(env, language)));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeNearPlace(JNIEnv * env, jclass,
                                                                                   jdoubleArray routeMeters, jint first,
                                                                                   jdouble passedMeters)
{
  std::vector<double> meters(env->GetArrayLength(routeMeters));
  env->GetDoubleArrayRegion(routeMeters, 0, static_cast<jsize>(meters.size()), meters.data());
  auto const place = wearable::route_ahead::GetNearPlace(meters, static_cast<size_t>(first), passedMeters);
  return place ? static_cast<jint>(*place) : -1;
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSeconds(JNIEnv *, jclass, jlong handle,
                                                                                    jdouble fromMeters,
                                                                                    jdouble toMeters)
{
  return router_jni::Router(handle).GetSeconds(fromMeters, toMeters);
}

// The climbing between two distances of an elevation profile, by its climb from the start to each point
// (wearable::GetAscentBetween; the climb left is up to the profile's length).
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeAscent(JNIEnv * env, jclass,
                                                                                   jfloatArray distances,
                                                                                   jfloatArray cumAscents, jdouble from,
                                                                                   jdouble to)
{
  jsize const count = std::min(env->GetArrayLength(distances), env->GetArrayLength(cumAscents));
  std::vector<float> d(count), c(count);
  env->GetFloatArrayRegion(distances, 0, count, d.data());
  env->GetFloatArrayRegion(cumAscents, 0, count, c.data());
  return wearable::GetAscentBetween({d.begin(), d.end()}, {c.begin(), c.end()}, from, to);
}

// The workout's outing so far (SessionNative.nativeOuting), before each position: the rests the arrival counts.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSetOuting(
    JNIEnv *, jclass, jlong handle, jlong outingId, jdouble movingSeconds, jdouble restSeconds, jdouble doneMeters)
{
  router_jni::Router(handle).SetOuting({outingId, movingSeconds, restSeconds, doneMeters});
}

// The arrival with the rests now, the outing set first; each second while the workout is paused, from any thread.
JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeArrivalSeconds(
    JNIEnv *, jclass, jlong handle, jlong outingId, jdouble movingSeconds, jdouble restSeconds, jdouble doneMeters)
{
  return router_jni::Router(handle).GetArrivalSeconds({outingId, movingSeconds, restSeconds, doneMeters});
}

// From the user to a place this far along the route: meters, then seconds at the user's pace with the rests; empty
// without a route. From any thread.
JNIEXPORT jdoubleArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeWayTo(JNIEnv * env, jclass,
                                                                                       jlong handle,
                                                                                       jdouble routeMeters)
{
  auto const way = router_jni::Router(handle).GetWayTo(routeMeters);
  if (!way)
    return env->NewDoubleArray(0);
  jdouble const values[] = {way->m_meters, way->m_seconds};
  jdoubleArray const result = env->NewDoubleArray(2);
  env->SetDoubleArrayRegion(result, 0, 2, values);
  return result;
}

// The pace learned on foot or by bicycle, to keep for the next start of the app.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_RouterNative_nativePace(JNIEnv * env, jclass, jlong handle,
                                                                                 jboolean bicycle)
{
  return env->NewStringUTF(router_jni::Router(handle).GetPace(bicycle).c_str());
}

// From any thread: the running build returns Cancelled.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeCancel(JNIEnv *, jclass, jlong handle)
{
  router_jni::Router(handle).Cancel();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeClear(JNIEnv *, jclass, jlong handle)
{
  router_jni::Router(handle).Clear();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativePutAside(JNIEnv *, jclass, jlong handle)
{
  router_jni::Router(handle).PutAside();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeDropAside(JNIEnv *, jclass, jlong handle)
{
  router_jni::Router(handle).DropAside();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeTakeBack(JNIEnv *, jclass, jlong handle)
{
  router_jni::Router(handle).TakeBack();
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_OtherWaysNative_nativeMayHave(JNIEnv *, jclass, jlong handle)
{
  return router_jni::Router(handle).MayHaveOtherWays();
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_OtherWaysNative_nativeFind(JNIEnv *, jclass, jlong handle)
{
  return router_jni::Router(handle).FindOtherWay();
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_OtherWaysNative_nativeFound(JNIEnv * env, jclass,
                                                                                        jlong handle)
{
  return router_jni::ToJavaBytes(env, router_jni::Router(handle).GetOtherWays());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_OtherWaysNative_nativeChoose(JNIEnv *, jclass, jlong handle,
                                                                                   jint index)
{
  router_jni::Router(handle).ChooseOtherWay(static_cast<size_t>(index));
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_OtherWaysNative_nativeKnownRoads(JNIEnv * env, jclass,
                                                                                          jlong handle)
{
  return env->NewStringUTF(router_jni::Router(handle).GetKnownRoads().c_str());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_OtherWaysNative_nativeClear(JNIEnv *, jclass, jlong handle)
{
  router_jni::Router(handle).ClearOtherWays();
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeRouteData(JNIEnv * env, jclass,
                                                                                         jlong handle)
{
  return router_jni::ToJavaBytes(env, router_jni::Router(handle).GetRouteData());
}

JNIEXPORT jobjectArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissingMaps(JNIEnv * env, jclass,
                                                                                             jlong handle,
                                                                                             jdoubleArray lats,
                                                                                             jdoubleArray lons)
{
  return router_jni::ToJavaStrings(env,
                                   router_jni::Router(handle).FindMissingMaps(router_jni::ToPoints(env, lats, lons)));
}

JNIEXPORT jobjectArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeMissingMapsAlongRoute(JNIEnv * env,
                                                                                                       jclass,
                                                                                                       jlong handle)
{
  return router_jni::ToJavaStrings(env, router_jni::Router(handle).FindMissingMapsAlongRoute());
}

// The roads the way of travel can avoid, and those it avoids, as the watch apps' bits.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSupportedRoads(JNIEnv *, jclass, jint type)
{
  return router_jni::ToRoads(routing::RoutingOptions::GetSupportedOptions(wear::ToVehicle(router_jni::Type(type))));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeAvoidedRoads(JNIEnv *, jclass, jint type)
{
  return router_jni::ToRoads(
      routing::RoutingOptions::LoadFromSettings(wear::ToVehicle(router_jni::Type(type))).GetOptions());
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSetAvoidedRoads(JNIEnv *, jclass, jint type,
                                                                                         jint roads)
{
  routing::RoutingOptions::RoadType mask = 0;
  for (size_t i = 0; i < std::size(router_jni::kRoads); ++i)
    if (roads & (1 << i))
      mask |= router_jni::kRoads[i];
  routing::RoutingOptions::SaveToSettings(wear::ToVehicle(router_jni::Type(type)), routing::RoutingOptions(mask));
}

// Flat and paved ways preferred, as RoutePreferences: 1 flat, 2 paved.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativePreferences(JNIEnv *, jclass, jint type)
{
  auto const preferences = routing::RoutePreferences::LoadFromSettings(wear::ToVehicle(router_jni::Type(type)));
  return (preferences.m_preferFlat ? 1 : 0) | (preferences.m_preferPaved ? 2 : 0);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSetPreferences(JNIEnv *, jclass, jint type,
                                                                                        jint preferences)
{
  auto const vehicle = wear::ToVehicle(router_jni::Type(type));
  auto saved = routing::RoutePreferences::LoadFromSettings(vehicle);
  saved.m_preferFlat = (preferences & 1) != 0;
  saved.m_preferPaved = (preferences & 2) != 0;
  routing::RoutePreferences::SaveToSettings(vehicle, saved);
}

// The light at the arrival (wearable::daylight::Light: 0 day, 1 close to the sunset, 2 after it, 3 dark) and the sunset
// there in seconds since 1970, 0 when the sun does not set.
JNIEXPORT jlongArray JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeArrivalLight(JNIEnv * env, jclass,
                                                                                            jdouble lat, jdouble lon,
                                                                                            jlong now, jlong arrival)
{
  auto const light =
      wearable::daylight::GetArrivalLight(static_cast<time_t>(now), static_cast<time_t>(arrival), lat, lon);
  auto const evening = wearable::daylight::GetEvening(static_cast<time_t>(now), lat, lon);
  jlong const values[] = {static_cast<jlong>(light), evening ? static_cast<jlong>(evening->m_sunset) : 0};
  jlongArray array = env->NewLongArray(2);
  env->SetLongArrayRegion(array, 0, 2, values);
  return array;
}

// Whether a navigation may start from a position this old in seconds (wearable::Guidance::IsFreshForStart).
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeIsPositionFreshForStart(JNIEnv *, jclass,
                                                                                                     jdouble age)
{
  return wearable::Guidance::IsFreshForStart(age);
}

// The days an arrival is after today in local time, each instant with its offset from UTC in seconds.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeDaysAfter(JNIEnv *, jclass, jlong now,
                                                                                   jint nowUtcOffset, jlong arrival,
                                                                                   jint arrivalUtcOffset)
{
  return wearable::daylight::GetDaysAfter(static_cast<time_t>(now), nowUtcOffset, static_cast<time_t>(arrival),
                                          arrivalUtcOffset);
}

// How steep a grade is for the way of travel, 1 flat to 5 steep (wearable::GetHikingSlopeGrade, GetCyclingSlopeGrade).
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_RouterNative_nativeSlopeGrade(JNIEnv *, jclass, jboolean cycling,
                                                                                    jdouble grade)
{
  return cycling ? wearable::GetCyclingSlopeGrade(grade) : wearable::GetHikingSlopeGrade(grade);
}

// Lines over the map, one after another in `latLons` with the points of each in `counts`; none to clear them.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetHighlight(JNIEnv * env, jclass, jlong map,
                                                                                       jfloatArray latLons,
                                                                                       jintArray counts, jint argb)
{
  auto const points = router_jni::FloatLatLonsToPoints(env, latLons);
  std::vector<jint> sizes(env->GetArrayLength(counts));
  env->GetIntArrayRegion(counts, 0, static_cast<jsize>(sizes.size()), sizes.data());
  std::vector<std::vector<m2::PointD>> lines;
  auto it = points.begin();
  for (jint const size : sizes)
  {
    lines.emplace_back(it, it + size);
    it += size;
  }
  reinterpret_cast<wear::WearMap *>(map)->SetHighlight(std::move(lines), static_cast<uint32_t>(argb));
}

// The planned route on the map, drawn under the labels, with its breaks (nativeBreaks), its segments over the ground
// (nativeGround) and the name of a trail or a track; empty arrays clear it.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetRoute(JNIEnv * env, jclass, jlong map,
                                                                                   jfloatArray route,
                                                                                   jdoubleArray breaks,
                                                                                   jintArray ground, jstring name)
{
  std::vector<jint> segments(static_cast<size_t>(env->GetArrayLength(ground)));
  env->GetIntArrayRegion(ground, 0, static_cast<jsize>(segments.size()), segments.data());
  reinterpret_cast<wear::WearMap *>(map)->SetRoute(
      router_jni::FloatLatLonsToPoints(env, route), router_jni::ToBreaks(env, breaks),
      router_jni::ToStdString(env, name), {segments.begin(), segments.end()});
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetApproach(JNIEnv * env, jclass, jlong map,
                                                                                      jfloatArray approach)
{
  reinterpret_cast<wear::WearMap *>(map)->SetApproach(router_jni::FloatLatLonsToPoints(env, approach));
}

// The other ways as RouterNative.nativeOtherWays gives them, and the label of each; empty clears them.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_OtherWaysNative_nativeSetOnMap(JNIEnv * env, jclass, jlong map,
                                                                                     jbyteArray ways,
                                                                                     jobjectArray labels)
{
  std::vector<uint8_t> bytes(static_cast<size_t>(env->GetArrayLength(ways)));
  env->GetByteArrayRegion(ways, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte *>(bytes.data()));
  reinterpret_cast<wear::WearMap *>(map)->SetOtherWays(std::move(bytes), router_jni::FromJavaStrings(env, labels));
}

// The marks dropped on the outing (SessionNative.nativeMarks), in their order; an empty array clears them.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetOutingMarks(JNIEnv * env, jclass,
                                                                                         jlong map, jfloatArray latLons)
{
  reinterpret_cast<wear::WearMap *>(map)->SetOutingMarks(router_jni::FloatLatLonsToPoints(env, latLons));
}

// The lists' tracks: latitude and longitude pairs, the points of each line, its color.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetTracks(JNIEnv * env, jclass, jlong map,
                                                                                    jfloatArray latLons,
                                                                                    jintArray counts, jintArray colors)
{
  auto const points = router_jni::FloatLatLonsToPoints(env, latLons);
  std::vector<jint> sizes(env->GetArrayLength(counts)), argb(sizes.size());
  env->GetIntArrayRegion(counts, 0, static_cast<jsize>(sizes.size()), sizes.data());
  env->GetIntArrayRegion(colors, 0, static_cast<jsize>(argb.size()), argb.data());
  std::vector<wearable::UserLine> tracks;
  auto it = points.begin();
  for (size_t i = 0; i < sizes.size(); ++i)
  {
    tracks.push_back({std::vector<m2::PointD>(it, it + sizes[i]), static_cast<uint32_t>(argb[i]), false});
    it += sizes[i];
  }
  reinterpret_cast<wear::WearMap *>(map)->SetTracks(std::move(tracks));
}

// wearable::UserLayer::NamePlacement: 0 under the mark, 1 to its right, 2 none.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_WearMapNative_nativeSetNamePlacement(JNIEnv *, jclass, jlong map,
                                                                                           jint placement)
{
  reinterpret_cast<wear::WearMap *>(map)->SetNamePlacement(static_cast<wearable::UserLayer::NamePlacement>(placement));
}
}  // extern "C"
