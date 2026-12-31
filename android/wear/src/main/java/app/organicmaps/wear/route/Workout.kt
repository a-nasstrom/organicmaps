package app.organicmaps.wear.route

import android.annotation.SuppressLint
import android.location.Location
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.R
import app.organicmaps.wear.core.SessionNative
import app.organicmaps.wear.core.motionCode
import app.organicmaps.wear.map.WorkoutMark
import app.organicmaps.wear.protocol.WearActivity
import app.organicmaps.wear.protocol.WearWorkout
import java.io.File
import kotlin.math.roundToInt

/**
 * The kinds of workout, a walk or a ride (wearable::WorkoutKind, by its numbers: 1 was the hike, retired): the metric
 * pages and the Health kind follow the one chosen.
 */
internal enum class WorkoutKind(val code: Int, val icon: Int, val title: Int) {
    WALK(0, R.drawable.ic_route_pedestrian, R.string.watch_workout_walk),
    RIDE(2, R.drawable.ic_route_bicycle, R.string.routing_options_cycling),
    ;

    /** Its way of travel. */
    val type: RouteType get() = if (this == RIDE) RouteType.BICYCLE else RouteType.PEDESTRIAN

    companion object {
        /** By the core's number; the retired hike's comes as a walk from the core already. */
        fun of(code: Int) = entries.first { it.code == code }

        /** As the core chooses it (wearable::workout_session::GetKind): by the way of travel alone. */
        fun of(type: RouteType) = of(SessionNative.nativeKindFor(type.code))
    }
}

/**
 * The workout of a navigation or of a walk or a ride without a route, as the activity of Navigator.swift. Its state is
 * the core's WorkoutSession, which journals every input to [journal]: a journal left by a killed app is the workout to
 * recover. It goes on through routes taken on it until it is stopped or the finish is reached. Main thread.
 */
