package app.organicmaps.wear.route

import android.location.Location
import android.os.SystemClock
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.MetricsNative
import app.organicmaps.wear.protocol.WearActivity
import app.organicmaps.wear.protocol.WearWorkout
import kotlin.math.roundToInt

/** The kinds of workout the metric pages are set for (wearable::WorkoutKind, in its order). */
internal enum class WorkoutKind { WALK, HIKE, RIDE, DRIVE }

/**
 * The workout of a navigation or of a walk or a ride without a route, as the activity of Navigator.swift: its time,
 * its way by the positions and what the sensors measure. It goes on through routes taken on it until it is stopped or
 * the finish is reached. Main thread.
 */
internal class Workout(
    private val sensors: WorkoutSensors,
    private val taps: TurnTaps,
    val history: WorkoutHistory,
    /** The settings as the workout begins; null for no laps. */
    private val autoPauses: () -> Boolean,
    private val lapMeters: () -> Double?,
) {
    /** What the positions tell so far; changed with them. */
    data class Values(
        val meters: Double = 0.0,
        /** Meters per second over the last half minute. */
        val speed: Double? = null,
        val altitude: Double? = null,
        val ascent: Double? = null,
    )

    val way = WayDone()
    private var recorder = Recorder()
    private var clock = WorkoutClock(0)
    private var startMillis = 0L
    val events =
        WorkoutEvents(
            object : WorkoutEvents.Listener {
                override fun onPaused(paused: Boolean, at: Long) = setPaused(paused, at)

                override fun onLap() = taps.told()

                override fun onBackAtStart() {
                    taps.told()
                    isBackAtStart = true
                }
            },
        )

    var isRunning by mutableStateOf(false)
        private set

    var type = RouteType.PEDESTRIAN
        private set

    /** Started without a route. */
    var isFree = false
        private set

    /** On the way to the route's start: the workout begins there. */
    var waitsForRoute = false
        private set

    /** The user stands: the time does too. */
    var isPaused by mutableStateOf(false)
        private set

    /** Without a route and at its start again: its end is offered. */
    var isBackAtStart by mutableStateOf(false)

    // Along a trail or a track the stops to look around are a part of it.
    private var isOnTrack = false

    var values by mutableStateOf(Values())
        private set

    val readings: WorkoutSensors.Readings get() = sensors.readings
    val samples: List<Sample> get() = recorder.samples

    val seconds: Double
        get() = if (isRunning) clock.seconds(SystemClock.elapsedRealtime()) else 0.0

    fun begin(type: RouteType, isFree: Boolean, isOnTrack: Boolean, waitsForRoute: Boolean, at: Location?) {
        this.isOnTrack = isOnTrack
        this.type = type
        this.isFree = isFree
        this.waitsForRoute = waitsForRoute
        isRunning = true
        restart(at)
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

    fun end() {
        isRunning = false
        waitsForRoute = false
        isPaused = false
        isBackAtStart = false
        events.end()
        way.end()
        sensors.stop()
    }

    /** A position, with the route's height there for a GPS that does not know its own well. */
    fun add(location: Location, isGuided: Boolean, routeAltitude: () -> Double?) {
        if (!isRunning) return
        val altitude = location.altitude.takeIf { knowsAltitude(location) }
        way.add(location, altitude)
        if (waitsForRoute) return
        events.movement(location)
        record(altitude ?: routeAltitude())
        if (!isPaused) events.progress(way.meters, seconds)
        val start = way.start
        if (isFree && !isGuided && start != null) events.checkStart(start, location, seconds)
    }

    private fun record(altitude: Double?) {
        val meters = way.meters
        if (!recorder.add(Sample(seconds, meters, altitude, readings.heartRate, System.currentTimeMillis()))) {
            values = values.copy(meters = meters)
            return
        }
        val recent = recorder.recent()
        val speed =
            MetricsNative.nativeCurrentSpeed(
                DoubleArray(recent.size) { recent[it].seconds },
                DoubleArray(recent.size) { recent[it].meters },
            )
        values = Values(meters, speed.takeIf { it >= 0 }, altitude, climbs()?.get(0))
    }

    // The ascent and the descent along the heights so far.
    private fun climbs(): DoubleArray? =
        MetricsNative.nativeClimbs(DoubleArray(samples.size) { samples[it].altitude ?: Double.NaN })

    fun markLap() = events.markLap(way.meters, seconds)

    /** What was done, at the end; null when nothing was. Without heights of its own, the route's ascent. */
    fun summary(isReached: Boolean, name: String, routeMeters: Double?, routeAscent: Double?): WorkoutSummary? {
        val meters = way.meters.takeIf { it > 0 } ?: routeMeters ?: return null
        if (!isRunning || waitsForRoute) return null
        val climbs = climbs()
        val rates = samples.mapNotNull { it.heartRate }
        return WorkoutSummary(
            isReached = isReached,
            isFree = isFree,
            name = name,
            type = type,
            startMillis = startMillis,
            endMillis = System.currentTimeMillis(),
            seconds = seconds,
            meters = meters,
            ascent = climbs?.get(0) ?: routeAscent,
            descent = climbs?.get(1),
            readings =
                readings.copy(
                    averageHeartRate = readings.averageHeartRate ?: rates.takeIf { it.isNotEmpty() }?.average(),
                    maxHeartRate = readings.maxHeartRate ?: rates.maxOrNull(),
                ),
            samples = samples + Sample(seconds, meters, values.altitude, readings.heartRate),
            track = WorkoutSummary.Track(way.latLons()),
            laps = events.handLaps,
        )
    }

    /** The ended workout for the phone's health data; null for driving, which is no exercise. */
    fun forHealth(summary: WorkoutSummary): WearWorkout? {
        val activity =
            when (kind(isOnTrack, isOutdoors = false)) {
                WorkoutKind.WALK -> WearActivity.WALKING
                WorkoutKind.HIKE -> WearActivity.HIKING
                WorkoutKind.RIDE -> WearActivity.BIKING
                WorkoutKind.DRIVE -> return null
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
            pauses = clock.pauses.map { (from, to) -> startMillis + from to startMillis + to },
        )
    }

    private fun setPaused(paused: Boolean, at: Long) {
        if (paused == isPaused) return
        isPaused = paused
        Log.i(TAG, "${if (paused) "Paused" else "Resumed"} ${SystemClock.elapsedRealtime() - at} ms ago")
        if (paused) clock.pause(at) else clock.resume(at)
        sensors.setPaused(paused)
        taps.paused(paused)
    }

    /** On foot along a trail or a track, or with the outdoors map, it is a hike. */
    fun kind(isOnTrack: Boolean, isOutdoors: Boolean): WorkoutKind = when (type) {
        RouteType.BICYCLE -> WorkoutKind.RIDE
        RouteType.CAR -> WorkoutKind.DRIVE
        else -> if (isOnTrack || isOutdoors) WorkoutKind.HIKE else WorkoutKind.WALK
    }

    private fun restart(at: Location?) {
        clock = WorkoutClock(SystemClock.elapsedRealtime())
        startMillis = System.currentTimeMillis()
        isPaused = false
        isBackAtStart = false
        val pauses = type == RouteType.BICYCLE || (type == RouteType.PEDESTRIAN && !isOnTrack)
        events.begin(
            WorkoutEvents.Options(
                autoPause = pauses && autoPauses(),
                isBicycle = type == RouteType.BICYCLE,
                lapMeters = lapMeters()?.takeIf { type != RouteType.CAR } ?: 0.0,
            ),
        )
        recorder = Recorder()
        values = Values()
        way.begin(type)
        startSensors()
        at?.let { location -> add(location, isGuided = true) { null } }
    }

    private fun knowsAltitude(location: Location) = location.hasAltitude() && location.hasVerticalAccuracy() &&
        location.verticalAccuracyMeters <= MAX_VERTICAL_ACCURACY_M

    private companion object {
        const val TAG = "Workout"
        const val MAX_VERTICAL_ACCURACY_M = 20f
    }
}
