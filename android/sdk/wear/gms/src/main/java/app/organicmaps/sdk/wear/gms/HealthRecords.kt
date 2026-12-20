package app.organicmaps.sdk.wear.gms

import android.health.connect.HealthPermissions
import android.health.connect.RecordIdFilter
import android.health.connect.datatypes.Device
import android.health.connect.datatypes.DistanceRecord
import android.health.connect.datatypes.ElevationGainedRecord
import android.health.connect.datatypes.ExerciseRoute
import android.health.connect.datatypes.ExerciseSegment
import android.health.connect.datatypes.ExerciseSegmentType
import android.health.connect.datatypes.ExerciseSessionRecord
import android.health.connect.datatypes.ExerciseSessionType
import android.health.connect.datatypes.HeartRateRecord
import android.health.connect.datatypes.Metadata
import android.health.connect.datatypes.Record
import android.health.connect.datatypes.StepsRecord
import android.health.connect.datatypes.TotalCaloriesBurnedRecord
import android.health.connect.datatypes.units.Energy
import android.health.connect.datatypes.units.Length
import android.os.Build
import androidx.annotation.RequiresApi
import app.organicmaps.wear.protocol.WearActivity
import app.organicmaps.wear.protocol.WearWorkout
import java.time.Instant
import kotlin.math.roundToInt

