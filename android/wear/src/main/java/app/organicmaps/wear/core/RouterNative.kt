package app.organicmaps.wear.core

/** The router of WearRouterJni.cpp: MWMWatchRouter. One thread builds and updates; [nativeCancel] from any. */
@Suppress("TooManyFunctions")
internal object RouterNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** On the map's data (WearMapNative.nativeCreate's handle). */
    @JvmStatic
    external fun nativeCreate(map: Long): Long

    @JvmStatic
    external fun nativeDestroy(router: Long)

    /** The country maps on the watch to route over. */
    @JvmStatic
    external fun nativeSetCountries(router: Long, countries: Array<String>)

    /** The kept paces on foot and by bicycle (wearable::PersonalPace::ToString); empty for none yet. */
    @JvmStatic
    external fun nativeSetPaces(router: Long, foot: String, bicycle: String)

    /**
     * Through the points: the start, the stops, the finish (RouteType ordinal); with the user's position, the approach
     * from it to a chosen start. A RouteResult ordinal.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeBuild(
        router: Long,
        type: Int,
        lats: DoubleArray,
        lons: DoubleArray,
        hasUser: Boolean,
        userLat: Double,
        userLon: Double,
    ): Int

    /** A new approach from where the user is to the route's start, the route kept. A RouteResult ordinal. */
    @JvmStatic
    external fun nativeBuildApproach(router: Long, lat: Double, lon: Double): Int

    /**
     * The guidance at a position, see WearRouter::Update; empty without a route. The time in seconds since 1970, the
     * speed in meters per second and the course negative when not known.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeUpdate(
        router: Long,
        timestamp: Double,
        lat: Double,
        lon: Double,
        accuracy: Double,
        speed: Double,
        course: Double,
    ): ByteArray

    /** The language of the spoken instructions, one of data/sound-strings; English without it. */
    @JvmStatic
    external fun nativeSetVoiceLocale(router: Long, locale: String)

    /** The spoken "Recalculating the route" and "You have arrived". */
    @JvmStatic
    external fun nativeRecalculatingText(router: Long): String

    @JvmStatic
    external fun nativeArrivedText(router: Long): String

    /** What lies ahead on the kept route, see WearRouter::FindAhead; empty without one. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeFindAhead(
        router: Long,
        markLats: DoubleArray,
        markLons: DoubleArray,
        markNames: Array<String>,
        stopLats: DoubleArray,
        stopLons: DoubleArray,
        language: String,
    ): ByteArray

    /** At the user's pace between two distances of the kept route; from any thread. */
    @JvmStatic
    external fun nativeSeconds(router: Long, fromMeters: Double, toMeters: Double): Double

    /** The climbing between two distances of an elevation profile. */
    @JvmStatic
    external fun nativeAscent(distances: FloatArray, altitudes: FloatArray, from: Double, to: Double): Double

    /** The pace learned (wearable::PersonalPace::ToString). */
    @JvmStatic
    external fun nativePace(router: Long, bicycle: Boolean): String

    @JvmStatic
    external fun nativeCancel(router: Long)

    @JvmStatic
    external fun nativeClear(router: Long)

    /** The kept route, see WearRouter::GetRouteData; empty without one. */
    @JvmStatic
    external fun nativeRouteData(router: Long): ByteArray

    /** The maps a route through the points needs that are not on the watch. */
    @JvmStatic
    external fun nativeMissingMaps(router: Long, lats: DoubleArray, lons: DoubleArray): Array<String>

    /** The maps under the approach and the kept route that are not on the watch. */
    @JvmStatic
    external fun nativeMissingMapsAlongRoute(router: Long): Array<String>

    /** Roads as bits: toll, motorway, ferry, unpaved, steps, difficult trails. */
    @JvmStatic
    external fun nativeSupportedRoads(type: Int): Int

    @JvmStatic
    external fun nativeAvoidedRoads(type: Int): Int

    @JvmStatic
    external fun nativeSetAvoidedRoads(type: Int, roads: Int)

    /** 1 flat ways preferred, 2 paved ones. */
    @JvmStatic
    external fun nativePreferences(type: Int): Int

    @JvmStatic
    external fun nativeSetPreferences(type: Int, preferences: Int)

    /** How steep a grade (rise over run) is for the way of travel, 1 flat to 5 steep. */
    @JvmStatic
    external fun nativeSlopeGrade(cycling: Boolean, grade: Double): Int

    /** The light at the arrival (0 day, 1 after the sunset, 2 dark) and the sunset there, seconds since 1970. */
    @JvmStatic
    external fun nativeArrivalLight(lat: Double, lon: Double, nowSeconds: Long, arrivalSeconds: Long): LongArray
}
