package app.organicmaps.wear.core

/** The router of WearRouterJni.cpp: MWMWatchRouter. One thread builds and updates; [nativeCancel] from any. */
@Suppress("TooManyFunctions")
internal object RouterNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /**
     * The way of travel (RouteType's code) the watch takes the phone's route of this router as (WearRouter's ordinal,
     * routing::RouterType); -1 when it does not take it (wearable::phone_route::GetWatchVehicle).
     */
    @JvmStatic
    external fun nativePhoneRouteType(router: Int): Int

    /**
     * The phone's route the watch takes over: its rest (lat, lon pairs) forward from the user's point on it, searched
     * from what the phone had left ([metersLeft], negative when not known) or else from its start
     * (wearable::phone_route::GetHandOverLine).
     */
    @JvmStatic
    external fun nativeHandOverLine(latLons: FloatArray, metersLeft: Double, lat: Double, lon: Double): FloatArray

    /**
     * When a route is built anew from where the user is (wearable::RouteRebuild); destroyed by [nativeRebuildDestroy].
     */
    @JvmStatic
    external fun nativeRebuildCreate(): Long

    @JvmStatic
    external fun nativeRebuildDestroy(rebuild: Long)

    /** A position while guided, monotonic seconds: [REBUILD_NONE], [REBUILD_BUILD] or [REBUILD_COULD_NOT]. */
    @JvmStatic
    @Suppress("LongParameterList") // The JNI signature of RouteRebuild::OnPosition, which the bridge tests call as is.
    external fun nativeRebuildOnPosition(
        rebuild: Long,
        mono: Double,
        lat: Double,
        lon: Double,
        offRoute: Boolean,
        hasMap: Boolean,
    ): Int

    @JvmStatic
    external fun nativeRebuildOnBuilt(rebuild: Long, mono: Double, success: Boolean)

    /** A new route followed. */
    @JvmStatic
    external fun nativeRebuildReset(rebuild: Long)

    /** The user asks to try again: at the next position off the route, the failures counted anew. */
    @JvmStatic
    external fun nativeRebuildRetry(rebuild: Long)

    /** Since the failures were told, until a route is found, the user is back on the route or retries. */
    @JvmStatic
    external fun nativeRebuildCouldNot(rebuild: Long): Boolean

    /** Told because the watch has no map at the position, not for no way found. */
    @JvmStatic
    external fun nativeRebuildNoMap(rebuild: Long): Boolean

    // wearable::RouteRebuild::Action, in its order.
    const val REBUILD_NONE = 0
    const val REBUILD_BUILD = 1

    /**
     * Six failures in a row, or no map at the position: told once; the tries go on, after the longest pause and some
     * way moved, at once on a map again.
     */
    const val REBUILD_COULD_NOT = 2

    /** Whether to ask about the next stop passed by (wearable::MissedStop); destroyed by [nativeMissedDestroy]. */
    @JvmStatic
    external fun nativeMissedCreate(): Long

    @JvmStatic
    external fun nativeMissedDestroy(missed: Long)

    /**
     * A position while guided; the stop NaN without one that may be taken out, the meters along the route to it NaN
     * when not known. True when the question comes with it.
     */
    @JvmStatic
    @Suppress("LongParameterList")
    external fun nativeMissedOnPosition(
        missed: Long,
        lat: Double,
        lon: Double,
        accuracy: Double,
        stopLat: Double,
        stopLon: Double,
        metersToStop: Double,
        offRoute: Boolean,
    ): Boolean

    /** The question stands. */
    @JvmStatic
    external fun nativeMissedIsAsked(missed: Long): Boolean

    /** By the user: this stop is not asked about any more. */
    @JvmStatic
    external fun nativeMissedClose(missed: Long)

    /** Another route, by the user. */
    @JvmStatic
    external fun nativeMissedReset(missed: Long)

    /** Asked of each [app.organicmaps.wear.route.Notice] by its ordinal: neither its tap nor its voice. */
    @JvmStatic
    external fun nativeMissedMutes(missed: Long, notice: Int): Boolean

    /**
     * A leg of a route by points between two points, by [type] (RouteType's code): for [DraftNative.nativeSetLeg] or
     * [DraftNative.nativeDropLeg]; 0 when cancelled. The route kept is not touched.
     */
    @JvmStatic
    @Suppress("LongParameterList")
    external fun nativeFindDraftLeg(
        router: Long,
        type: Int,
        fromLat: Double,
        fromLon: Double,
        toLat: Double,
        toLon: Double,
    ): Long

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
     * from it to a chosen start; [isGoingOn]: a stop skipped, the user goes on the way they go; [knownRoads] of a
     * recovered outing, on the way those of the kept route hold. A RouteResult ordinal.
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
        isGoingOn: Boolean,
        knownRoads: String,
    ): Int

    /** A new approach from where the user is to the route's start, the route kept. A RouteResult ordinal. */
    @JvmStatic
    external fun nativeBuildApproach(router: Long, lat: Double, lon: Double): Int

    /**
     * Along a trail of the map data, from the tapped entry when there is one, in its direction or reversed, with the
     * approach from the user. A RouteResult ordinal.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeFollowTrail(
        router: Long,
        type: Int,
        map: String,
        relation: Int,
        userLat: Double,
        userLon: Double,
        hasEntry: Boolean,
        entryLat: Double,
        entryLon: Double,
        isReversed: Boolean,
        fromStart: Boolean,
    ): Int

    /**
     * Along a track of latitude and longitude pairs from its first point, with the approach to it, or entered straight
     * from the user without one (a recovered navigation's line).
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeFollowTrack(
        router: Long,
        type: Int,
        track: FloatArray,
        userLat: Double,
        userLon: Double,
        hasApproach: Boolean,
        fromStart: Boolean,
    ): Int

    /**
     * Along a way back (SessionNative.nativeWayBack's line and breaks), always from its first point: over its breaks by
     * the map's roads and paths (wearable::RouteBuilder::BuildWayBack).
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeFollowWayBack(
        router: Long,
        type: Int,
        line: FloatArray,
        breaks: IntArray,
        userLat: Double,
        userLon: Double,
    ): Int

    /**
     * Off the way in a break (NavigationState.rebuilds with isInBreak): a new way over it, then the way back as it was;
     * the kept one stays when none is found.
     */
    @JvmStatic
    external fun nativeRebuildWayBack(router: Long, userLat: Double, userLon: Double): Int

    /** The breaks of the way back kept, from and to in meters along the route: drawn as an approach. */
    @JvmStatic
    external fun nativeBreaks(router: Long): DoubleArray

    /**
     * The segments of the route kept over the ground, off any way, by their first points in its line
     * (wearable::GetGroundSegments): drawn dashed.
     */
    @JvmStatic
    external fun nativeGround(router: Long): IntArray

    /** The trail or track kept is entered at its nearest point, its start being much farther (run G3). */
    @JvmStatic
    external fun nativeEntersAtNearest(router: Long): Boolean

    /** The maps under a line that are not on the watch. */
    @JvmStatic
    external fun nativeMissingMapsAlong(router: Long, line: FloatArray): Array<String>

    /** The surfaces and the ways under a recorded track, see WearRouter::GetTrackComposition. */
    @JvmStatic
    external fun nativeTrackComposition(router: Long, track: FloatArray): ByteArray

    /** A workout's counted way, its track broken at `starts`: see wearable::GetWayComposition. */
    @JvmStatic
    external fun nativeWayComposition(router: Long, track: FloatArray, starts: IntArray): ByteArray

    /** The trails near a point, the nearest first, see WearRouter::FindTrails. */
    @JvmStatic
    external fun nativeFindTrails(router: Long, lat: Double, lon: Double, radiusMeters: Double): ByteArray

    /**
     * "To here" of a trail (wearable::GetNearestTrailPoint): the latitude and longitude of its point nearest to the
     * place, and 1 when the place is on the trail, else 0; empty when the trail cannot be read.
     */
    @JvmStatic
    external fun nativeTrailPoint(router: Long, map: String, relation: Int, lat: Double, lon: Double): DoubleArray

    /** A trail's lines and heights, with the entry on them, see WearRouter::GetTrail. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeTrail(
        router: Long,
        map: String,
        relation: Int,
        hasEntry: Boolean,
        lat: Double,
        lon: Double,
    ): ByteArray

    /** Told the share done while round trips are looked for, on the router's thread. */
    interface Progress {
        fun onProgress(share: Double)
    }

    /**
     * Round trips from a point back to it, see WearRouter::FindLoops: `side` an eighth of the compass, negative for any
     * direction; `towardsLat` and `towardsLon` NaN without a point to go towards, which comes before the side.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeFindLoops(
        router: Long,
        type: Int,
        lat: Double,
        lon: Double,
        lengthMeters: Double,
        climb: Int,
        surface: Int,
        side: Int,
        towardsLat: Double,
        towardsLon: Double,
        progress: Progress,
    ): ByteArray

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

    /**
     * From the user to a place this far along the route (wearable::Guidance::GetWayTo): meters, then seconds at the
     * user's pace with the rests, the approach included while on it; empty without a route. From any thread.
     */
    @JvmStatic
    external fun nativeWayTo(router: Long, routeMeters: Double): DoubleArray

    /**
     * The workout's outing so far ([SessionNative.nativeOuting]), before each position on the router's thread: the
     * rests the arrival counts, learned for the way of travel, and the way done before a kill.
     */
    @JvmStatic
    external fun nativeSetOuting(
        router: Long,
        outingId: Long,
        movingSeconds: Double,
        restSeconds: Double,
        doneMeters: Double,
    )

    /**
     * The arrival with the rests now, the outing ([SessionNative.nativeOuting]) set first: each second while the
     * workout is paused, as no position comes then; 0 without a route. From any thread.
     */
    @JvmStatic
    external fun nativeArrivalSeconds(
        router: Long,
        outingId: Long,
        movingSeconds: Double,
        restSeconds: Double,
        doneMeters: Double,
    ): Double

    /**
     * The place to tell now of those ordered along the route, from [first] on, -1 for none
     * (wearable::route_ahead::GetNearPlace).
     */
    @JvmStatic
    external fun nativeNearPlace(routeMeters: DoubleArray, first: Int, passedMeters: Double): Int

    /** The climbing between two distances of an elevation profile. */
    @JvmStatic
    external fun nativeAscent(distances: FloatArray, cumAscents: FloatArray, from: Double, to: Double): Double

    /** The pace learned (wearable::PersonalPace::ToString). */
    @JvmStatic
    external fun nativePace(router: Long, bicycle: Boolean): String

    @JvmStatic
    external fun nativeCancel(router: Long)

    @JvmStatic
    external fun nativeClear(router: Long)

    /** The route planned is kept while another is built in its place (wearable::RouteAside). */
    @JvmStatic
    external fun nativePutAside(router: Long)

    @JvmStatic
    external fun nativeDropAside(router: Long)

    @JvmStatic
    external fun nativeTakeBack(router: Long)

    /** The kept route, see WearRouter::GetRouteData; empty without one. */
    @JvmStatic
    external fun nativeRouteData(router: Long): ByteArray

    /** The maps a route through the points needs that are not on the watch. */
    @JvmStatic
    external fun nativeMissingMaps(router: Long, lats: DoubleArray, lons: DoubleArray): Array<String>

    /** The maps under the approach and the kept route that are not on the watch. */
    @JvmStatic
    external fun nativeMissingMapsAlongRoute(router: Long): Array<String>

    /** Roads as bits: ferry, unpaved, steps, difficult trails. */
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

    /**
     * The light at the arrival (Navigator.Light's number: 0 day, 1 close to the sunset, 2 after it, 3 dark) and the
     * sunset there, seconds since 1970.
     */
    @JvmStatic
    external fun nativeArrivalLight(lat: Double, lon: Double, nowSeconds: Long, arrivalSeconds: Long): LongArray

    /** Whether a navigation may start from a position this old, seconds; else it waits for the next (run G5). */
    @JvmStatic
    external fun nativeIsPositionFreshForStart(ageSeconds: Double): Boolean

    /** The days an arrival is after today in local time (wearable::daylight::GetDaysAfter): 0 today, 1 tomorrow. */
    @JvmStatic
    external fun nativeDaysAfter(nowSeconds: Long, nowUtcOffset: Int, arrivalSeconds: Long, arrivalUtcOffset: Int): Int
}
