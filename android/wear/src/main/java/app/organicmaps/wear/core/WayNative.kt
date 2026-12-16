package app.organicmaps.wear.core

/** Which positions make the way done and how long it is (wearable::WorkoutRouteFilter). */
internal object WayNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** For a way of travel (RouteType ordinal): it tells what is a jump. */
    @JvmStatic
    external fun nativeCreate(type: Int): Long

    @JvmStatic
    external fun nativeDestroy(way: Long)

    /** True when the position is kept; the time in seconds since 1970. */
    @JvmStatic
    external fun nativeAdd(way: Long, timestamp: Double, lat: Double, lon: Double, accuracy: Double): Boolean

    @JvmStatic
    external fun nativeMeters(way: Long): Double
}
