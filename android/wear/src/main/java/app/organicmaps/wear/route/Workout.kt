package app.organicmaps.wear.route

import android.location.Location
import android.os.SystemClock
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.MetricsNative

/** The kinds of workout the metric pages are set for (wearable::WorkoutKind, in its order). */
internal enum class WorkoutKind { WALK, HIKE, RIDE, DRIVE }

/**
 * The workout of a navigation or of a walk or a ride without a route, as the activity of Navigator.swift: its time,
 * its way by the positions and what the sensors measure. It goes on through routes taken on it until it is stopped or
 * the finish is reached. Main thread.
 */
internal class Workout(private val sensors: WorkoutSensors) {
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
    private var startedAt = 0L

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

    var values by mutableStateOf(Values())
        private set

    val readings: WorkoutSensors.Readings get() = sensors.readings
    val samples: List<Sample> get() = recorder.samples

    val seconds: Double
        get() = if (isRunning) (SystemClock.elapsedRealtime() - startedAt) / MS_PER_S else 0.0

    fun begin(type: RouteType, isFree: Boolean, waitsForRoute: Boolean, at: Location?) {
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
        way.end()
        sensors.stop()
    }

    /** A position, with the route's height there for a GPS that does not know its own well. */
    fun add(location: Location, routeAltitude: () -> Double?) {
        if (!isRunning) return
        way.add(location)
        if (waitsForRoute) return
        val altitude = if (knowsAltitude(location)) location.altitude else routeAltitude()
        val meters = way.meters
        if (recorder.add(Sample(seconds, meters, altitude, readings.heartRate))) {
            val recent = recorder.recent()
            val speed =
                MetricsNative.nativeCurrentSpeed(
                    DoubleArray(recent.size) { recent[it].seconds },
                    DoubleArray(recent.size) { recent[it].meters },
                )
            val all = samples
            val climbs = MetricsNative.nativeClimbs(DoubleArray(all.size) { all[it].altitude ?: Double.NaN })
            values = Values(meters, speed.takeIf { it >= 0 }, altitude, climbs?.get(0))
        } else {
            values = values.copy(meters = meters)
        }
    }

    /** On foot along a trail or a track, or with the outdoors map, it is a hike. */
    fun kind(isOnTrack: Boolean, isOutdoors: Boolean): WorkoutKind = when (type) {
        RouteType.BICYCLE -> WorkoutKind.RIDE
        RouteType.CAR -> WorkoutKind.DRIVE
        else -> if (isOnTrack || isOutdoors) WorkoutKind.HIKE else WorkoutKind.WALK
    }

    private fun restart(at: Location?) {
        startedAt = SystemClock.elapsedRealtime()
        recorder = Recorder()
        values = Values()
        way.begin(type)
        startSensors()
        at?.let { location -> add(location) { null } }
    }

    private fun knowsAltitude(location: Location) = location.hasAltitude() && location.hasVerticalAccuracy() &&
        location.verticalAccuracyMeters <= MAX_VERTICAL_ACCURACY_M

    private companion object {
        const val MS_PER_S = 1000.0
        const val MAX_VERTICAL_ACCURACY_M = 20f
    }
}
