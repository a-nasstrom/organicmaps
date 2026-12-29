#include "app/organicmaps/wear/core/Bytes.hpp"

#include "wearable/pick_point.hpp"
#include "wearable/route_draft.hpp"
#include "wearable/route_ends.hpp"

#include "geometry/mercator.hpp"

#include <jni.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

// A route by points and the ends of a planned route for the Kotlin side (DraftNative.kt, RouteEndsNative.kt):
// MWMWatchRouteDraft and MWMWatchRouteEnds on watchOS. Points and routes of them are bytes both ways, see
// RoutePoints.kt for the layout.
namespace draft_jni
{
using wearable::RouteDraft;
using wearable::RoutePoint;
using wearable::RoutePoints;

RouteDraft & Draft(jlong handle)
{
  return *reinterpret_cast<RouteDraft *>(handle);
}

wear::ByteReader Read(JNIEnv * env, jbyteArray array)
{
  std::vector<uint8_t> bytes(static_cast<size_t>(env->GetArrayLength(array)));
  env->GetByteArrayRegion(array, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte *>(bytes.data()));
  return wear::ByteReader(std::move(bytes));
}

jbyteArray Take(JNIEnv * env, wear::ByteWriter && writer)
{
  auto const bytes = writer.Take();
  jbyteArray array = env->NewByteArray(static_cast<jsize>(bytes.size()));
  env->SetByteArrayRegion(array, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte const *>(bytes.data()));
  return array;
}

RoutePoint ReadPoint(wear::ByteReader & reader)
{
  auto const place = reader.Place();
  return {place, reader.String()};
}

std::optional<RoutePoint> ReadKnown(wear::ByteReader & reader)
{
  return reader.Raw<uint8_t>() != 0 ? std::optional(ReadPoint(reader)) : std::nullopt;
}

RoutePoint ToPoint(JNIEnv * env, jbyteArray array)
{
  auto reader = Read(env, array);
  return ReadPoint(reader);
}

// Empty for none.
std::optional<RoutePoint> ToKnown(JNIEnv * env, jbyteArray array)
{
  auto reader = Read(env, array);
  return reader.IsEmpty() ? std::nullopt : std::optional(ReadPoint(reader));
}

RoutePoints ToRoute(JNIEnv * env, jbyteArray array)
{
  auto reader = Read(env, array);
  RoutePoints route;
  route.m_start = ReadKnown(reader);
  route.m_stops.resize(static_cast<size_t>(reader.Raw<int32_t>()));
  for (auto & stop : route.m_stops)
    stop = ReadPoint(reader);
  route.m_finish = ReadKnown(reader);
  return route;
}

void Write(wear::ByteWriter & w, bool value)
{
  w.Raw<uint8_t>(value ? 1 : 0);
}

void Write(wear::ByteWriter & w, RoutePoint const & point)
{
  w.Place(point.m_point);
  w.String(point.m_name);
}

void Write(wear::ByteWriter & w, std::vector<RoutePoint> const & points)
{
  w.Raw(static_cast<int32_t>(points.size()));
  for (auto const & point : points)
    Write(w, point);
}

void Write(wear::ByteWriter & w, std::optional<RoutePoint> const & point)
{
  Write(w, point.has_value());
  if (point)
    Write(w, *point);
}

void Write(wear::ByteWriter & w, RoutePoints const & route)
{
  Write(w, route.m_start);
  Write(w, route.m_stops);
  Write(w, route.m_finish);
}

void Write(wear::ByteWriter & w, RouteDraft::Mark const & mark)
{
  w.Place(mark.m_point);
  w.String(mark.m_letter);
  Write(w, mark.m_isChosen);
}

void Write(wear::ByteWriter & w, RouteDraft::Card const & card)
{
  w.Raw(card.m_title);
  w.Raw(card.m_details);
  w.Raw(card.m_button);
  Write(w, card.m_isEnabled);
  w.Raw(card.m_otherStart);
  Write(w, card.m_canGoBack);
  Write(w, card.m_isFromUser);
  Write(w, card.m_isLocating);
  w.String(card.m_letter);
  w.String(card.m_length);
  w.String(card.m_text);
}

template <typename T>
jbyteArray ToBytes(JNIEnv * env, T const & value)
{
  wear::ByteWriter w;
  Write(w, value);
  return Take(env, std::move(w));
}
}  // namespace draft_jni

