#include "wearable/navigation_screen.hpp"

#include <jni.h>

extern "C"
{
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_NoticeNative_nativeMayNoticeOverTurn(JNIEnv *, jclass,
                                                                                               jdouble metersToTurn)
{
  return wearable::screen::MayNoticeOverTurn(metersToTurn);
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_NoticeNative_nativeMayTellPassing(
    JNIEnv *, jclass, jdouble metersToTurn, jboolean isTurnPanelDue, jboolean isTapped, jboolean isNoticeShown,
    jboolean isRouteLost)
{
  return wearable::screen::MayTellPassing({.m_metersToTurn = metersToTurn,
                                           .m_isTurnPanelDue = isTurnPanelDue == JNI_TRUE,
                                           .m_isTapped = isTapped == JNI_TRUE,
                                           .m_isNoticeShown = isNoticeShown == JNI_TRUE,
                                           .m_isRouteLost = isRouteLost == JNI_TRUE});
}

JNIEXPORT jdouble JNICALL Java_app_organicmaps_wear_core_NoticeNative_nativeTapDelay(JNIEnv *, jclass, jint asked,
                                                                                     jint playing,
                                                                                     jdouble playingSecondsLeft)
{
  using wearable::screen::TapRank;
  return wearable::screen::GetTapDelay(static_cast<TapRank>(asked), static_cast<TapRank>(playing), playingSecondsLeft);
}
}  // extern "C"
