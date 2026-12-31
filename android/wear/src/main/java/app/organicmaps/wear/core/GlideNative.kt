package app.organicmaps.wear.core

/**
 * What a glide draws and when (wearable/glide_picture.hpp): WearGlideJni.cpp, as WatchPositionMarker's on watchOS. The
 * arrays are the values of GlidePicture, GlideAim and GlideScreen; times in seconds of the clock of PositionHeading.
 */
internal object GlideNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** Whether what is on the screen moves by what can be seen from the [drawn] picture to the [next] one. */
    @JvmStatic
    external fun nativeIsShiftSeen(drawn: DoubleArray, next: DoubleArray, screen: DoubleArray): Boolean

    /** The seconds without a step, beyond the next frame, after the one to the [next] picture at the time. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativePause(
        drawn: DoubleArray,
        next: DoubleArray,
        heading: Long,
        marker: Long,
        aim: DoubleArray,
        seconds: Double,
        screen: DoubleArray,
    ): Double

    /** The mark's steps of a pause, between the times. */
    @JvmStatic
    external fun nativeStep(marker: Long, heading: Long, aim: DoubleArray, from: Double, to: Double)
}
