#include "wearable/navigation_screen.hpp"

#include <jni.h>

extern "C"
{
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_NoticeNative_nativeMayTellPassing(
    JNIEnv *, jclass, jdouble metersToTurn, jboolean isBicycle, jboolean isTurnPanelDue, jboolean isTapped,
    jboolean isNoticeShown, jboolean isRouteLost)
{
  return wearable::screen::MayTellPassing({.m_metersToTurn = metersToTurn,
                                           .m_isBicycle = isBicycle == JNI_TRUE,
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
