package app.organicmaps.wear.core

/**
 * A workout's state from its journaled inputs (wearable::WorkoutSession): its time moving and paused, its way, laps,
 * samples and live values; a journal left by a killed app is recovered by replaying it. Times are seconds of
 * SystemClock.elapsedRealtime, wall times milliseconds since 1970; unknown values are NaN both ways.
 */
@Suppress("TooManyFunctions")
internal object SessionNative {
    // wearable::WorkoutSession::State.
    const val RUNNING = 0
    const val AUTO_PAUSED = 1
    const val MANUALLY_PAUSED = 2
    const val ENDED = 3

    // wearable::WorkoutSession::Event::Type.
    const val EVENT_PAUSED = 0
    const val EVENT_RESUMED = 1
    const val EVENT_LAP = 2
    const val EVENT_BACK_AT_START = 3

    /** A pause the GPS's silence began, taken back: no stop after all; going on with no tap. */
    const val EVENT_WITHDRAWN = 4

    /** The layout of [nativeSnapshot]. */
    object Snapshot {
        const val STATE = 0
        const val MOVING_SECONDS = 1
        const val TOTAL_SECONDS = 2
        const val METERS = 3
        const val CURRENT_SPEED = 4
        const val AVERAGE_SPEED = 5
        const val ALTITUDE = 6
        const val ASCENT = 7
        const val DESCENT = 8
        const val HEART_RATE = 9
        const val LAP_COUNT = 10

        /** 1 when no position came for a while (wearable::PositionQuality::IsLost), 0 otherwise. */
        const val POSITION_LOST = 11

        /** 1 when the user moves by the workout's own stop (wearable::PositionQuality::IsMoving), 0 otherwise. */
        const val IS_MOVING = 12

        /** What the screens show of the moving time: back only for a vehicle (Snapshot::m_shownMovingSeconds). */
        const val SHOWN_MOVING_SECONDS = 13
    }

    /**
     * The layout of [nativeSummary]: these, then the number of pauses and their (from, to) wall times, then the number
     * of laps by hand and their (meters, seconds).
     */
    object Summary {
        const val WALL_START = 0
        const val WALL_END = 1
        const val MOVING_SECONDS = 2
        const val TOTAL_SECONDS = 3
        const val METERS = 4
        const val ASCENT = 5
        const val DESCENT = 6
        const val AVERAGE_HEART_RATE = 7
        const val MAX_HEART_RATE = 8
        const val PAUSE_COUNT = 9
    }

    /** The layout of [nativeCountdownStep] (wearable::start_countdown::Step). */
    object Countdown {
        /** To show, 0: the outing begins. */
        const val NUMBER = 0

        /** wearable::start_countdown::Tap: [TAP_LIGHT], [TAP_STRONG] or none. */
        const val TAP = 1
        const val NEXT_SECONDS = 2
        const val RING_SHARE = 3

        const val TAP_LIGHT = 1
        const val TAP_STRONG = 2
    }

    const val EVENT_SIZE = 6
    const val SAMPLE_SIZE = 5
    const val TRACK_SIZE = 5
    const val MARK_SIZE = 4
    const val BACK_CHOICE_SIZE = 2

    // wearable::BackMode: along the walked track backwards, or by the router as to any place.
    const val BACK_BY_TRACK = 0
    const val BACK_SHORTEST = 1

    // wearable::BackSetting, the user's: one of the modes, or both offered each time.
    const val BACK_SETTING_TRACK = 0
    const val BACK_SETTING_SHORTEST = 1
    const val BACK_SETTING_ASK = 2

    /** The layout of [nativeWayBack]: these, then the breaks' indices, then the line's latitude and longitude pairs. */
    object WayBack {
        const val TARGET_LAT = 0
        const val TARGET_LON = 1
        const val BREAK_COUNT = 2
        const val BREAKS = 3
    }

    init {
        System.loadLibrary("organicmaps_wear")
    }

    /**
     * The kind of a workout by its way of travel (wearable::workout_session::GetKind): by bicycle a ride, on foot a
     * walk; never the map's style. wearable::WorkoutKind's number.
     */
    @JvmStatic
    external fun nativeKindFor(type: Int): Int

    /**
     * What a hardware button starts (wearable::workout_session::GetStartKind): the kind last chosen in the recording
     * menu, its number or -1 for none; a walk before any.
     */
    @JvmStatic
    external fun nativeStartKind(lastChosen: Int): Int

    /** Whether a start waits for 3, 2, 1 (wearable::start_countdown::IsNeeded). */
    @JvmStatic
    external fun nativeIsCountdownNeeded(isOn: Boolean, isByUser: Boolean, isOutingRunning: Boolean): Boolean

    /**
     * The countdown these seconds after its beginning, infinity for a start at once ([Countdown] for the layout);
     * [shown] is the number shown before, 0 for none.
     */
    @JvmStatic
    external fun nativeCountdownStep(seconds: Double, shown: Int): DoubleArray