extern "C"
{
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeCreate(JNIEnv * env, jclass, jbyteArray start)
{
  return reinterpret_cast<jlong>(new wearable::RouteDraft(draft_jni::ToPoint(env, start)));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeDestroy(JNIEnv *, jclass, jlong handle)
{
  delete reinterpret_cast<wearable::RouteDraft *>(handle);
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeButtonGuardSeconds(JNIEnv *, jclass)
{
  return wearable::RouteDraft::kButtonGuardSeconds;
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeTapReachPoints(JNIEnv *, jclass)
{
  return wearable::kPickSnapPoints;
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeSetUser(JNIEnv *, jclass, jlong handle,
                                                                                    jdouble lat, jdouble lon)
{
  return draft_jni::Draft(handle).SetUser(mercator::FromLatLon(lat, lon));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeSetCanLocate(JNIEnv *, jclass, jlong handle,
                                                                                     jboolean canLocate)
{
  draft_jni::Draft(handle).SetCanLocate(canLocate);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeSetStartsAtUser(JNIEnv *, jclass, jlong handle,
                                                                                        jboolean startsAtUser)
{
  draft_jni::Draft(handle).SetStartsAtUser(startsAtUser);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeTap(JNIEnv * env, jclass, jlong handle,
                                                                            jdouble lat, jdouble lon,
                                                                            jdouble radiusMeters, jbyteArray target)
{
  auto const reach = mercator::RectByCenterLatLonAndSizeInMeters(lat, lon, radiusMeters).SizeX() / 2;
  draft_jni::Draft(handle).Tap(mercator::FromLatLon(lat, lon), reach, draft_jni::ToPoint(env, target));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativePut(JNIEnv * env, jclass, jlong handle,
                                                                            jbyteArray target)
{
  draft_jni::Draft(handle).Put(draft_jni::ToPoint(env, target));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeAccept(JNIEnv *, jclass, jlong handle)
{
  draft_jni::Draft(handle).Accept();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeRemove(JNIEnv *, jclass, jlong handle)
{
  draft_jni::Draft(handle).Remove();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeBack(JNIEnv *, jclass, jlong handle)
{
  draft_jni::Draft(handle).Back();
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeWaitForUser(JNIEnv *, jclass, jlong handle,
                                                                                    jboolean isRound)
{
  draft_jni::Draft(handle).WaitForUser(isRound);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeStopWaiting(JNIEnv *, jclass, jlong handle)
{
  draft_jni::Draft(handle).StopWaiting();
}

// 1 for a round route, 0 for another, -1 while none is to be made.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeTakeAwaited(JNIEnv *, jclass, jlong handle)
{
  auto const isRound = draft_jni::Draft(handle).TakeAwaited();
  return isRound ? static_cast<jint>(*isRound) : -1;
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeMakeRoute(JNIEnv * env, jclass,
                                                                                        jlong handle, jboolean isRound,
                                                                                        jboolean isFromFirstPoint)
{
  return draft_jni::ToBytes(env, draft_jni::Draft(handle).MakeRoute(isRound, isFromFirstPoint));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeSetRoute(JNIEnv * env, jclass, jlong handle,
                                                                                 jbyteArray route)
{
  draft_jni::Draft(handle).SetRoute(draft_jni::ToRoute(env, route));
}

// The count, then the points.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeRoute(JNIEnv * env, jclass, jlong handle,
                                                                                    jboolean isRound)
{
  return draft_jni::ToBytes(env, draft_jni::Draft(handle).GetRoute(isRound));
}

// All that is drawn and told of it now, see DraftState.read in Kotlin.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeState(JNIEnv * env, jclass, jlong handle)
{
  auto const & draft = draft_jni::Draft(handle);
  wear::ByteWriter w;
  for (bool const flag : {draft.CanPut(), draft.IsEmpty(), draft.StartsAtUser(), draft.AsksForStart(),
                          draft.IsWaiting(), draft.IsRoundAwaited()})
    draft_jni::Write(w, flag);
  w.Raw(draft.GetCross());
  draft_jni::Write(w, draft.GetCard());
  auto const marks = draft.GetMarks();
  w.Raw(static_cast<int32_t>(marks.size()));
  for (auto const & mark : marks)
    draft_jni::Write(w, mark);
  auto const pin = draft.GetPin();
  draft_jni::Write(w, pin.has_value());
  if (pin)
    draft_jni::Write(w, *pin);
  auto const leg = draft.GetLegToFind();
  draft_jni::Write(w, leg.has_value());
  if (leg)
  {
    w.Raw(leg->m_id);
    w.Place(leg->m_from);
    w.Place(leg->m_to);
  }
  return draft_jni::Take(env, std::move(w));
}

// For WearMapNative.nativeSetDraft: the count, then of each whether it is dashed and its points.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeLines(JNIEnv * env, jclass, jlong handle)
{
  auto const lines = draft_jni::Draft(handle).GetLines();
  wear::ByteWriter w;
  w.Raw(static_cast<int32_t>(lines.size()));
  for (auto const & line : lines)
  {
    draft_jni::Write(w, line.m_isDashed);
    w.LatLons(line.m_points);
  }
  return draft_jni::Take(env, std::move(w));
}

// Latitude and longitude pairs.
JNIEXPORT jfloatArray JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeOutline(JNIEnv * env, jclass,
                                                                                       jlong handle)
{
  std::vector<jfloat> latLons;
  for (auto const & point : draft_jni::Draft(handle).GetOutline())
  {
    auto const latLon = mercator::ToLatLon(point);
    latLons.push_back(static_cast<float>(latLon.m_lat));
    latLons.push_back(static_cast<float>(latLon.m_lon));
  }
  jfloatArray array = env->NewFloatArray(static_cast<jsize>(latLons.size()));
  env->SetFloatArrayRegion(array, 0, static_cast<jsize>(latLons.size()), latLons.data());
  return array;
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeIsAwaited(JNIEnv *, jclass, jlong handle,
                                                                                      jint leg)
{
  return draft_jni::Draft(handle).IsAwaited(static_cast<uint32_t>(leg));
}

// Takes the found one (RouterNative.nativeFindDraftLeg) in any case.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeSetLeg(JNIEnv *, jclass, jlong handle,
                                                                                   jint leg, jlong found)
{
  std::unique_ptr<wearable::RouteDraft::Leg> const taken(reinterpret_cast<wearable::RouteDraft::Leg *>(found));
  return draft_jni::Draft(handle).SetLeg(static_cast<uint32_t>(leg), std::move(*taken));
}

// Of one found for a draft that is gone.
JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeDropLeg(JNIEnv *, jclass, jlong found)
{
  delete reinterpret_cast<wearable::RouteDraft::Leg *>(found);
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_DraftNative_nativeForgetLegs(JNIEnv *, jclass, jlong handle)
{
  draft_jni::Draft(handle).ForgetLegs();
}

// The count, then of each the choice, whether it is in use, its name and letter. The user is empty while not known.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouteEndsNative_nativeRows(JNIEnv * env, jclass, jint end,
                                                                                       jbyteArray route,
                                                                                       jbyteArray user,
                                                                                       jboolean canLocate)
{
  auto const rows = wearable::GetEndRows(static_cast<wearable::RouteEnd>(end), draft_jni::ToRoute(env, route),
                                         draft_jni::ToKnown(env, user), canLocate);
  wear::ByteWriter w;
  w.Raw(static_cast<int32_t>(rows.size()));
  for (auto const & row : rows)
  {
    w.Raw(row.m_choice);
    draft_jni::Write(w, row.m_isInUse);
    w.String(row.m_name);
    w.String(row.m_letter);
  }
  return draft_jni::Take(env, std::move(w));
}

// The picked point is empty for none.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouteEndsNative_nativeSet(JNIEnv * env, jclass,
                                                                                      jbyteArray route, jint end,
                                                                                      jint choice, jbyteArray picked,
                                                                                      jbyteArray user)
{
  return draft_jni::ToBytes(
      env, wearable::SetRouteEnd(draft_jni::ToRoute(env, route), static_cast<wearable::RouteEnd>(end),
                                 static_cast<wearable::EndChoice>(choice), draft_jni::ToKnown(env, picked),
                                 draft_jni::ToKnown(env, user)));
}

// Empty when there is nothing to turn round.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_RouteEndsNative_nativeReversed(JNIEnv * env, jclass,
                                                                                           jbyteArray route,
                                                                                           jbyteArray user)
{
  auto const reversed = wearable::GetReversed(draft_jni::ToRoute(env, route), draft_jni::ToKnown(env, user));
  return reversed ? draft_jni::ToBytes(env, *reversed) : env->NewByteArray(0);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_RouteEndsNative_nativeIsSamePlace(JNIEnv *, jclass,
                                                                                            jdouble lat, jdouble lon,
                                                                                            jdouble otherLat,
                                                                                            jdouble otherLon)
{
  return wearable::IsSamePlace(mercator::FromLatLon(lat, lon), mercator::FromLatLon(otherLat, otherLon));
}
}
