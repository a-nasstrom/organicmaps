package app.organicmaps.wear.route

import app.organicmaps.wear.core.MetricsNative

/**
 * What a workout did, as WorkoutSummary in the watchOS app: its totals, the samples for its charts and the way. Known
 * by its start.
 */
internal data class WorkoutSummary(
    /** The finish was reached, not the workout stopped on the way. */
    val isReached: Boolean,
    /** Recorded without a route. */
    val isFree: Boolean,
    val name: String,
    /** Null for a drive or a ride on public transport of an older version: a kind gone from the watches. */
    val type: RouteType?,
    val startMillis: Long,
    val endMillis: Long,
    /** The moving time. */
    val seconds: Double,
    val meters: Double,
    val ascent: Double?,
    val descent: Double?,
    val readings: WorkoutSensors.Readings,
    val samples: List<Sample>,
    /** The way done. */
    val track: Track,
    /** Those marked by hand. */
    val laps: List<Lap>,
) {
    val id: Long get() = startMillis

    /**
     * Its way followed again by its way of travel; an old one of a kind gone from the watches on foot, as on watchOS.
     */
    val followedType: RouteType get() = type ?: RouteType.PEDESTRIAN
    val isShort: Boolean get() = meters < SHORT_METERS

    /** Steps a minute over the whole workout, as the fitness apps' average cadence. */
    val cadence: Double?
        get() = readings.steps?.takeIf { it > 0 && seconds > SECONDS_PER_MINUTE }?.let {
            it / seconds *
                SECONDS_PER_MINUTE
        }

    /**
     * Latitude and longitude pairs, broken into stretches at [starts] (the indices of the points the way to is not
     * counted: a jump, a vehicle, a pause by hand), so that its length within them is the distance (run report W3).
     */
    class Track(val latLons: FloatArray, val starts: IntArray = IntArray(0)) {
        val isShown: Boolean get() = latLons.size > 2

        /** Each stretch's latitude and longitude pairs. */
        val parts: List<FloatArray>
            get() {
                val breaks = (starts.filter { it > 0 && it < latLons.size / 2 } + latLons.size / 2).distinct().sorted()
                var from = 0
                return breaks.map { to -> latLons.copyOfRange(from * 2, to * 2).also { from = to } }
            }

        override fun equals(other: Any?) =
            other is Track && latLons.contentEquals(other.latLons) && starts.contentEquals(other.starts)

        override fun hashCode() = latLons.contentHashCode() * 31 + starts.contentHashCode()
    }

    fun analysis(unitMeters: Double, maxHeartRate: Int): WorkoutAnalysis = WorkoutAnalysis.read(
        MetricsNative.nativeAnalysis(
            DoubleArray(samples.size) { samples[it].seconds },
            DoubleArray(samples.size) { samples[it].meters },
            DoubleArray(samples.size) { samples[it].altitude ?: Double.NaN },
            DoubleArray(samples.size) { samples[it].heartRate ?: Double.NaN },
            unitMeters,
            maxHeartRate.toDouble(),
        ),
    )

    private companion object {
        // wearable::workout_events::kShortWorkoutMeters.
        const val SHORT_METERS = 400.0
        const val SECONDS_PER_MINUTE = 60.0
    }
}

/** What the core counts of the samples (wearable::workout_analysis). */
internal class WorkoutAnalysis(
    /** In each of the five zones, the easiest first. */
    val zoneSeconds: List<Double>,
    val uphillMeters: Double,
    val downhillMeters: Double,
    /** Over any half minute, meters per second. */
    val maxSpeed: Double,
    /** The lowest and the highest height of the way; null without heights. */
    val altitudes: Pair<Double, Double>?,
    val splits: List<Split>,
) {
    data class Split(val meters: Double, val seconds: Double, val heartRate: Double?, val isFastest: Boolean)

    companion object {
        private const val ZONES = 5
        private const val SPLITS = ZONES + 6
        private const val SPLIT_SIZE = 3

        /** The layout of MetricsNative_nativeAnalysis in WearMetricsJni.cpp. */
        fun read(values: DoubleArray): WorkoutAnalysis {
            var at = ZONES
            return WorkoutAnalysis(
                zoneSeconds = values.take(ZONES),
                uphillMeters = values[at++],
                downhillMeters = values[at++],
                maxSpeed = values[at++],
                altitudes = altitudes(values[at++].known, values[at++].known),
                splits = splits(values, fastest = values[at].toInt()),
            )
        }

        private fun splits(values: DoubleArray, fastest: Int) = List((values.size - SPLITS) / SPLIT_SIZE) { i ->
            val at = SPLITS + i * SPLIT_SIZE
            Split(values[at], values[at + 1], values[at + 2].known, i == fastest)
        }

        private val Double.known: Double? get() = takeUnless { it.isNaN() }

        private fun altitudes(min: Double?, max: Double?) = if (min != null && max != null) min to max else null
    }
}