    /** The kind is wearable::WorkoutKind's number, the type the RouteType's; autoPause the user's setting. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeCreate(
        kind: Int,
        type: Int,
        autoPause: Boolean,
        isFree: Boolean,
        lapMeters: Double,
        distanceFilterMeters: Double,
        routeId: String,
        path: String,
        mono: Double,
        wallMs: Long,
    ): Long

    /** 0 without a usable journal. */
    @JvmStatic
    external fun nativeRecover(path: String, mono: Double, wallMs: Long): Long

    @JvmStatic
    external fun nativeDestroy(session: Long)

    /** The kind journaled at the start, as wearable::WorkoutKind's number (the retired hike's read as a walk). */
    @JvmStatic
    external fun nativeKind(session: Long): Int

    @JvmStatic
    external fun nativeRouteId(session: Long): String

    /**
     * A navigation on the approach to its route's start, not counted: its journal of the header alone, so that a kill
     * there keeps the outing (WorkoutSession::JournalWaiting). The workout itself begins at the route's start.
     */
    @JvmStatic
    external fun nativeJournalWaiting(kind: Int, type: Int, routeId: String, path: String, wallMs: Long): Boolean

    /** Recovered from the journal of a navigation still on the approach to its route's start. */
    @JvmStatic
    external fun nativeWaitsForRoute(session: Long): Boolean

    /** Started without a route, as journaled at the start: a free recording, not a navigation. */
    @JvmStatic
    external fun nativeIsFree(session: Long): Boolean

    /**
     * Not a recording, nor one since the arrival at a mark (wearable::WorkoutSession::IsNavigation): a recovered one's
     * question, and whether its route is missed.
     */
    @JvmStatic
    external fun nativeIsNavigation(session: Long): Boolean

    /** Some way counted: a workout without one begins anew once the start's access questions are answered. */
    @JvmStatic
    external fun nativeHasCountedWay(session: Long): Boolean

    /** The laps' length journaled at the start, 0 for no laps. */
    @JvmStatic
    external fun nativeLapMeters(session: Long): Double

    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeFix(
        session: Long,
        mono: Double,
        lat: Double,
        lon: Double,
        altitude: Double,
        accuracy: Double,
        verticalAccuracy: Double,
        speed: Double,
        speedAccuracy: Double,
        course: Double,
        demAltitude: Double,
        isEarlier: Boolean,
    )

    @JvmStatic
    external fun nativeHeartRate(session: Long, mono: Double, bpm: Double)

    /** The barometer's air pressure, Pa: the height and the climb (wearable::Barometer). */
    @JvmStatic
    external fun nativePressure(session: Long, mono: Double, pascals: Double)

    /**
     * The barometer measures: the terrain's height under each position is read for it and told by [nativeTerrain] (the
     * offset of the barometer's height; wearable::WorkoutSession::WantsTerrain).
     */
    @JvmStatic
    external fun nativeWantsTerrain(session: Long, mono: Double): Boolean

    /** The terrain's height under the position at these coordinates, read for it: taken for the last position. */
    @JvmStatic
    external fun nativeTerrain(session: Long, mono: Double, lat: Double, lon: Double, meters: Double)

    /** Meters along the followed route's line, 0 for a new line: a recovered navigation goes on from there. */
    @JvmStatic
    external fun nativeProgress(session: Long, mono: Double, meters: Double)

    /**
     * The guidance reached its route's end: whether the outing ends there; back at a mark it goes on, without the
     * route (wearable::WorkoutSession::OnArrival). [backMark]: the mark's number on a way back, 0 the start, negative
     * for any other route.
     */
    @JvmStatic
    external fun nativeEndsAtArrival(session: Long, mono: Double, backMark: Int): Boolean

    /** The progress journaled last; NaN for none. */
    @JvmStatic
    external fun nativePassedMeters(session: Long): Double

    /** How a recovered navigation goes on (wearable::GetResumeCourse), see FollowedRoute.resumeCourse. */
    @JvmStatic
    @Suppress("LongParameterList") // The JNI signature of wearable::GetResumeCourse, which the bridge tests call as is.
    external fun nativeResumeCourse(
        latLons: FloatArray,
        byRoads: Boolean,
        waitsForRoute: Boolean,
        passedMeters: Double,
        userLat: Double,
        userLon: Double,
    ): FloatArray

    /**
     * The significant motion sensor: still, or moving (a GPS silent while moving is lost, while still a stop), as
     * [motionCode].
     */
    @JvmStatic
    external fun nativeMotion(session: Long, mono: Double, motion: Int)

    /** The GPS's distance filter, and whether it rests (coarse positions, none passed on, the user standing). */
    @JvmStatic
    external fun nativePowerPlan(session: Long, mono: Double, meters: Double, resting: Boolean)

    /** By the user, journaled: the auto-pause never resumes it, only the user's resume; a recovery keeps it. */
    @JvmStatic
    external fun nativeSetPaused(session: Long, mono: Double, paused: Boolean)

    /** Paused by the user's [nativeSetPaused], not by itself (the auto-pause, a relaunch's gap). */
    @JvmStatic
    external fun nativeIsPausedByUser(session: Long): Boolean

