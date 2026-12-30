package app.organicmaps.wear.core

/**
 * The watch's own core (libs/wearable through android/wear/src/main/cpp). Not thread safe: a map is created and
 * called on one render thread. Buffers are little-endian; their layouts are described in WearMap.cpp.
 */
internal object WearMapNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** Measures labels for the core with the paint that draws them: width and height as float bits, packed. */
    fun interface TextMeasurer {
        fun measure(text: String, fontSize: Float): Long
    }

    /** Paths end with a slash. Resources are read from the APK, as on the phone. The language is a BCP 47 tag. */
    @JvmStatic
    external fun nativeInitPlatform(apkPath: String, writableDir: String, tmpDir: String, languageTag: String)

    @JvmStatic
    external fun nativeCreate(visualScale: Float, language: String): Long

    @JvmStatic
    external fun nativeDestroy(map: Long)

    @JvmStatic
    external fun nativeRegisterMaps(map: Long, dir: String): Int

    /** minLat, minLon, maxLat, maxLon of the country maps, empty when there are none. */
    @JvmStatic
    external fun nativeCountryMapsBounds(map: Long): DoubleArray

    @JvmStatic
    external fun nativeTileSizePx(map: Long): Int

    @JvmStatic
    external fun nativeSymbolsPng(map: Long): ByteArray

    /**
     * The frame composed for a screen, bigger than it by the margin on each side, and tilted by what the screen sees
     * ahead: its width, its height, and the center's place right of and below its middle (WearMap::GetFrame).
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeFrame(
        widthPx: Int,
        heightPx: Int,
        centerOffsetXPx: Float,
        centerOffsetYPx: Float,
        tiltDegrees: Double,
        marginPx: Int,
    ): FloatArray

    /**
     * Whether the points of that frame, two numbers each, are where its tiles are, this far from their edge
     * (wearable::WearableFramework::IsSeen).
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeIsSeen(
        widthPx: Int,
        heightPx: Int,
        centerOffsetXPx: Float,
        centerOffsetYPx: Float,
        tiltDegrees: Double,
        marginPx: Int,
        points: FloatArray,
        sparePx: Float,
    ): Boolean

    // Of the frame for the screen. Plain values rather than an object: nothing to unpack on the native side.
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeVisibleTiles(
        map: Long,
        lat: Double,
        lon: Double,
        zoom: Double,
        widthPx: Int,
        heightPx: Int,
        headingDegrees: Double,
        centerOffsetXPx: Float,
        centerOffsetYPx: Float,
        tiltDegrees: Double,
        marginPx: Int,
    ): FloatArray

    /**
     * What to render for the view the map goes to (wearable::GetTilePlan) at a [step] of [nativeTilePacerStep]:
     * [rendered] are x, y, zoom of every tile there is. How many of them the screen waits for, how many there are, then
     * x, y, zoom of each in the order to render them, and of those the cache keeps.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeTilePlan(
        map: Long,
        lat: Double,
        lon: Double,
        zoom: Double,
        widthPx: Int,
        heightPx: Int,
        headingDegrees: Double,
        centerOffsetXPx: Float,
        centerOffsetYPx: Float,
        tiltDegrees: Double,
        marginPx: Int,
        step: Int,
        rendered: IntArray,
    ): IntArray

    /**
     * Which tiles it is time to render as the user zooms and drags the map (wearable::TilePacer), by the seconds of the
     * uptime; never freed.
     */
    @JvmStatic
    external fun nativeTilePacerCreate(): Long

    /** The zoom the map goes to is another one, now. */
    @JvmStatic
    external fun nativeTilePacerOnZoom(pacer: Long, now: Double)

    @JvmStatic
    external fun nativeTilePacerOnDrag(pacer: Long, now: Double)

    /** wearable::TileStep. */
    @JvmStatic
    external fun nativeTilePacerStep(pacer: Long, now: Double, isSaving: Boolean): Int

    /** To the next step, 0 when none comes by itself. */
    @JvmStatic
    external fun nativeTilePacerSecondsToNext(pacer: Long, now: Double, isSaving: Boolean): Double

    /** True when the style changed: its symbols then differ too. */
    @JvmStatic
    external fun nativeSetStyle(map: Long, outdoors: Boolean, view: Int): Boolean

    /**
     * What the map tells while a navigation or a recording goes on (wearable::Outing): the user's position if known
     * and the screen: its width beside the panel, whether it is round, its size. True when the labels must be placed
     * again; the tiles stay.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeSetOuting(
        map: Long,
        isActive: Boolean,
        hasPosition: Boolean,
        lat: Double,
        lon: Double,
        freeWidthPx: Float,
        isRoundScreen: Boolean,
        widthPx: Int,
        heightPx: Int,
    ): Boolean

    @JvmStatic
    external fun nativeSetTrails(map: Long, hiking: Boolean, cycling: Boolean)

    @JvmStatic
    external fun nativeSetTerrain(map: Long, visible: Boolean)

    @JvmStatic
    external fun nativeRegisterTerrain(map: Long, dir: String): Int

    @JvmStatic
    external fun nativeSetLargeFont(map: Long, large: Boolean)

    @JvmStatic
    external fun nativeInvalidateTiles(map: Long)

    @JvmStatic
    external fun nativeSetImperialUnits(imperial: Boolean)

    /**
     * The view now (View's number) by the appearance setting (Appearance's number) at the place, NaN when none is
     * known, and in how many seconds to ask again, 0 for never.
     */
    @JvmStatic
    external fun nativeCurrentView(appearance: Int, lat: Double, lon: Double): LongArray

    @JvmStatic
    external fun nativeRenderTile(map: Long, x: Int, y: Int, zoom: Int): ByteArray

    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativePlaceOverlays(
        map: Long,
        lat: Double,
        lon: Double,
        zoom: Double,
        widthPx: Int,
        heightPx: Int,
        headingDegrees: Double,
        centerOffsetXPx: Float,
        centerOffsetYPx: Float,
        tiltDegrees: Double,
        marginPx: Int,
        measurer: TextMeasurer,
    ): ByteArray

    /**
     * The marks on the map: places saved on the watch, the selection, the route's points with their letters
     * (wearable::UserMark, MarkShape order); [chosen] is the index of the one larger, with a ring, -1 for none.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeSetMarks(
        map: Long,
        lats: DoubleArray,
        lons: DoubleArray,
        colors: IntArray,
        names: Array<String>,
        shapes: IntArray,
        routePoints: BooleanArray,
        chosen: Int,
    )

    /** The legs of a route by points ([DraftNative.nativeLines]); empty bytes clear them. */
    @JvmStatic
    external fun nativeSetDraft(map: Long, lines: ByteArray)

    /** The marks and lines of the user for a frame, see WriteUserFrame in WearMap.cpp. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeUserFrame(
        map: Long,
        lat: Double,
        lon: Double,
        zoom: Double,
        widthPx: Int,
        heightPx: Int,
        headingDegrees: Double,
        centerOffsetXPx: Float,
        centerOffsetYPx: Float,
        tiltDegrees: Double,
        marginPx: Int,
    ): ByteArray

    /** The named icon or label of the last frame nearest to its point, see WearMap::PlaceAt. */
    @JvmStatic
    external fun nativePlaceAt(map: Long, x: Float, y: Float, radiusPx: Float, iconRadiusPx: Float): ByteArray

    /**
     * What the mark in the middle of the map is drawn to while a point is chosen, over this point of the map at this
     * zoom, by the last frame (wearable::WearableFramework::Pick): for [app.organicmaps.wear.map.PickedPoint]. The
     * user's position is NaN while not known. Once the mark is on what was told last, that stays. [stops]: of the
     * route that may be taken out, the latitude and the longitude of each in turn; [direction]: those of the point the
     * direction to which is shown, empty without one.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativePick(
        map: Long,
        lat: Double,
        lon: Double,
        zoom: Double,
        positionLat: Double,
        positionLon: Double,
        stops: DoubleArray,
        stopNames: Array<String>,
        direction: DoubleArray,
        directionName: String,
    ): ByteArray

    /** A stop may be taken out of the route, to skip it while the route is followed (wearable::MayRemoveStop). */
    @JvmStatic
    external fun nativeMayRemoveStop(isRoutePlanned: Boolean, isRouteFollowed: Boolean, isAlongTrack: Boolean): Boolean

    /**
     * Where a new stop goes among those of a planned route (wearable::GetStopIndex); [way]: the latitudes and the
     * longitudes in turn of the start, the stops and the finish.
     */
    @JvmStatic
    external fun nativeStopIndex(way: DoubleArray, lat: Double, lon: Double): Int

    /** wearable::GetStopLetter. */
    @JvmStatic
    external fun nativeStopLetter(index: Int, isStartMarked: Boolean): String

    /** Another choice begins: what [nativePick] told last is forgotten. */
    @JvmStatic
    external fun nativeResetPick(map: Long)

    /**
     * The mark's parts (wearable::GetPickMark), for [app.organicmaps.wear.map.PickMarkPart]; `hasTarget`: the mark is
     * on something.
     */
    @JvmStatic
    external fun nativePickMark(view: Int, hasTarget: Boolean): ByteArray

    /** The direction to a point from what [nativeDirectionSave] gave, or empty (wearable::PointDirection). */
    @JvmStatic
    external fun nativeDirectionCreate(saved: String): Long

    @JvmStatic
    external fun nativeDirectionSet(direction: Long, lat: Double, lon: Double, name: String)

    @JvmStatic
    external fun nativeDirectionClear(direction: Long)

    /** For the next start of the app. */
    @JvmStatic
    external fun nativeDirectionSave(direction: Long): String

    /** Latitude and longitude, empty without a target. */
    @JvmStatic
    external fun nativeDirectionTarget(direction: Long): DoubleArray

    /** Empty without a target, or when it was set so. */
    @JvmStatic
    external fun nativeDirectionName(direction: Long): String

    /**
     * A tap there takes the direction (wearable::IsOnDirectionMark). [marks]: of the target's mark and of the one at
     * the edge in turn, whether it is shown, x, y; all in pixels of the screen.
     */
    @JvmStatic
    external fun nativeIsOnDirectionMark(marks: DoubleArray, x: Float, y: Float, radiusPx: Float): Boolean

    /** The user is there now: whether the point is reached, true once for a target. */
    @JvmStatic
    external fun nativeDirectionOnPosition(direction: Long, lat: Double, lon: Double): Boolean

    /** In the user's units. */
    @JvmStatic
    external fun nativeDirectionDistance(direction: Long, lat: Double, lon: Double): String

    /** The parts of the mark at the edge or on the target, for [app.organicmaps.wear.map.PickMarkPart]. */
    @JvmStatic
    external fun nativeDirectionMark(view: Int, isEdge: Boolean): ByteArray

    /**
     * Where the marks and the distance are on this map (wearable::GetDirectionMarks), for
     * [app.organicmaps.wear.map.DirectionMarks]. [points]: the target's latitude and longitude, then the position's
     * once it is known; [controls] and [screen] as in [nativeFreeArea]; [panelWidth]: the share of the width a panel
     * at the left takes; [text]: its width and height, then the frame of the way's name when there is one, pixels.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeDirectionMarks(
        map: Long,
        lat: Double,
        lon: Double,
        zoom: Double,
        widthPx: Int,
        heightPx: Int,
        headingDegrees: Double,
        centerOffsetXPx: Float,
        centerOffsetYPx: Float,
        tiltDegrees: Double,
        points: DoubleArray,
        controls: FloatArray,
        screen: FloatArray,
        panelWidth: Double,
        text: FloatArray,
    ): DoubleArray

    /** While the map moves [nativePick] is asked this often at most, in seconds. */
    @JvmStatic
    external fun nativePickStepSeconds(): Double

    /** What the phone's place page tells about the object the last nativePlaceAt or [nativePick] found; or empty. */
    @JvmStatic
    external fun nativePickedInfo(map: Long, language: String): ByteArray

    /** Meters above the sea from the terrain files, NaN where there are none. */
    @JvmStatic
    external fun nativeElevation(map: Long, lat: Double, lon: Double): Double

    /** A map downloaded while the app runs; the regions follow. */
    @JvmStatic
    external fun nativeRegisterMap(map: Long, path: String): Boolean

    /** A map to delete: forgotten first, so that its file can go. */
    @JvmStatic
    external fun nativeDeregisterMap(map: Long, path: String): Boolean

    /** Terrain blocks to delete, by id like "N45E012": forgotten first, so that their files can go. */
    @JvmStatic
    external fun nativeDeregisterTerrain(map: Long, ids: Array<String>)

    /** Data versions of the maps on the watch, the world maps included, see WearMap::GetMapVersions. */
    @JvmStatic
    external fun nativeMapVersions(map: Long): ByteArray

    /** Ids of the maps whose files could not be read: not on the map, offered to download again. */
    @JvmStatic
    external fun nativeBrokenMaps(map: Long): Array<String>

    /** Keys of the phone's search categories, in its order: their translated names are the queries. */
    @JvmStatic
    external fun nativeCategoryKeys(): Array<String>

    /**
     * The phone's search over the maps on the watch, by a name, an address, coordinates or a category (wearable::
     * PlaceSearch), around the map's center: cancels the previous one; the listener gets the results so far on the
     * search's thread, the last time finished.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeSearch(
        map: Long,
        query: String,
        isCategory: Boolean,
        hasPosition: Boolean,
        lat: Double,
        lon: Double,
        centerLat: Double,
        centerLon: Double,
        listener: SearchListener,
    )

    @JvmStatic
    external fun nativeCancelSearch(map: Long)

    /** What an outing of the history is called (wearable::GetOutingName): its name, else the place near its start. */
    @JvmStatic
    external fun nativeOutingName(map: Long, name: String, lat: Double, lon: Double): String

    /** The found place at the point is picked for nativePickedInfo; false when it is not a map object. */
    @JvmStatic
    external fun nativePickFound(map: Long, lat: Double, lon: Double): Boolean

    /** Found places, see WearSearchJni.cpp. */
    fun interface SearchListener {
        fun onResults(bytes: ByteArray, finished: Boolean)
    }

    /** Lines over the map, one after another in `latLons` with the points of each in `counts`; none to clear them. */
    @JvmStatic
    external fun nativeSetHighlight(map: Long, latLons: FloatArray, counts: IntArray, argb: Int)

    /**
     * The planned route, latitude and longitude pairs, with its breaks (RouterNative.nativeBreaks), drawn as an
     * approach, or its segments over the ground (RouterNative.nativeGround), dashed; empty clears it. A trail's or a
     * track's [name] is told where the way along it has none.
     */
    @JvmStatic
    external fun nativeSetRoute(map: Long, route: FloatArray, breaks: DoubleArray, ground: IntArray, name: String)

    /** The approach to the route's start, latitude and longitude pairs; empty clears it. */
    @JvmStatic
    external fun nativeSetApproach(map: Long, approach: FloatArray)

    /** The marks dropped on the outing in their order, latitude and longitude pairs: badges; empty clears them. */
    @JvmStatic
    external fun nativeSetOutingMarks(map: Long, latLons: FloatArray)

    /** The downloadable map covering the point when it is not on the watch, see WearMap::GetMissingMapAt. */
    @JvmStatic
    external fun nativeMissingMapAt(map: Long, lat: Double, lon: Double): ByteArray

    /** The lists' tracks: latitude and longitude pairs, the points of each line and its color. */
    @JvmStatic
    external fun nativeSetTracks(map: Long, latLons: FloatArray, counts: IntArray, colors: IntArray)

    /** 0 under the mark, 1 to its right, 2 none (wearable::UserLayer::NamePlacement). */
    @JvmStatic
    external fun nativeSetNamePlacement(map: Long, placement: Int)

    /** The point in the phone's place page formats: DMS, decimal degrees, UTM, MGRS. */
    @JvmStatic
    external fun nativeFormatCoordinates(lat: Double, lon: Double): Array<String>

    /** Whether it is open now (0 unknown, 1 open, 2 closed, 3 all day) and when that changes, in seconds or 0. */
    @JvmStatic
    external fun nativeOpeningHoursStatus(hours: String, nowSeconds: Long): LongArray

    /**
     * The week from today, Sunday 1: per row the first and the last day, all day (0 or 1), the count of shifts and
     * their minutes from midnight, from and to; null when the hours cannot be listed so.
     */
    @JvmStatic
    external fun nativeWeekSchedule(hours: String, today: Int): IntArray?

    /** A distance and a height as the phone writes them, in the units of the settings. */
    @JvmStatic
    external fun nativeFormatDistance(meters: Double): String

    /** How far a place is from the user, one number wherever it is told (wearable::FormatDistance). */
    @JvmStatic
    external fun nativeDistanceBetween(fromLat: Double, fromLon: Double, toLat: Double, toLon: Double): String

    @JvmStatic
    external fun nativeFormatAltitude(meters: Double): String

    /**
     * The sensors and the frames for what the app does (wearable::GetPowerPlan): location accuracy (0 off,
     * 1 coarse, 2 browse, 3 precise), meters between positions, background location (0 or 1), compass (0 or 1),
     * degrees of a turn before the compass reports it, the map drawn (0 or 1), the least seconds between frames,
     * each position's accuracy followed without the filter (0 or 1), the map rests behind a dialog (0 or 1).
     * `thermal` and `gpsMode` are wearable::Thermal and wearable::GpsMode.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativePowerPlan(
        isVisible: Boolean,
        isAlwaysOn: Boolean,
        isMapShown: Boolean,
        isMapCovered: Boolean,
        isActive: Boolean,
        isStationary: Boolean,
        isLowPower: Boolean,
        thermal: Int,
        gpsMode: Int,
    ): DoubleArray

    /** Moving and lost for the position's mark by the workout's own stop (wearable::PositionTracker); never freed. */
    @JvmStatic
    external fun nativeTrackerCreate(): Long

    @JvmStatic
    external fun nativeTrackerBicycle(tracker: Long, bicycle: Boolean)

    @JvmStatic
    external fun nativeTrackerPlan(tracker: Long, meters: Double, resting: Boolean, seconds: Double)

    @JvmStatic
    external fun nativeTrackerMotion(tracker: Long, motion: Int)

    /** NaN for an unknown accuracy, speed or speed accuracy. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeTrackerFix(
        tracker: Long,
        lat: Double,
        lon: Double,
        seconds: Double,
        accuracy: Double,
        speed: Double,
        speedAccuracy: Double,
    )

    /** At the time: 1 moving, 1 lost, the next change's seconds (NaN for none). */
    @JvmStatic
    external fun nativeTrackerState(tracker: Long, seconds: Double): DoubleArray

    /** Which mark is at the position and its glide to the latest one (wearable::PositionMarker); never freed. */
    @JvmStatic
    external fun nativeMarkerCreate(): Long

    /** The way's course, the compass's look and the last way known at all, each negative when not known. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeMarkerAim(
        marker: Long,
        isOuting: Boolean,
        wayCourse: Double,
        look: Double,
        lastWay: Double,
        isMapTurned: Boolean,
    )

    /** One step of the glide; infinite seconds: at once. */
    @JvmStatic
    external fun nativeMarkerStep(marker: Long, seconds: Double)

    @JvmStatic
    external fun nativeMarkerIsSettled(marker: Long): Boolean

    /** The latest fix's accuracy in meters, not positive when not known; whether the circle changed. */
    @JvmStatic
    external fun nativeMarkerSetAccuracy(marker: Long, meters: Double, seconds: Double): Boolean

    /** The radius the circle of the accuracy is drawn with on the screen (wearable::GetAccuracyRadius). */
    @JvmStatic
    external fun nativeAccuracyRadius(radius: Double, width: Double, height: Double): Double

    /**
     * What to draw, in dp: the dot's radius, the arrow's size, its offset, its angle from the north, the edge of both;
     * the meters of the circle of the accuracy, 0 for none.
     */
    @JvmStatic
    external fun nativeMarkerGet(marker: Long, view: Int): DoubleArray

    /** What tells a round trip apart in its list: its stop nearest the middle of its way (screen::GetLoopPlace). */
    @JvmStatic
    external fun nativeLoopPlace(stopNames: Array<String>): String

    /** The lengths of a round trip to choose from, kilometers or miles (wearable::screen::GetLoopLengths). */
    @JvmStatic
    external fun nativeLoopLengths(isBicycle: Boolean): IntArray

    /** The one of them nearest this length (wearable::screen::GetLoopLength). */
    @JvmStatic
    external fun nativeLoopLength(isBicycle: Boolean, length: Int): Int

    /** The maximum heart rates to choose from, 0 first for none (wearable::screen::GetMaxHeartRates). */
    @JvmStatic
    external fun nativeMaxHeartRates(): IntArray

    /** The main menu's entries in the core's order (wearable::screen::GetMenu), as ScreenLists.MenuEntry. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeMenu(
        isActive: Boolean,
        hasPhoneRoute: Boolean,
        isPhoneGuiding: Boolean,
        isRecording: Boolean,
        hasPosition: Boolean,
        hasDirection: Boolean,
    ): IntArray

    /** The entries wanted during an outing (wearable::screen::GetOutingMenu), as ScreenLists.MenuEntry. */
    @JvmStatic
    external fun nativeOutingMenu(
        isPhoneGuiding: Boolean,
        hasPosition: Boolean,
        hasDirection: Boolean,
        canSkipStop: Boolean,
    ): IntArray

    /**
     * What can be done with the selected place (wearable::screen::GetPlaceActions), as ScreenLists.PlaceAction; `phase`
     * as Navigator.Phase, `wantedEnd` as RouteEnd, -1 for none.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativePlaceActions(
        phase: Int,
        isRecording: Boolean,
        isAlongTrack: Boolean,
        wantedEnd: Int,
        isRoutePoint: Boolean,
        isDirectionTarget: Boolean,
        hasPhoneRoute: Boolean,
        isMarked: Boolean,
        canGoByPoints: Boolean,
        isOnPage: Boolean,
    ): IntArray

    /** The settings' rows with their groups' headers (wearable::screen::GetSettings), as ScreenLists.SettingsRow. */
    @JvmStatic
    external fun nativeSettings(): IntArray

    /** The pages behind the map in their order (wearable::screen::GetPages), as ScreenLists.Page. */
    @JvmStatic
    external fun nativePages(
        hasAhead: Boolean,
        hasMoreFields: Boolean,
        hasRouteHeights: Boolean,
        heights: Int,
        heartRates: Int,
    ): IntArray

    /**
     * The watch's look and the user's way, smoothed by the core as on watchOS (wearable::PositionHeading): a
     * time-weighted circular mean of the compass and of the GPS course, the course trusted from 1.0 m/s until below
     * 0.5 m/s and held under that, the course of the last positions when the GPS gives none; never freed.
     */
    @JvmStatic
    external fun nativeHeadingCreate(): Long

    /** The power plan's heading filter: smaller changes of the compass are not taken. */
    @JvmStatic
    external fun nativeHeadingCompassFilter(heading: Long, degrees: Double)

    /** The power plan's distance filter: with one a user standing gets no positions; 0 while the GPS rests. */
    @JvmStatic
    external fun nativeHeadingDistanceFilter(heading: Long, meters: Double)

    /** A reliable reading of the compass, degrees from the true north; false when it is not taken, by the filter. */
    @JvmStatic
    external fun nativeHeadingCompass(heading: Long, degrees: Double, seconds: Double): Boolean

    /** The compass stopped: its old look goes. */
    @JvmStatic
    external fun nativeHeadingStopCompass(heading: Long)

    /** Whether the user moves: moving, the course is trusted from 0.5 m/s; standing, held 8 s, then gone. */
    @JvmStatic
    external fun nativeHeadingMoving(heading: Long, isMoving: Boolean, seconds: Double)

    /** Where the user goes: along the route while on it, else the course; negative ones are not known. */
    @JvmStatic
    external fun nativeHeadingWayCourse(heading: Long, routeCourse: Double): Double

    /** Whether the user still goes the way the route went where it was matched last, or stands. */
    @JvmStatic
    external fun nativeHeadingStillAlong(heading: Long, routeCourse: Double): Boolean

    /** An outing goes on: it begins without the course held from before it. */
    @JvmStatic
    external fun nativeHeadingOuting(heading: Long, isOuting: Boolean)

    /** NaN for an unknown accuracy, course or speed. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeHeadingFix(
        heading: Long,
        lat: Double,
        lon: Double,
        accuracy: Double,
        course: Double,
        speed: Double,
        seconds: Double,
    )

    /** At the time: the look, the speed, the last way (each negative when not known), 1 when settled. */
    @JvmStatic
    external fun nativeHeadingState(heading: Long, seconds: Double): DoubleArray

    /**
     * How the map turns (wearable::GetMapTurn): asked to turn with the user, on an outing along the way, without one
     * along the compass.
     */
    @JvmStatic
    external fun nativeMapTurn(isOuting: Boolean, isHeadingUp: Boolean): Int

    /** The position button turns the map: with the Compass setting off only on an outing (wearable::MayTurnMap). */
    @JvmStatic
    external fun nativeMayTurnMap(isOuting: Boolean, usesCompass: Boolean): Boolean

    /** The map's heading after a change (wearable::TurnMap): turned only by 5° or more unless forced. */
    @JvmStatic
    external fun nativeTurnMap(turn: Int, current: Double, wayCourse: Double, look: Double, force: Boolean): Double

    /** The map is turned along a direction, not before the first one is known (wearable::IsMapTurned). */
    @JvmStatic
    external fun nativeIsMapTurned(turn: Int, wasTurned: Boolean, wayCourse: Double, look: Double): Boolean

    /**
     * The next turn in full, not only its sign (wearable::screen::IsTurnPanelDue): shortly before it, or a few seconds
     * after the voice told it; [secondsSinceTold] negative when it was not told.
     */
    @JvmStatic
    external fun nativeIsTurnPanelDue(metersToTurn: Double, isBicycle: Boolean, secondsSinceTold: Double): Boolean

    /** How long a notice told once stays over the map (wearable::screen::kOnceNoticeSeconds). */
    @JvmStatic
    external fun nativeOnceNoticeSeconds(): Double

    /** Near the next turn: the dimmed screen is drawn anew at each position (wearable::screen::IsTurnNear). */
    @JvmStatic
    external fun nativeIsTurnNear(metersToTurn: Double): Boolean

    /** A tap or a long tap on the map may open a card: not during an outing (wearable::screen::MayMapTapOpenCard). */
    @JvmStatic
    external fun nativeMayMapTapOpenCard(isOnOuting: Boolean): Boolean

    /** A notice of passing may take the panel's place: the next turn is far, or none (a negative distance). */
    @JvmStatic
    external fun nativeMayNoticeOverTurn(metersToTurn: Double): Boolean

    /**
     * The largest rectangle clear of the [controls] over the map, fours of left, top, right, bottom in pixels
     * (wearable::screen::GetFreeArea): left, top, right, bottom. [screen]: width, height, round (1) or not, pixels per
     * dp. Its search is long: found when the controls change.
     */
    @JvmStatic
    external fun nativeFreeArea(controls: FloatArray, screen: FloatArray): FloatArray

    /**
     * The zoom button, its + and its - among the other [controls] (wearable::screen::GetZoomDial): the middles of each
     * target and of what is drawn in it, x and y in pixels; null when there is no room. [request]: the middle of the
     * target of "my position", x and y, then what a target and what is drawn in it are wide. [ownPlace]: where the
     * user's own mark is beside the panel, null without one.
     */
    @JvmStatic
    external fun nativeZoomDial(
        controls: FloatArray,
        screen: FloatArray,
        request: FloatArray,
        ownPlace: FloatArray?,
    ): FloatArray?

    /**
     * The camera that shows the area ([bounds]: south, west, north, east) whole, the [marks] (a route's ends and stops,
     * latitude and longitude pairs) clear of the [controls] (wearable::screen::FitOnScreen): lat, lon, zoom. [screen]
     * as for [nativeFreeArea], then the tiles' size.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeFitOnScreen(
        bounds: DoubleArray,
        marks: DoubleArray,
        controls: FloatArray,
        freeArea: FloatArray,
        screen: FloatArray,
        isOuting: Boolean,
        isBicycle: Boolean,
        tiltSetting: Double,
    ): DoubleArray

    /**
     * How far to move the map, x and y in pixels, so that the [point] comes clear of the [controls]; zero while it is.
     * [isLeast]: no farther than it needs, not into the free area.
     */
    @JvmStatic
    external fun nativeMoveClear(
        point: FloatArray,
        controls: FloatArray,
        freeArea: FloatArray,
        screen: FloatArray,
        isLeast: Boolean,
    ): FloatArray

    /**
     * A change of the controls this long after the last fit, and after a view was shown, fits it again
     * (wearable::screen::FollowsControls).
     */
    @JvmStatic
    external fun nativeFollowsControls(sinceFit: Double, sinceShown: Double): Boolean

    /** The shown zoom after the seconds on its way to where the crown asks (wearable::screen::GlideZoom). */
    @JvmStatic
    external fun nativeGlideZoom(shown: Double, target: Double, seconds: Double): Double

    /**
     * The zoom the next frame is composed for, from that of the last one, NaN at first
     * (wearable::screen::GetFrameZoom).
     */
    @JvmStatic
    external fun nativeFrameZoom(shown: Double, target: Double, last: Double): Double

    /**
     * The zoom a double tap on the map goes to from this one: two zooms (wearable::screen::GetDoubleTapZoom); in from a
     * route shown whole.
     */
    @JvmStatic
    external fun nativeDoubleTapZoom(zoom: Double, isRouteWhole: Boolean): Double

    /**
     * Whether a place's name is whole there, in pixels: beside the panel, inside the rim and under the clock; hidden
     * otherwise (wearable::screen::IsNameWhole).
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeIsNameWhole(
        widthPx: Int,
        heightPx: Int,
        isRound: Boolean,
        panelPx: Float,
        clockPx: Float,
        left: Float,
        top: Float,
        right: Float,
        bottom: Float,
    ): Boolean

    /** Whether a place's name leaves the position's mark alone, in pixels (wearable::screen::IsNameClearOf). */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeIsNameClearOf(
        x: Float,
        y: Float,
        radiusPx: Float,
        left: Float,
        top: Float,
        right: Float,
        bottom: Float,
    ): Boolean

    /** Whether the followed position is low on the screen (wearable::screen::IsPositionLow). */
    @JvmStatic
    external fun nativeIsPositionLow(isOuting: Boolean, isFollowing: Boolean, isMapTurned: Boolean): Boolean

    /**
     * The position's place while the map follows it, as fractions of the screen's width and height: beside a panel of
     * this share of the width at the left edge, or low, or over a card that comes on the way
     * (wearable::screen::GetFollowedAnchor).
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeFollowedAnchor(
        widthPx: Int,
        heightPx: Int,
        isRound: Boolean,
        panelWidth: Double,
        isLow: Boolean,
        isOverCard: Boolean,
    ): DoubleArray

    /**
     * The zoom once that card comes, for the stop to be seen over its upper edge; `zoom` itself for none
     * (wearable::screen::GetAskedZoom).
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeAskedZoom(
        zoom: Double,
        lat: Double,
        lon: Double,
        stopLat: Double,
        stopLon: Double,
        heading: Double,
        widthPx: Int,
        heightPx: Int,
        isRound: Boolean,
        panelWidth: Double,
        cardTopPx: Double,
        tileSizePx: Int,
        isBicycle: Boolean,
        tiltSetting: Double,
        secondsSinceZoom: Double,
    ): Double

    /** The angle the map is leaned back to; `setting` is MapSettings.tiltDegrees (wearable::GetTiltDegrees). */
    @JvmStatic
    external fun nativeTiltDegrees(isOuting: Boolean, isBicycle: Boolean, zoom: Double, setting: Double): Double

    /** The angle shown after the seconds on its way to the target (wearable::StepTilt). */
    @JvmStatic
    external fun nativeStepTilt(shownDegrees: Double, targetDegrees: Double, seconds: Double): Double

    /** The 3 x 3 matrix of the tilt and its inverse, row by row (wearable::Tilt). */
    @JvmStatic
    external fun nativeTiltMatrices(degrees: Double, screenHeightPx: Int): DoubleArray

    /** The zoom while an outing goes, by its speed, negative when not known (wearable::screen::GetGuidedZoom). */
    @JvmStatic
    external fun nativeGuidedZoom(isBicycle: Boolean, speedMps: Double): Double

    /** The zoom the auto zoom sets with a position; `zoom` itself for none (wearable::screen::GetAutoZoom). */
    @JvmStatic
    external fun nativeAutoZoom(zoom: Double, isBicycle: Boolean, speedMps: Double, secondsSinceZoom: Double): Double

    /** The sizes of the core's enums the lists number, for [app.organicmaps.wear.ui.ScreenLists] to check its own. */
    @JvmStatic
    external fun nativeListSizes(): IntArray

    /** The colors of every view, one after another (wearable::GetColors), for [app.organicmaps.wear.map.Palette]. */
    @JvmStatic
    external fun nativeLooks(): IntArray

    /**
     * The map's icon of a kind of place ahead for the lists (wearable::GetListIcon): its group and the rect of its
     * glyph in [nativeListGlyphsPng]; empty for the user's marks, the stops and the finish.
     */
    @JvmStatic
    external fun nativeAheadIcon(kind: Int): IntArray

    /** The same for a category of the search, by its key. */
    @JvmStatic
    external fun nativeCategoryIcon(key: String): IntArray

    /** Of a group in a view (wearable::GetIconColors): the circle, its rim, the glyph, and the glyph alone on black. */
    @JvmStatic
    external fun nativeIconColors(view: Int, group: Int): IntArray

    /** Share of the circle's size, as the width of its rim. */
    @JvmStatic
    external fun nativeIconGlyphSize(): Double

    @JvmStatic
    external fun nativeIconRimWidth(view: Int): Double

    /** The white glyphs of the lists' icons. */
    @JvmStatic
    external fun nativeListGlyphsPng(): ByteArray

    /** Meters on the ground in a pixel of the flat map at the latitude (wearable::GetMetersPerPixel). */
    @JvmStatic
    external fun nativeMetersPerPx(lat: Double, zoom: Double, tileSizePx: Int): Double

    /**
     * The ring of scale while the user zooms, in the room of this side (wearable::GetScaleRing): the distance to it in
     * the units set, "340 m". [radiusPx], one number, gets its radius on the flat map.
     */
    @JvmStatic
    external fun nativeScaleRing(metersPerPx: Double, sidePx: Double, radiusPx: DoubleArray): String

    /**
     * How much of the ring of scale is seen (wearable::ScaleRingFader): whole for 1.5 s after the last zoom by hand,
     * then it fades in 0.4 s; never freed.
     */
    @JvmStatic
    external fun nativeRingFaderCreate(): Long

    /** The zoom is changed by hand, now. */
    @JvmStatic
    external fun nativeRingFaderAim(fader: Long)

    /** The seconds since the last step or aim; infinite: gone at once. */
    @JvmStatic
    external fun nativeRingFaderStep(fader: Long, seconds: Double)

    /** The ring is gone: no more steps are needed. */
    @JvmStatic
    external fun nativeRingFaderIsSettled(fader: Long): Boolean

    /** From 0, no ring, to 1. */
    @JvmStatic
    external fun nativeRingFaderGet(fader: Long): Double

    /**
     * The ring of scale on the screen, x and y in pixels: of the middle of its text of this size, then of the points of
     * its line, which the text interrupts (wearable::GetScaleRingShape). The map is leaned around the anchor; the
     * controls and the screen as in [nativeFreeArea].
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeScaleRingShape(
        centerX: Double,
        centerY: Double,
        radiusPx: Double,
        tiltDegrees: Double,
        anchorX: Double,
        anchorY: Double,
        textWidth: Float,
        textHeight: Float,
        controls: FloatArray,
        screen: FloatArray,
    ): FloatArray

    /**
     * Where the ring of scale is and the side of the room around it, for [nativeScaleRing]: x, y, side in pixels
     * (wearable::GetScaleRingRoom). [panelWidth] is the share of the width a panel at the left takes; [followed] the
     * place of the followed position, null once the map is moved: the middle of what is seen of the map then.
     */
    @JvmStatic
    external fun nativeScaleRingRoom(
        widthPx: Int,
        heightPx: Int,
        isRound: Boolean,
        panelWidth: Double,
        followed: FloatArray?,
    ): DoubleArray
}
