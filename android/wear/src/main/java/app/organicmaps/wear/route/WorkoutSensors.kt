package app.organicmaps.wear.route

import android.Manifest
import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.PackageManager
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.os.Build
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.health.services.client.ExerciseClient
import androidx.health.services.client.ExerciseUpdateCallback
import androidx.health.services.client.HealthServices
import androidx.health.services.client.data.Availability
import androidx.health.services.client.data.DataType
import androidx.health.services.client.data.DataTypeAvailability
import androidx.health.services.client.data.ExerciseConfig
import androidx.health.services.client.data.ExerciseLapSummary
import androidx.health.services.client.data.ExerciseState
import androidx.health.services.client.data.ExerciseTrackedStatus
import androidx.health.services.client.data.ExerciseType
import androidx.health.services.client.data.ExerciseUpdate
import androidx.health.services.client.data.WarmUpConfig
import com.google.common.util.concurrent.ListenableFuture
import java.util.concurrent.CancellationException
import java.util.concurrent.ExecutionException

/**
 * What the watch's sensors measure during a workout, by an exercise of Health Services: the heart rate, the steps and
 * the calories, each only with its access; and the air pressure of the barometer, which needs none. The way is the
 * app's own positions, so that it is the same with no access at all. The watch runs one exercise at a time: a
 * navigation does not end another app's, a workout started by the user does. Main thread.
 */
internal class WorkoutSensors(private val context: Context) {
    data class Readings(
        /** Beats per minute now; null when the watch does not feel it. */
        val heartRate: Double? = null,
        val averageHeartRate: Double? = null,
        val maxHeartRate: Double? = null,
        val steps: Long? = null,
        /** With what the body burns at rest, as the watch counts it. */
        val kcal: Double? = null,
    )

    var readings by mutableStateOf(Readings())
        private set

    /** Each heart rate measured, beats per minute: the workout journals it. */
    var onHeartRate: ((Double) -> Unit)? = null

    /** Each air pressure the barometer gives, Pa, for the height and the climb (wearable::Barometer). */
    var onPressure: ((Double) -> Unit)? = null

    private val sensorManager: SensorManager? by lazy { context.getSystemService(SensorManager::class.java) }
    private val pressureListener =
        object : SensorEventListener {
            // hPa.
            override fun onSensorChanged(event: SensorEvent) {
                onPressure?.invoke(event.values[0] * PASCALS_PER_HECTOPASCAL)
            }

            override fun onAccuracyChanged(sensor: Sensor, accuracy: Int) = Unit
        }

    private val client: ExerciseClient by lazy { HealthServices.getClient(context).exerciseClient }
    private val executor = context.mainExecutor

    // Tells this exercise's answers from an earlier one's.
    private var session = 0
    private var isRunning = false

    // A start is counted down to ([warmUp]), and the exercise of Health Services is prepared for it.
    private var isWarming = false
    private var isWarm = false

    // Whether the workout stands: an adopted exercise is resumed to it.
    private var isPausedWanted = false

    // Paused before the exercise was ours: paused at its first update.
    private var isPauseMissed = false

    private val callback =
        object : ExerciseUpdateCallback {
            override fun onRegistered() = Unit

            override fun onRegistrationFailed(throwable: Throwable) {
                Log.w(TAG, "No updates of the exercise", throwable)
            }

            override fun onExerciseUpdateReceived(update: ExerciseUpdate) = didUpdate(update)

            override fun onLapSummaryReceived(lapSummary: ExerciseLapSummary) = Unit

            override fun onAvailabilityChanged(dataType: DataType<*, *>, availability: Availability) {
                // Off the wrist the last one is not the heart rate any more.
                if (dataType == DataType.HEART_RATE_BPM && availability != DataTypeAvailability.AVAILABLE) {
                    readings = readings.copy(heartRate = null)
                }
            }
        }

    /** What the system has to be asked for. */
    val missingAccess: List<String> get() = ACCESS.filterNot(::isAllowed)

    /** Something may be measured: the foreground service tells it does. */
    val hasAccess: Boolean get() = ACCESS.any(::isAllowed)

    // The status's values are documented for apps; only their annotation is the library's own.

