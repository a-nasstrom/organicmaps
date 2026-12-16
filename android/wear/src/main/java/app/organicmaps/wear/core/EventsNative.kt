package app.organicmaps.wear.core

/** What a workout notices on its own: a stop, a lap, its start again (wearable::workout_events). */
internal object EventsNative {
    const val PAUSED = 1
    const val RESUMED = 2

    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** Laps of `lapMeters`, none for 0. */
    @JvmStatic
    external fun nativeCreate(autoPause: Boolean, bicycle: Boolean, lapMeters: Double): Long

    @JvmStatic
    external fun nativeDestroy(events: Long)

    /** 0 for nothing, [PAUSED] or [RESUMED]; the speed negative when not known. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativePosition(
        events: Long,
        lat: Double,
        lon: Double,
        seconds: Double,
        speed: Double,
        accuracy: Double,
    ): Int

    /** The time without a new position. */
    @JvmStatic
    external fun nativeTick(events: Long, seconds: Double): Int

    /** The number, the meters and the seconds of a lap that ended here; null when none did. */
    @JvmStatic
    external fun nativeLap(events: Long, meters: Double, seconds: Double, byHand: Boolean): DoubleArray?

    @JvmStatic
    external fun nativeSetStart(events: Long, lat: Double, lon: Double)

    @JvmStatic
    external fun nativeIsBackAtStart(events: Long, lat: Double, lon: Double, seconds: Double): Boolean
}