/** A watch's workout in the records of Health Connect, only those the user allows. */
@RequiresApi(Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
internal object HealthRecords {
    val PERMISSIONS =
        arrayOf(
            HealthPermissions.WRITE_EXERCISE,
            HealthPermissions.WRITE_EXERCISE_ROUTE,
            HealthPermissions.WRITE_DISTANCE,
            HealthPermissions.WRITE_ELEVATION_GAINED,
            HealthPermissions.WRITE_HEART_RATE,
            HealthPermissions.WRITE_STEPS,
            HealthPermissions.WRITE_TOTAL_CALORIES_BURNED,
        )

    // A day's way at a position a second would be over the size of a record.
    private const val MAX_POSITIONS = 5000
    private const val CALORIES_PER_KCAL = 1000.0
    private val HEART_RATES = 1..300

    /**
     * All a workout may have written, by its start: deleted when the user deletes it on the watch. Only the kinds the
     * user allows, as [of] writes them: Health Connect refuses a deletion of a kind without its permission.
     */
    fun idFilters(startMillis: Long, isAllowed: (String) -> Boolean): List<RecordIdFilter> = listOf(
        Triple(HealthPermissions.WRITE_EXERCISE, ExerciseSessionRecord::class.java, "session"),
        Triple(HealthPermissions.WRITE_DISTANCE, DistanceRecord::class.java, "distance"),
        Triple(HealthPermissions.WRITE_ELEVATION_GAINED, ElevationGainedRecord::class.java, "ascent"),
        Triple(HealthPermissions.WRITE_TOTAL_CALORIES_BURNED, TotalCaloriesBurnedRecord::class.java, "calories"),
        Triple(HealthPermissions.WRITE_STEPS, StepsRecord::class.java, "steps"),
        Triple(HealthPermissions.WRITE_HEART_RATE, HeartRateRecord::class.java, "heart"),
    ).filter { (permission, _, _) -> isAllowed(permission) }
        .map { (_, type, kind) -> RecordIdFilter.fromClientRecordId(type, clientRecordId(startMillis, kind)) }

    private fun clientRecordId(startMillis: Long, kind: String) = "organicmaps-watch-$startMillis-$kind"

    fun of(workout: WearWorkout, isAllowed: (String) -> Boolean): List<Record> {
        val start = Instant.ofEpochMilli(workout.startMillis)
        val end = Instant.ofEpochMilli(workout.endMillis)

        // The same workout sent twice is written once.
        fun metadata(kind: String) = Metadata
            .Builder()
            .setClientRecordId(clientRecordId(workout.startMillis, kind))
            .setRecordingMethod(Metadata.RECORDING_METHOD_ACTIVELY_RECORDED)
            .setDevice(Device.Builder().setType(Device.DEVICE_TYPE_WATCH).build())
            .build()
        return buildList {
            if (isAllowed(HealthPermissions.WRITE_EXERCISE)) {
                add(session(workout, metadata("session"), isAllowed(HealthPermissions.WRITE_EXERCISE_ROUTE)))
            }
            if (isAllowed(HealthPermissions.WRITE_DISTANCE) && workout.meters > 0) {
                add(DistanceRecord.Builder(metadata("distance"), start, end, Length.fromMeters(workout.meters)).build())
            }
            workout.ascent?.takeIf { isAllowed(HealthPermissions.WRITE_ELEVATION_GAINED) && it > 0 }?.let {
                add(ElevationGainedRecord.Builder(metadata("ascent"), start, end, Length.fromMeters(it)).build())
            }
            workout.kcal?.takeIf { isAllowed(HealthPermissions.WRITE_TOTAL_CALORIES_BURNED) && it > 0 }?.let {
                val energy = Energy.fromCalories(it * CALORIES_PER_KCAL)
                add(TotalCaloriesBurnedRecord.Builder(metadata("calories"), start, end, energy).build())
            }
            workout.steps?.takeIf { isAllowed(HealthPermissions.WRITE_STEPS) && it > 0 }?.let {
                add(StepsRecord.Builder(metadata("steps"), start, end, it).build())
            }
            val rates =
                workout.heartRates
                    .filter { it.millis in workout.startMillis..workout.endMillis && it.beatsPerMinute in HEART_RATES }
                    .map {
                        HeartRateRecord.HeartRateSample(it.beatsPerMinute.toLong(), Instant.ofEpochMilli(it.millis))
                    }
            if (isAllowed(HealthPermissions.WRITE_HEART_RATE) && rates.isNotEmpty()) {
                add(HeartRateRecord.Builder(metadata("heart"), start, end, rates).build())
            }
        }
    }

    private fun session(workout: WearWorkout, metadata: Metadata, withRoute: Boolean): ExerciseSessionRecord {
        val type =
            when (workout.activity) {
                WearActivity.WALKING -> ExerciseSessionType.EXERCISE_SESSION_TYPE_WALKING
                WearActivity.HIKING -> ExerciseSessionType.EXERCISE_SESSION_TYPE_HIKING
                WearActivity.BIKING -> ExerciseSessionType.EXERCISE_SESSION_TYPE_BIKING
            }
        val start = Instant.ofEpochMilli(workout.startMillis)
        val end = Instant.ofEpochMilli(workout.endMillis)
        val builder = ExerciseSessionRecord.Builder(metadata, start, end, type)
        if (workout.title.isNotEmpty()) builder.setTitle(workout.title)
        val pauses =
            pauses(workout).map { (from, to) ->
                ExerciseSegment
                    .Builder(
                        Instant.ofEpochMilli(from),
                        Instant.ofEpochMilli(to),
                        ExerciseSegmentType.EXERCISE_SEGMENT_TYPE_PAUSE,
                    ).build()
            }
        if (pauses.isNotEmpty()) builder.setSegments(pauses)
        val way = route(workout)
        if (withRoute && way.isNotEmpty()) {
            builder.setRoute(
                ExerciseRoute(
                    way.map { position ->
                        val location =
                            ExerciseRoute.Location.Builder(
                                Instant.ofEpochMilli(position.millis),
                                position.lat,
                                position.lon,
                            )
                        position.altitude?.let { location.setAltitude(Length.fromMeters(it)) }
                        location.build()
                    },
                ),
            )
        }
        return builder.build()
    }

    /** Within the session, each later than the one before, as Health Connect asks: its clock and the GPS's differ. */
    fun route(workout: WearWorkout): List<WearWorkout.Position> {
        val way = ArrayList<WearWorkout.Position>()
        for (position in workout.route) {
            val isIn = position.millis >= workout.startMillis && position.millis < workout.endMillis
            if (isIn && position.millis > (way.lastOrNull()?.millis ?: 0)) way.add(position)
        }
        if (way.size <= MAX_POSITIONS) return way
        val step = (way.size - 1.0) / (MAX_POSITIONS - 1)
        return List(MAX_POSITIONS) { way[(it * step).roundToInt()] }
    }

    /** Within the session, not empty and not one over another. */
    fun pauses(workout: WearWorkout): List<Pair<Long, Long>> {
        var last = workout.startMillis
        return workout.pauses.mapNotNull { (from, to) ->
            val begin = from.coerceAtLeast(last)
            val end = to.coerceAtMost(workout.endMillis)
            if (begin >= end) return@mapNotNull null
            last = end
            begin to end
        }
    }
}
