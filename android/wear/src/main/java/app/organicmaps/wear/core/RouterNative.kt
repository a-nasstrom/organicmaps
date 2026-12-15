package app.organicmaps.wear.core

/** The router of WearRouterJni.cpp: MWMWatchRouter's planning. One thread builds; [nativeCancel] from any. */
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