    /**
     * Auto-paused by the GPS's silence while the motion says moving, not settled: it may be withdrawn. The exercise of
     * Health Services is not paused meanwhile; Health Connect takes the summary's pauses, as the core dates them.
     */
    @JvmStatic
    external fun nativeIsPauseProvisional(session: Long): Boolean

    /** The number, the meters and the moving seconds of the lap. */
    @JvmStatic
    external fun nativeMarkLap(session: Long, mono: Double): DoubleArray

    /**
     * A mark at the position shown (wearable::WorkoutSession::DropMark), also while paused: its [MARK_SIZE] values,
     * then 1 when it is new, 0 when the last one is at the same spot, then 1 when it waits: dropped while the position
     * is lost, or with no position known yet, NaN, it is placed at the next one, and only then among [nativeMarks];
     * empty once the workout ended.
     */
    @JvmStatic
    external fun nativeDropMark(session: Long, mono: Double, lat: Double, lon: Double): DoubleArray

    /**
     * The number of the mark still to be told (wearable::WorkoutSession::GetMarkToTell) and of the one that waits for a
     * position, 0 for none.
     */
    @JvmStatic
    external fun nativeMarksToTell(session: Long): DoubleArray

    /**
     * What the screen tells now, a PanelNotice: the seconds after which to say it again, when the mark it tells is told
     * (wearable::WorkoutSession::OnMarkTold); NaN when it tells none.
     */
    @JvmStatic
    external fun nativeOnNotice(session: Long, mono: Double, notice: Int): Double

    /** The outing's marks, [MARK_SIZE] values each: the number from 1, latitude, longitude, the wall time. */
    @JvmStatic
    external fun nativeMarks(session: Long): DoubleArray

    /**
     * What Back offers now by the user's setting (wearable::GetBackChoices): none for no Back at all, one done at once,
     * more the rows of one question. [BACK_CHOICE_SIZE] values each: the mark's number or 0 for the start, the mode.
     */
    @JvmStatic
    external fun nativeBackChoices(session: Long, setting: Int): DoubleArray

    /**
     * The way back to a mark or, 0, to the start (wearable::GetWayBack), see [WayBack]: the line for
     * RouterNative.nativeFollowWayBack; no line by the shortest way, the router then goes to the target; empty for
     * none.
     */
    @JvmStatic
    external fun nativeWayBack(session: Long, mark: Int, mode: Int): FloatArray

    /**
     * The rest of a way back followed when the app was killed (wearable::GetResumeWayBack), of the route's line and its
     * [RouterNative.nativeBreaks], from the progress journaled: the layout of [nativeWayBack].
     */
    @JvmStatic
    external fun nativeResumeWayBack(
        latLons: FloatArray,
        breaks: DoubleArray,
        passedMeters: Double,
        userLat: Double,
        userLon: Double,
    ): FloatArray

    @JvmStatic
    external fun nativeEnd(session: Long, mono: Double, wallMs: Long)

    @JvmStatic
    external fun nativeTick(session: Long, mono: Double, wallMs: Long)

    /** Seconds until the next tick (wearable::WorkoutSession::GetTickDelay): the auto-pause ticker of both watches. */
    @JvmStatic
    external fun nativeTickDelay(session: Long, mono: Double): Double

    @JvmStatic
    external fun nativeSnapshot(session: Long, mono: Double): DoubleArray

    /** The layout of [nativeOuting] (wearable::RestRatio::Outing). */
    object Outing {
        /** The outing's start, wall milliseconds: the same outing after a recovery. */
        const val ID = 0
        const val MOVING_SECONDS = 1

        /** Its pauses, each up to a cap; a provisional one not yet. */
        const val REST_SECONDS = 2

        /** The way done along the route before a kill, meters: the guidance's completion goes on from it. */
        const val DONE_METERS = 3
    }

    /** The outing so far for the arrival's rests (wearable::RestRatio::GetOuting); see [Outing]. */
    @JvmStatic
    external fun nativeOuting(session: Long, mono: Double): DoubleArray

    /** [EVENT_SIZE] values each: the type, the seconds, 1 by the user, the lap's number, meters and seconds. */
    @JvmStatic
    external fun nativeTakeEvents(session: Long): DoubleArray

    @JvmStatic
    external fun nativeSampleCount(session: Long): Int

    /** [SAMPLE_SIZE] values each: the moving seconds, the meters, the height, the heart rate and the wall time. */
    @JvmStatic
    external fun nativeSamples(session: Long): DoubleArray

    @JvmStatic
    external fun nativeTrackCount(session: Long): Int

    /**
     * From the position `from` on, [TRACK_SIZE] values each: latitude, longitude, height, the wall time and 1 where the
     * way from the point before is not counted (the track breaks there: a jump, a vehicle, a pause by hand).
     */
    @JvmStatic
    external fun nativeTrack(session: Long, from: Int): DoubleArray

    @JvmStatic
    external fun nativeSummary(session: Long): DoubleArray
}

/** The motion for the core: 1 still, 0 moving, -1 not known (no sensor, or its updates stopped). */
internal fun motionCode(isStill: Boolean?): Int = when (isStill) {
    null -> -1
    true -> 1
    false -> 0
}
