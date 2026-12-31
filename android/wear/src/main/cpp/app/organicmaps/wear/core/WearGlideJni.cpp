#include "wearable/glide_picture.hpp"

#include "geometry/mercator.hpp"

#include <jni.h>

#include <array>
#include <cmath>

namespace
{
template <size_t kFields>
std::array<double, kFields> Read(JNIEnv * env, jdoubleArray fields)
{
  std::array<double, kFields> values;
  env->GetDoubleArrayRegion(fields, 0, kFields, values.data());
  return values;
}

// GlidePicture.kt: the fields in their order, NaN for no position.
wearable::GlidePicture ReadPicture(JNIEnv * env, jdoubleArray fields)
{
  auto const f = Read<18>(env, fields);
  wearable::GlidePicture picture;
  picture.m_center = mercator::FromLatLon(f[0], f[1]);
  picture.m_zoom = f[2];
  picture.m_heading = f[3];
  picture.m_centerOffsetPx = {f[4], f[5]};
  picture.m_tilt = f[6];
  if (std::isnan(f[7]))
    return picture;
  picture.m_position = mercator::FromLatLon(f[7], f[8]);
  picture.m_latestPosition = mercator::FromLatLon(f[9], f[10]);
  picture.m_accuracyMeters = f[11];
  picture.m_mark.m_dotRadius = f[12];
  picture.m_mark.m_arrowSize = f[13];
  picture.m_mark.m_arrowOffset = f[14];
  picture.m_mark.m_angle = f[15];
  picture.m_mark.m_edge = f[16];
  picture.m_isDimmed = f[17] != 0;
  return picture;
}

// GlideAim.kt.
wearable::GlideAim ReadAim(JNIEnv * env, jdoubleArray fields)
{
  auto const f = Read<7>(env, fields);
  return {.m_turn = static_cast<wearable::MapTurn>(f[0]),
          .m_isOuting = f[1] != 0,
          .m_isFollowing = f[2] != 0,
          .m_isMapTurned = f[3] != 0,
          .m_mapHeading = f[4],
          .m_routeCourse = f[5],
          .m_view = static_cast<wearable::View>(f[6])};
}

// GlideScreen.kt.
wearable::GlideScreen ReadScreen(JNIEnv * env, jdoubleArray fields)
{
  auto const f = Read<5>(env, fields);
  return {.m_sizePx = {f[0], f[1]}, .m_isRound = f[2] != 0, .m_pxPerPoint = f[3], .m_tileSizePx = f[4]};
}
}  // namespace

// What a glide draws and when (GlideNative.kt); the marker and the heading are of nativeMarkerCreate and
// nativeHeadingCreate.
extern "C"
{
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_GlideNative_nativeIsShiftSeen(JNIEnv * env, jclass,
                                                                                        jdoubleArray drawn,
                                                                                        jdoubleArray next,
                                                                                        jdoubleArray screen)
{
  return wearable::IsShiftSeen(ReadPicture(env, drawn), ReadPicture(env, next), ReadScreen(env, screen));
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_GlideNative_nativePause(JNIEnv * env, jclass,
                                                                                 jdoubleArray drawn, jdoubleArray next,
                                                                                 jlong heading, jlong marker,
                                                                                 jdoubleArray aim, jdouble seconds,
                                                                                 jdoubleArray screen)
{
  return wearable::GetGlidePause(
      ReadPicture(env, drawn), ReadPicture(env, next), *reinterpret_cast<wearable::PositionHeading *>(heading),
      *reinterpret_cast<wearable::PositionMarker *>(marker), ReadAim(env, aim), seconds, ReadScreen(env, screen));
}

JNIEXPORT void JNICALL Java_app_organicmaps_wear_core_GlideNative_nativeStep(JNIEnv * env, jclass, jlong marker,
                                                                             jlong heading, jdoubleArray aim,
                                                                             jdouble from, jdouble to)
{
  wearable::StepMark(*reinterpret_cast<wearable::PositionMarker *>(marker),
                     *reinterpret_cast<wearable::PositionHeading *>(heading), ReadAim(env, aim), from, to);
}
}
