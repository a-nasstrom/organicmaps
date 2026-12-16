package app.organicmaps.wear.core

/** Whether the user rests (wearable::StationaryDetector); the times in seconds of a clock that does not sleep. */
internal object RestNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    @JvmStatic
    external fun nativeCreate(): Long

    @JvmStatic
    external fun nativeDestroy(detector: Long)

    /** The motion sensor tells the user moves, or has told nothing for a while. */
    @JvmStatic
    external fun nativeOnMotion(detector: Long, isStill: Boolean, seconds: Double)

    @JvmStatic
    external fun nativeOnPosition(detector: Long, lat: Double, lon: Double, accuracy: Double, seconds: Double)

    @JvmStatic
    external fun nativeTick(detector: Long, seconds: Double)

    @JvmStatic
    external fun nativeIsResting(detector: Long): Boolean
}
