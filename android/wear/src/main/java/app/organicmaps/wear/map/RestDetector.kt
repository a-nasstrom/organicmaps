package app.organicmaps.wear.map

import android.app.AlarmManager
import android.content.Context
import android.hardware.Sensor
import android.hardware.SensorManager
import android.hardware.TriggerEvent
import android.hardware.TriggerEventListener
import android.location.Location
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import app.organicmaps.wear.core.RestNative

/**
 * Tells a rest on the way, so that the precise positions may pause, as MapModel's motion updates do on watchOS: the
 * significant motion sensor tells cheaply and without a permission that the user walks, rides or drives; silent for a
 * while, the user is still, which the positions confirm (wearable::StationaryDetector). A watch without the sensor
 * never rests. Main thread.
 */
internal class RestDetector(
    context: Context,
    /** Still or moving by the sensor, as told to the core's detector; null once it stops (review 2 R3-6). */
    private val onMotion: (isStill: Boolean?) -> Unit,
    private val onChanged: () -> Unit,
) {
    private val sensors = context.getSystemService(SensorManager::class.java)
    private val alarms = context.getSystemService(AlarmManager::class.java)
    private val sensor: Sensor? = sensors?.getDefaultSensor(Sensor.TYPE_SIGNIFICANT_MOTION)
    private val main = Handler(Looper.getMainLooper())
    private var detector = 0L
    private var lastMotion = 0.0

    var isResting = false
        private set

    // Once per request: asked again after each motion.
    private val motion =
        object : TriggerEventListener() {
            override fun onTrigger(event: TriggerEvent) {
                if (detector == 0L) return
                lastMotion = now()
                RestNative.nativeOnMotion(detector, false, lastMotion)
                onMotion(false)
                sensors?.requestTriggerSensor(this, sensor)
                check()
            }
        }

    // Positions stop coming to a user standing still: the time goes on without them, the watch asleep.
    private val tick =
        AlarmManager.OnAlarmListener {
            if (detector == 0L) return@OnAlarmListener
            val time = now()
            if (time - lastMotion > STILL_AFTER_S) {
                RestNative.nativeOnMotion(detector, true, time)
                onMotion(true)
            }
            RestNative.nativeTick(detector, time)
            check()
            schedule()
        }

    fun setRunning(isRunning: Boolean) {
        if (isRunning && detector == 0L && sensor != null) {
            detector = RestNative.nativeCreate()
            lastMotion = now()
            sensors?.requestTriggerSensor(motion, sensor)
            schedule()
        } else if (!isRunning && detector != 0L) {
            sensors?.cancelTriggerSensor(motion, sensor)
            alarms?.cancel(tick)
            RestNative.nativeDestroy(detector)
            detector = 0L
            isResting = false
            onMotion(null)
        }
    }

    fun onPosition(location: Location) {
        if (detector == 0L) return
        RestNative.nativeOnPosition(
            detector,
            location.latitude,
            location.longitude,
            location.accuracy.toDouble(),
            now(),
        )
        check()
    }

    private fun check() {
        val resting = RestNative.nativeIsResting(detector)
        if (resting == isResting) return
        isResting = resting
        onChanged()
    }

    private fun schedule() {
        val at = SystemClock.elapsedRealtime() + TICK_MS
        alarms?.setWindow(AlarmManager.ELAPSED_REALTIME_WAKEUP, at, TICK_MS, TAG, tick, main)
    }

    private fun now() = SystemClock.elapsedRealtime() / MS_PER_S

    private companion object {
        const val TAG = "app.organicmaps.wear:rest"
        const val TICK_MS = 15_000L
        const val MS_PER_S = 1000.0

        // Moving, the sensor tells it every few seconds (our choice: several of its silences).
        const val STILL_AFTER_S = 30.0
    }
}