    /**
     * Measures the workout. An exercise of ours left by a killed process is ended, unless [adopts]: then the recovered
     * workout goes on with it, its steps and calories counted since its start.
     */
    @SuppressLint("RestrictedApi")
    fun start(type: RouteType, endsOther: Boolean, adopts: Boolean = false) {
        stop()
        val wasWarm = isWarm
        isWarming = false
        isWarm = false
        isPausedWanted = false
        isPauseMissed = false
        readings = Readings()
        // Without the sensor (some watches, the emulators) the heights are the GPS's and the map's, as before.
        sensorManager?.getDefaultSensor(Sensor.TYPE_PRESSURE)?.let {
            sensorManager?.registerListener(pressureListener, it, PRESSURE_PERIOD_US)
        }
        val exercise = type.exercise ?: return
        if (!hasAccess) return
        val number = ++session
        client.getCurrentExerciseInfoAsync().then { info ->
            val isOther = info.exerciseTrackedStatus == ExerciseTrackedStatus.OTHER_APP_IN_PROGRESS
            if (number != session) return@then
            if (isOther && !endsOther) {
                Log.i(TAG, "Another app measures an exercise: it goes on")
                return@then
            }
            val isOurs = info.exerciseTrackedStatus == ExerciseTrackedStatus.OWNED_EXERCISE_IN_PROGRESS
            if (isOurs && adopts) {
                Log.i(TAG, "Goes on with the exercise of the workout recovered")
                isRunning = true
                client.setUpdateCallback(executor, callback)
                return@then
            }
            // One of ours left by a process that is gone: the new one would go on with its steps and calories.
            if (isOurs && !wasWarm) {
                client.endExerciseAsync().whenDone { if (number == session) prepare(exercise, number) }
            } else {
                prepare(exercise, number)
            }
        }
    }

    /** The heart rate takes seconds to be felt: looked for from before the start, unless another exercise goes on. */
    @SuppressLint("RestrictedApi")
    fun warmUp(type: RouteType) {
        val exercise = type.exercise ?: return
        if (isRunning || !isAllowed(HEART_RATE)) return
        isWarming = true
        val number = ++session
        client.getCurrentExerciseInfoAsync().then { info ->
            if (number != session || info.exerciseTrackedStatus != ExerciseTrackedStatus.NO_EXERCISE_IN_PROGRESS) {
                return@then
            }
            isWarm = true
            client.prepareExerciseAsync(WarmUpConfig(exercise, setOf(DataType.HEART_RATE_BPM))).whenDone()
        }
    }

    /** No exercise began after all. */
    fun coolDown() {
        if (!isWarming) return
        isWarming = false
        ++session
        if (!isWarm) return
        isWarm = false
        client.endExerciseAsync().whenDone()
    }

    private fun prepare(exercise: ExerciseType, number: Int) = client.getCapabilitiesAsync().then { capabilities ->
        if (number == session && exercise in capabilities.supportedExerciseTypes) {
            begin(exercise, capabilities.getExerciseTypeCapabilities(exercise).supportedDataTypes)
        }
    }

    fun stop() {
        ++session
        sensorManager?.unregisterListener(pressureListener)
        if (!isRunning) return
        isRunning = false
        client.endExerciseAsync().whenDone()
        client.clearUpdateCallbackAsync(callback).whenDone()
    }

    /**
     * A workout a killed process left is saved or deleted without going on: its exercise ends too. Not by the session's
     * number, which the workout's end changes right after (review 2 P1-7): unless an exercise of ours began meanwhile.
     */
    @SuppressLint("RestrictedApi")
    fun endLeftOver() {
        stop()
        if (!hasAccess) return
        client.getCurrentExerciseInfoAsync().then { info ->
            if (!isRunning && info.exerciseTrackedStatus == ExerciseTrackedStatus.OWNED_EXERCISE_IN_PROGRESS) {
                Log.i(TAG, "Ends the exercise of the workout a killed process left")
                client.endExerciseAsync().whenDone()
            }
        }
    }

    /** The exercise's time stands with the workout's. */
    fun setPaused(paused: Boolean) {
        isPausedWanted = paused
        if (!isRunning) {
            isPauseMissed = paused
            return
        }
        (if (paused) client.pauseExerciseAsync() else client.resumeExerciseAsync()).whenDone()
    }

