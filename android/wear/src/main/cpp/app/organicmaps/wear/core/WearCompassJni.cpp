#include "wearable/position_heading.hpp"

#include <jni.h>

// The compass on the position button (CompassNative.kt).
extern "C"
{
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CompassNative_nativeSide(JNIEnv *, jclass, jdouble north,
                                                                               jint shownSide)
{
  return wearable::GetCompassSide(north, shownSide);
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CompassNative_nativeTurn(JNIEnv *, jclass, jdouble north,
                                                                               jint shownTurn)
{
  return wearable::GetCompassTurn(north, shownTurn);
}
}