@Suppress("TooManyFunctions")
internal class Workout(
    private val sensors: WorkoutSensors,
    private val taps: TurnTaps,
    val history: WorkoutHistory,
    private val journal: File,
    private val inputs: Inputs,
) {
    /** What the workout reads as it goes. */
    class Inputs(
        /** The settings as the workout begins; null for no laps. */
        val autoPauses: () -> Boolean,
        val lapMeters: () -> Double?,
        /** The GPS's distance filter of the power plan now. */
        val distanceFilter: () -> Double,
        /** The precise GPS rests (the user stands still): no position comes, and none is missed. */
        val isGpsResting: () -> Boolean,
    )

    /** What the positions tell so far; changed with them. */
    data class Values(
        val meters: Double = 0.0,
        /** Meters per second now, smoothed. */
        val speed: Double? = null,
        /** Over the moving time, as the summary (Snapshot::m_averageSpeed); none in the first seconds. */
        val averageSpeed: Double? = null,
        val altitude: Double? = null,
        val ascent: Double? = null,
    )

    /** A workout a killed app left, recovered paused: the user resumes it, saves it or deletes it. */
    data class Recovered(
        val type: RouteType,
        val isFree: Boolean,
        val name: String,
        val isEnded: Boolean,
        /** Killed on the approach to its route's start: Continue leads on to it. */
        val waitsForRoute: Boolean = false,
        /**
         * A navigation, not a recording (nor one since a mark reached), as the journal tells: for the question's
         * wording (C0-3), as on watchOS.
         */
        val isNavigation: Boolean = !isFree,
    )

    val way = WayDone()
    val events = WorkoutEvents({ session }, taps::told)

    // The core's wearable::WorkoutSession; 0 without one.
    private var session = 0L
    private val main = Handler(Looper.getMainLooper())
    private val tick = Runnable { tick() }
    private var sampleCount = -1
    private var isGuided = false
    private var name = ""
    private var pauses: List<Pair<Long, Long>> = emptyList()

    var isRunning by mutableStateOf(false)
        private set

    var type = RouteType.PEDESTRIAN
        private set

    /**
     * Chosen at the start, kept by the journal: its pages, Health kind and auto-pause. Without a workout a walk, as
     * on watchOS (`Navigator.workoutKind`).
     */
    var kind by mutableStateOf(WorkoutKind.WALK)
        private set

    /** Started without a route. */
    var isFree = false
        private set

    /** On the way to the route's start: the workout begins there. Watched by the screens: Pause comes then. */
    var waitsForRoute by mutableStateOf(false)
        private set

    /** The user stands: the time does too. */
    var isPaused by mutableStateOf(false)
        private set

    /**
     * Why the workout stands, for the screens: the user's pause or its own (the auto-pause, a recovered workout before
     * its question is answered); null while it goes on.
     */
    var pause by mutableStateOf<WorkoutPause?>(null)
        private set

    /**
     * Auto-paused by the GPS's silence while the motion says moving, not settled (wearable::WorkoutSession::
     * IsPauseProvisional): the first seconds of a lost signal, told as such, not as a pause (S7).
     */
    var isPauseProvisional by mutableStateOf(false)
        private set

    /** No position came for a while: the distances are not current, a stop may be the GPS's (V-17). */
    var isPositionLost by mutableStateOf(false)
        private set

    /**
     * The position's mark by the session's own stop and lost GPS, null without a session: the map shows it while a
     * workout runs, so that the arrow and the dimmed dot never differ from "Waiting for GPS" (review 2 R3-9).
     */
    var onMark: ((WorkoutMark?) -> Unit)? = null
    private var mark: WorkoutMark? = null

    /** The outing's marks, latitude and longitude pairs in their order, a recovered one's too; none once it is over. */
    var onMarks: ((FloatArray) -> Unit)? = null
    private var markCount = 0
    private var onMarkPlaced: ((lat: Double, lon: Double) -> Unit)? = null

    /** After each input and tick, at least each half minute. */
    var onUpdated: (() -> Unit)? = null

    /** Without a route and at its start again: its end is offered. */
    var isBackAtStart by mutableStateOf(false)

    var values by mutableStateOf(Values())
        private set

    val readings: WorkoutSensors.Readings get() = sensors.readings

    var samples by mutableStateOf<List<Sample>>(emptyList())
        private set

    /** The moving time shown: back only when a vehicle is told, with its way (Snapshot::m_shownMovingSeconds). */
    val seconds: Double
        get() = if (session ==
            0L
        ) {
            0.0
        } else {
            SessionNative.nativeSnapshot(session, now())[SessionNative.Snapshot.SHOWN_MOVING_SECONDS]
        }

    /** The outing so far for the arrival's rests ([SessionNative.Outing]); null without a session. */
    fun outing(): DoubleArray? = session.takeIf { it != 0L }?.let { SessionNative.nativeOuting(it, now()) }

    init {
        sensors.onHeartRate = { bpm -> if (session != 0L) SessionNative.nativeHeartRate(session, now(), bpm) }
        sensors.onPressure = { pascals -> if (session != 0L) SessionNative.nativePressure(session, now(), pascals) }
    }

    fun begin(type: RouteType, isFree: Boolean, waitsForRoute: Boolean, at: Location?, name: String) {
        this.type = type
        kind = WorkoutKind.of(type)
        this.isFree = isFree
        this.waitsForRoute = waitsForRoute
        this.name = name
        isRunning = true
        restart(at)
    }

    /**
     * The start's last access question is answered (run report W7): a workout that counted no way yet begins now, not
     * while the questions were up.
     */
    fun accessAnswered() {
        val handle = session.takeIf { isRunning && !waitsForRoute } ?: 0L
        if (handle != 0L && !SessionNative.nativeHasCountedWay(handle)) restart(null)
    }

    /** The approach is done: what was before the route's start does not count. */
    fun didReachRouteStart(at: Location?) {
        if (!waitsForRoute) return
        waitsForRoute = false
        restart(at)
    }

    /** The access to the sensors was given on the way. */
    fun startSensors() {
        if (isRunning && !waitsForRoute) sensors.start(type, endsOther = isFree)
    }

    /** The workout is over, saved or not: its journal goes, or once the summary is saved when it [keepsJournal]. */
    fun end(keepsJournal: Boolean = false) {
        isRunning = false
        kind = WorkoutKind.WALK
        waitsForRoute = false
        isPaused = false
        isPositionLost = false
        isBackAtStart = false
        closeSession(keepsJournal)
        events.end()
        sensors.stop()
    }

    /** Reads the terrain's height under a position, answering on the main thread (MapRenderer.elevation). */
    var readTerrain: ((lat: Double, lon: Double, onResult: (Double?) -> Unit) -> Unit)? = null

    /**
     * A position, with the route's height there for a GPS that does not know its own well; while the barometer
     * measures, the terrain's under it is read for it too (the barometer's offset).
     */
    fun add(location: Location, isGuided: Boolean, routeAltitude: () -> Double?) = filled(location) {
        this.isGuided = isGuided
        addNow(it, isEarlier = false, routeAltitude())
        if (SessionNative.nativeWantsTerrain(session, now())) askTerrain(session, it.latitude, it.longitude)
        update()
    }

    /**
     * The positions of a batch before its newest, which [add] takes next: for the way only. The route's height is the
     * newest's, not theirs, and the screen is updated once, with it.
     */
    fun addEarlier(locations: List<Location>) = locations.forEach { location ->
        filled(location) { addNow(it, isEarlier = true, routeAltitude = null) }
    }

    private fun filled(location: Location, then: (Location) -> Unit) {
        if (!isRunning || session == 0L) return
        // A position still queued when its workout ends does not reach the next one (review 8, follow-up 2).
        val handle = session
        val add = { copy: Location -> if (isRunning && session == handle) then(copy) }
        seaLevel?.fill(location, add) ?: add(location)
    }

    /** Fills the positions' height above the sea before they reach the workout (null: as they come, in tests). */
    var seaLevel: SeaLevel? = null

    private fun addNow(location: Location, isEarlier: Boolean, routeAltitude: Double?) {
        val handle = session
        SessionNative.nativePowerPlan(handle, now(), inputs.distanceFilter(), inputs.isGpsResting())
        val (height, verticalAccuracy) = gpsHeight(location)
        SessionNative.nativeFix(
            handle,
            location.elapsedRealtimeNanos / NANOS_PER_S,
            location.latitude,
            location.longitude,
            height,
            if (location.hasAccuracy()) location.accuracy.toDouble() else Double.NaN,
            verticalAccuracy,
            if (location.hasSpeed()) location.speed.toDouble() else Double.NaN,
            if (location.hasSpeedAccuracy()) location.speedAccuracyMetersPerSecond.toDouble() else Double.NaN,
            if (location.hasBearing()) location.bearing.toDouble() else Double.NaN,
            routeAltitude ?: Double.NaN,
            isEarlier,
        )
    }

    // The core takes it only while the position is the last one.
    private fun askTerrain(handle: Long, lat: Double, lon: Double) {
        readTerrain?.invoke(lat, lon) { meters ->
            if (meters != null && session == handle) SessionNative.nativeTerrain(handle, now(), lat, lon, meters)
        }
    }

    /** How far along the followed route's line, 0 for a new line: journaled for a recovered navigation. */
    fun progress(meters: Double) {
        val handle = session
        if (!isRunning || handle == 0L) return
        SessionNative.nativeProgress(handle, now(), meters)
    }

    /**
     * The guidance reached its route's end: whether the workout ends there, the core's rule. Back at a mark
     * ([backMark], [BackChoice.mark]) it goes on, called [outingName] unless empty.
     */
    fun endsAtArrival(backMark: Int?, outingName: String): Boolean {
        if (outingSession == 0L || SessionNative.nativeEndsAtArrival(session, now(), backMark ?: -1)) return true
        if (outingName.isNotEmpty()) name = outingName
        return false
    }

    /** The progress journaled last along the followed line; null for none. */
    val passedMeters: Double?
        get() = session.takeIf { it != 0L }?.let { SessionNative.nativePassedMeters(it) }?.takeIf { !it.isNaN() }

    // The motion sensor's last word, for a session begun after it.
    private var isStill: Boolean? = null

    /** The motion sensor: still or moving, for a silent GPS to be a stop or lost; null once it stops. */
    fun motion(isStill: Boolean?) {
        this.isStill = isStill
        val handle = session
        if (!isRunning || handle == 0L) return
        SessionNative.nativeMotion(handle, now(), motionCode(isStill))
        update()
    }

    /** The power plan changed: on a rest no position comes to tell it. */
    fun planChanged() {
        val handle = session
        if (!isRunning || handle == 0L) return
        SessionNative.nativePowerPlan(handle, now(), inputs.distanceFilter(), inputs.isGpsResting())
        update()
    }

    /** The outing under way for the core's lists; 0 on the approach to a route's start, where none counts yet. */
    val outingSession: Long get() = if (waitsForRoute) 0L else session

    /**
     * Marks the place on the outing, with a tap and a notice; whether it is a new one, not the last one's spot again.
     * Null while no outing counts. A new one is told to [onPlaced] with its position: now, or, dropped while the GPS is
     * lost, at the next one.
     */
    fun dropMark(lat: Double, lon: Double, onPlaced: (lat: Double, lon: Double) -> Unit): Boolean? {
        if (outingSession == 0L) return null
        val mark = SessionNative.nativeDropMark(session, now(), lat, lon)
        if (mark.isEmpty()) return null
        val isNew = mark[SessionNative.MARK_SIZE] != 0.0
        events.tellMark()
        if (isNew) onMarkPlaced = onPlaced
        update()
        return isNew
    }

    /** What Back offers now by the setting: nothing, one way, done at once, or the rows of one question. */
    fun backChoices(setting: BackSetting): List<BackChoice> {
        if (outingSession == 0L) return emptyList()
        return BackChoice.readAll(SessionNative.nativeBackChoices(session, setting.ordinal))
    }

    fun wayBack(choice: BackChoice): WayBack? {
        if (outingSession == 0L) return null
        val mode = if (choice.isByTrack) SessionNative.BACK_BY_TRACK else SessionNative.BACK_SHORTEST
        return WayBack.read(SessionNative.nativeWayBack(session, choice.mark, mode))
    }

    fun markLap() {
        if (session == 0L) return
        SessionNative.nativeMarkLap(session, now())
        update()
    }

    /**
     * What was done, at the end; null when nothing was. Without heights of its own, the route's ascent. The session
     * ends here: a kill after it saves the workout at the next launch.
     */
    fun summary(isReached: Boolean, name: String, routeMeters: Double?, routeAscent: Double?): WorkoutSummary? {
        val handle = session
        if (!isRunning || waitsForRoute || handle == 0L) return null
        SessionNative.nativeEnd(handle, now(), System.currentTimeMillis())
        update()
        val values = SessionNative.nativeSummary(handle)
        // What was walked, as its splits add up to, not the route's length (watchos F10); nothing to save without a way
        // nor a route.
        val meters = values[SessionNative.Summary.METERS]
        if (meters <= 0 && routeMeters == null) return null
        var at = SessionNative.Summary.PAUSE_COUNT
        pauses = List(values[at++].toInt()) { values[at++].toLong() to values[at++].toLong() }
        val laps = List(values[at++].toInt()) { Lap(values[at++], values[at++]) }
        val rates = samples.mapNotNull { it.heartRate }
        return WorkoutSummary(
            isReached = isReached,
            isFree = isFree,
            name = name.ifEmpty { this.name },
            type = type,
            startMillis = values[SessionNative.Summary.WALL_START].toLong(),
            endMillis = values[SessionNative.Summary.WALL_END].toLong(),
            seconds = values[SessionNative.Summary.MOVING_SECONDS],
            meters = meters,
            ascent = values[SessionNative.Summary.ASCENT].known ?: routeAscent,
            descent = values[SessionNative.Summary.DESCENT].known,
            readings =
                readings.copy(
                    averageHeartRate =
                        readings.averageHeartRate ?: values[SessionNative.Summary.AVERAGE_HEART_RATE].known
                            ?: rates.takeIf { it.isNotEmpty() }?.average(),
                    maxHeartRate =
                        readings.maxHeartRate ?: values[SessionNative.Summary.MAX_HEART_RATE].known
                            ?: rates.maxOrNull(),
                ),
            samples = samples,
            track = WorkoutSummary.Track(way.latLons(), way.stretchStarts()),
            laps = laps,
        )
    }

    /** The ended workout for the phone's health data. */
    fun forHealth(summary: WorkoutSummary): WearWorkout {
        val activity =
            when (kind) {
                WorkoutKind.WALK -> WearActivity.WALKING
                WorkoutKind.RIDE -> WearActivity.BIKING
            }
        return WearWorkout(
            startMillis = summary.startMillis,
            endMillis = summary.endMillis,
            activity = activity,
            title = summary.name,
            meters = summary.meters,
            ascent = summary.ascent,
            kcal = summary.readings.kcal,
            steps = summary.readings.steps,
            route = way.positions(),
            heartRates =
                samples.mapNotNull { s -> s.heartRate?.let { WearWorkout.HeartRate(s.millis, it.roundToInt()) } },
            pauses = pauses,
        )
    }

    /** The workout a killed app left in its journal, paused since the kill; null for none. */
    fun recover(): Recovered? {
        if (session != 0L || !journal.exists()) return null
        val handle = SessionNative.nativeRecover(journal.path, now(), System.currentTimeMillis())
        if (handle == 0L) {
            Log.w(TAG, "The journal of a workout is not readable")
            journal.delete()
            return null
        }
        val route = RouteId.read(SessionNative.nativeRouteId(handle))
        if (SessionNative.nativeWaitsForRoute(handle)) {
            // Killed on the approach: still waiting for the route's start, nothing counted; its journal stays.
            kind = WorkoutKind.of(SessionNative.nativeKind(handle))
            SessionNative.nativeDestroy(handle)
            type = route.type
            isFree = false
            name = route.name
            waitsForRoute = true
            isRunning = true
            isPaused = false
            // As it begins at the start: Lap keeps its place among the cards.
            events.begin(countsLaps = inputs.lapMeters() != null)
            way.clear()
            return Recovered(type, isFree, name, isEnded = false, waitsForRoute = true)
        }
        session = handle
        type = route.type
        // As the journal's header tells, the core's.
        isFree = SessionNative.nativeIsFree(handle)
        kind = WorkoutKind.of(SessionNative.nativeKind(handle))
        name = route.name
        waitsForRoute = false
        isRunning = true
        events.begin(countsLaps = false)
        way.clear()
        val snapshot = SessionNative.nativeSnapshot(handle, now())
        // Told by the question, not by a tap.
        isPaused = snapshot[SessionNative.Snapshot.STATE].toInt() != SessionNative.RUNNING
        update()
        return Recovered(
            type,
            isFree,
            name,
            isEnded = snapshot[SessionNative.Snapshot.STATE].toInt() == SessionNative.ENDED,
            isNavigation = SessionNative.nativeIsNavigation(handle),
        )
    }

    /** The recovered workout goes on, with the exercise of Health Services the killed app had. */
    fun resume() {
        if (session == 0L) return
        // As the workout began, from its journal, not as set now (review 2).
        events.begin(countsLaps = SessionNative.nativeLapMeters(session) > 0)
        // A pause the user made before the kill stays (the core keeps it); the relaunch's own ends.
        val wasPausedByUser = SessionNative.nativeIsPausedByUser(session)
        if (!wasPausedByUser) SessionNative.nativeSetPaused(session, now(), false)
        sensors.start(type, endsOther = isFree, adopts = true)
        areSensorsPaused = false
        if (wasPausedByUser) setSensorsPaused(true)
        update()
    }

    /**
     * The user pauses or resumes the workout: the core's pause by hand, journaled, so that a recovery keeps it; the
     * exercise of Health Services with it. The auto-pause never resumes it, the user's resume ends it; the guidance
     * goes on meanwhile.
     */
    fun setPausedByUser(paused: Boolean) {
        if (session == 0L) return
        SessionNative.nativeSetPaused(session, now(), paused)
        update()
    }

    /** The app's session goes with its screen: the native session too, the journal kept for the next launch. */
    fun release() {
        main.removeCallbacks(tick)
        if (session != 0L) SessionNative.nativeDestroy(session)
        session = 0L
    }

    /** The exercise of Health Services a killed app left ends with the workout it measured. */
    fun sensorsLeftOver() = sensors.endLeftOver()

    private fun restart(at: Location?) {
        closeSession()
        isPaused = false
        isPositionLost = false
        isBackAtStart = false
        values = Values()
        samples = emptyList()
        val laps = inputs.lapMeters() ?: 0.0
        events.begin(countsLaps = laps > 0)
        if (waitsForRoute) {
            // On the approach, not counted: the journal of the header alone keeps the outing through a kill (C7).
            SessionNative.nativeJournalWaiting(
                kind.code,
                type.code,
                RouteId(type, isFree, name).write(),
                journal.path,
                System.currentTimeMillis(),
            )
            return
        }
        session =
            SessionNative.nativeCreate(
                kind = kind.code,
                type = type.code,
                autoPause = inputs.autoPauses(),
                isFree = isFree,
                lapMeters = laps,
                distanceFilterMeters = inputs.distanceFilter(),
                routeId = RouteId(type, isFree, name).write(),
                path = journal.path,
                mono = now(),
                wallMs = System.currentTimeMillis(),
            )
        startSensors()
        isStill?.let { SessionNative.nativeMotion(session, now(), motionCode(it)) }
        at?.let { location -> add(location, isGuided = true) { null } }
        update()
    }

    private fun setMark(value: WorkoutMark?) {
        if (value == mark) return
        mark = value
        onMark?.invoke(value)
    }

    private fun closeSession(keepsJournal: Boolean = false) {
        setMark(null)
        pause = null
        isPauseProvisional = false
        areSensorsPaused = false
        main.removeCallbacks(tick)
        if (session != 0L) SessionNative.nativeDestroy(session)
        session = 0L
        sampleCount = -1
        way.clear()
        onMarkPlaced = null
        showMarks(DoubleArray(0))
        // Saved or dropped: the workout is no longer one to recover (owner's choice 4: journals are not kept).
        if (!keepsJournal && journal.exists() && !journal.delete()) Log.w(TAG, "The journal of a workout stays")
    }

    /** The ended workout's summary is on the disk: its journal goes, unless a workout began since. */
    fun deleteJournal() {
        if (session != 0L || isRunning) return
        if (journal.exists() && !journal.delete()) Log.w(TAG, "The journal of a workout stays")
    }

    private fun tick() {
        if (session == 0L) return
        SessionNative.nativeTick(session, now(), System.currentTimeMillis())
        update()
    }

    // The session's events and values after an input or a tick; the next tick at the next check of a stop.
    private fun update() {
        val handle = session
        if (handle == 0L) return
        val isWithdrawn = tellEvents(handle)
        val snapshot = SessionNative.nativeSnapshot(handle, now())
        val state = snapshot[SessionNative.Snapshot.STATE].toInt()
        // A withdrawn pause: the exercise goes on, with no tap (no stop after all).
        if (state != SessionNative.ENDED) {
            changePaused(state != SessionNative.RUNNING, taps = !isWithdrawn)
            // The exercise of Health Services by the core's settled pauses: one by the GPS's silence while the motion
            // says moving may be withdrawn and is held back (Health Connect takes the summary's, dated by the core).
            setSensorsPaused(state != SessionNative.RUNNING && !SessionNative.nativeIsPauseProvisional(handle))
        }
        pause = WorkoutPause.of(state, SessionNative.nativeIsPausedByUser(handle))
        isPauseProvisional = pause != null && SessionNative.nativeIsPauseProvisional(handle)
        isPositionLost = snapshot[SessionNative.Snapshot.POSITION_LOST] != 0.0
        setMark(
            if (state == SessionNative.ENDED) {
                null
            } else {
                WorkoutMark(
                    isMoving = snapshot[SessionNative.Snapshot.IS_MOVING] != 0.0,
                    isLost = isPositionLost,
                    isBicycle = type == RouteType.BICYCLE,
                )
            },
        )
        values =
            Values(
                meters = snapshot[SessionNative.Snapshot.METERS],
                speed = snapshot[SessionNative.Snapshot.CURRENT_SPEED].known,
                averageSpeed = snapshot[SessionNative.Snapshot.AVERAGE_SPEED].known,
                altitude = snapshot[SessionNative.Snapshot.ALTITUDE].known,
                ascent = snapshot[SessionNative.Snapshot.ASCENT].known,
            )
        readSamplesAndWay(handle)
        showMarks(SessionNative.nativeMarks(handle))
        events.readMarks()
        schedule(handle)
        onUpdated?.invoke()
    }

    private fun showMarks(marks: DoubleArray) {
        val count = marks.size / SessionNative.MARK_SIZE
        if (count == markCount) return
        markCount = count
        val last = marks.size - SessionNative.MARK_SIZE
        // One at a time: the next is dropped only once the last one is placed.
        val placed = onMarkPlaced
        onMarkPlaced = null
        if (last >= 0) placed?.invoke(marks[last + 1], marks[last + 2])
        onMarks?.invoke(FloatArray(count * 2) { marks[it / 2 * SessionNative.MARK_SIZE + 1 + it % 2].toFloat() })
    }

    // The session's events since the last update: the laps and the way back at the start told; whether a pause was
    // withdrawn.
    private fun tellEvents(handle: Long): Boolean {
        val events = SessionNative.nativeTakeEvents(handle)
        var isWithdrawn = false
        for (i in events.indices step SessionNative.EVENT_SIZE) {
            when (events[i].toInt()) {
                SessionNative.EVENT_WITHDRAWN -> isWithdrawn = true

                SessionNative.EVENT_LAP ->
                    this.events.tell(
                        events[i + EVENT_LAP_NUMBER].toInt(),
                        Lap(events[i + EVENT_LAP_METERS], events[i + EVENT_LAP_SECONDS]),
                    )

                SessionNative.EVENT_BACK_AT_START ->
                    if (isFree && !isGuided) {
                        taps.told()
                        isBackAtStart = true
                    }
            }
        }
        return isWithdrawn
    }

    // The samples for the charts when there are new ones, and the way's new points.
    private fun readSamplesAndWay(handle: Long) {
        val count = SessionNative.nativeSampleCount(handle)
        if (count != sampleCount) {
            sampleCount = count
            val raw = SessionNative.nativeSamples(handle)
            samples =
                List(raw.size / SessionNative.SAMPLE_SIZE) { i ->
                    val at = i * SessionNative.SAMPLE_SIZE
                    Sample(raw[at], raw[at + 1], raw[at + 2].known, raw[at + 3].known, raw[at + 4].toLong())
                }
        }
        // A vehicle's stretch taken out of the way (run report W2): taken again whole.
        if (SessionNative.nativeTrackCount(handle) < way.size) way.clear()
        if (SessionNative.nativeTrackCount(handle) > way.size) {
            val track = SessionNative.nativeTrack(handle, way.size)
            for (at in track.indices step SessionNative.TRACK_SIZE) {
                way.add(track[at], track[at + 1], track[at + 2].known, track[at + 3].toLong(), track[at + 4] != 0.0)
            }
        }
    }

    // At the next change without a position (a stop by the GPS's silence, the speed gone, the position lost), and at
    // least each half minute to keep the journal on the disk.
    private fun schedule(handle: Long) {
        main.removeCallbacks(tick)
        if (!isRunning) return
        main.postDelayed(tick, (SessionNative.nativeTickDelay(handle, now()) * MS_PER_S).toLong())
    }

    private fun changePaused(paused: Boolean, taps: Boolean = true) {
        if (paused == isPaused) return
        isPaused = paused
        Log.i(TAG, if (paused) "Paused" else "Resumed")
        if (taps) this.taps.paused(paused)
    }

    // The exercise of Health Services paused by the app.
    private var areSensorsPaused = false

    private fun setSensorsPaused(paused: Boolean) {
        if (paused == areSensorsPaused) return
        areSensorsPaused = paused
        sensors.setPaused(paused)
    }

    /** Why a workout stands ([pause]). */
    enum class WorkoutPause {
        /** By the user ([setPausedByUser]): only the user's resume ends it. */
        BY_USER,

        /** By itself: the auto-pause while the user stands, or a recovered workout before its question is answered. */
        BY_ITSELF,
        ;

        companion object {
            /** From the core's state (SessionNative's RUNNING, ...) and whether the user paused it. */
            fun of(state: Int, isPausedByUser: Boolean): WorkoutPause? = when (state) {
                SessionNative.RUNNING, SessionNative.ENDED -> null
                else -> if (isPausedByUser) BY_USER else BY_ITSELF
            }
        }
    }

    /**
     * What the workout was, as the journal's header keeps it: to take it again on a recovery. Its third field, once
     * whether it was along a trail or a track, then a hike, keeps its place, written 0 and not read.
     */
    internal data class RouteId(val type: RouteType, val isFree: Boolean, val name: String) {
        fun write() = "${type.code};${if (isFree) 1 else 0};0;$name"

        companion object {
            fun read(text: String): RouteId {
                val parts = text.split(';', limit = 4)
                return RouteId(
                    type = RouteType.of(parts[0].toIntOrNull() ?: 0) ?: RouteType.PEDESTRIAN,
                    isFree = parts.getOrNull(1) == "1",
                    name = parts.getOrNull(3).orEmpty(),
                )
            }
        }
    }

    internal companion object {
        private const val TAG = "Workout"
        private const val NANOS_PER_S = 1e9
        private const val MS_PER_S = 1000.0
        private const val EVENT_LAP_NUMBER = 3
        private const val EVENT_LAP_METERS = 4
        private const val EVENT_LAP_SECONDS = 5

        // The monotonic clock that counts in sleep, as the positions' times.
        internal fun now() = SystemClock.elapsedRealtimeNanos() / NANOS_PER_S

        private val Double.known: Double? get() = takeUnless { it.isNaN() }

        /**
         * The GPS's height and its vertical accuracy, NaN when not known: above the sea when the platform tells it (API
         * 34), as watchOS's; else Location.altitude, above the WGS84 ellipsoid (some 47 m higher in central Europe).
         */
        @SuppressLint("NewApi") // Checked by `sdk`, the platform's: a parameter for the tests.
        fun gpsHeight(location: Location, sdk: Int = Build.VERSION.SDK_INT): Pair<Double, Double> =
            if (sdk >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE && location.hasMslAltitude()) {
                val accuracy = location.takeIf { it.hasMslAltitudeAccuracy() }?.mslAltitudeAccuracyMeters
                location.mslAltitudeMeters to (accuracy?.toDouble() ?: Double.NaN)
            } else {
                (if (location.hasAltitude()) location.altitude else Double.NaN) to
                    (if (location.hasVerticalAccuracy()) location.verticalAccuracyMeters.toDouble() else Double.NaN)
            }
    }
}