    private fun begin(exercise: ExerciseType, supported: Set<DataType<*, *>>) {
        val wanted =
            buildSet {
                if (isAllowed(HEART_RATE)) addAll(listOf(DataType.HEART_RATE_BPM, DataType.HEART_RATE_BPM_STATS))
                if (isAllowed(Manifest.permission.ACTIVITY_RECOGNITION)) {
                    addAll(listOf(DataType.STEPS_TOTAL, DataType.CALORIES_TOTAL))
                }
            }
        val types = wanted intersect supported
        if (types.isEmpty()) return
        Log.i(TAG, "Measures $types")
        isRunning = true
        client.setUpdateCallback(executor, callback)
        // The positions are the app's: no GPS of its own.
        client
            .startExerciseAsync(
                ExerciseConfig(exercise, types, isAutoPauseAndResumeEnabled = false, isGpsEnabled = false),
            ).whenDone()
    }

    private fun didUpdate(update: ExerciseUpdate) {
        if (!isRunning) return
        // Adopted while the killed process had it paused, the workout going on (review 2 P1-8); or active, the workout
        // paused before the exercise was ours (review 2 R3-11).
        val state = update.exerciseStateInfo.state
        if (state.isPaused && !isPausedWanted) client.resumeExerciseAsync().whenDone()
        if (isPauseMissed && state == ExerciseState.ACTIVE) client.pauseExerciseAsync().whenDone()
        isPauseMissed = false
        if (update.exerciseStateInfo.state.isEnded) {
            // By another app's exercise: what was measured stays.
            isRunning = false
            readings = readings.copy(heartRate = null)
            return
        }
        val metrics = update.latestMetrics
        val heart = metrics.getData(DataType.HEART_RATE_BPM_STATS)
        val heartRate = metrics.getData(DataType.HEART_RATE_BPM).lastOrNull()?.value?.takeIf { it > 0 }
        heartRate?.let { onHeartRate?.invoke(it) }
        readings =
            readings.copy(
                heartRate = heartRate ?: readings.heartRate,
                averageHeartRate = heart?.average ?: readings.averageHeartRate,
                maxHeartRate = heart?.max ?: readings.maxHeartRate,
                steps = metrics.getData(DataType.STEPS_TOTAL)?.total ?: readings.steps,
                kcal = metrics.getData(DataType.CALORIES_TOTAL)?.total ?: readings.kcal,
            )
    }

    private fun isAllowed(access: String) = context.checkSelfPermission(access) == PackageManager.PERMISSION_GRANTED

    // A watch without Health Services, or one that refuses: the workout goes on without what it measures.
    private fun <T : Any> ListenableFuture<T>.then(onResult: (T) -> Unit) {
        addListener({
            try {
                onResult(get())
            } catch (e: ExecutionException) {
                Log.w(TAG, "Health Services", e)
            } catch (e: CancellationException) {
                Log.w(TAG, "Health Services", e)
            }
        }, executor)
    }

    // A command without a result: null when it is done.
    private fun ListenableFuture<Void>.whenDone(action: () -> Unit = {}) {
        addListener({
            try {
                get()
            } catch (e: ExecutionException) {
                Log.w(TAG, "Health Services", e)
            } catch (e: CancellationException) {
                Log.w(TAG, "Health Services", e)
            }
            action()
        }, executor)
    }

    companion object {
        private const val TAG = "WorkoutSensors"

        // The core journals one a second (activity_journal::kPressureIntervalMs).
        private const val PRESSURE_PERIOD_US = 1_000_000
        private const val PASCALS_PER_HECTOPASCAL = 100.0

        // Wear OS 6 has an access of its own for the heart rate.
        private val HEART_RATE =
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.BAKLAVA) {
                "android.permission.health.READ_HEART_RATE"
            } else {
                Manifest.permission.BODY_SENSORS
            }
        private val ACCESS = listOf(HEART_RATE, Manifest.permission.ACTIVITY_RECOGNITION)

        // The ruler only measures its lines.
        private val RouteType.exercise: ExerciseType?
            get() =
                when (this) {
                    RouteType.PEDESTRIAN -> ExerciseType.WALKING
                    RouteType.BICYCLE -> ExerciseType.BIKING
                    RouteType.RULER -> null
                }
    }
}
