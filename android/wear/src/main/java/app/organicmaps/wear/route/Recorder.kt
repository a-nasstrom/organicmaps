package app.organicmaps.wear.route

/** The workout at a moment: the time and the way since its start, what was measured then. */
internal data class Sample(
    val seconds: Double,
    val meters: Double,
    val altitude: Double?,
    val heartRate: Double?,
    /** When it was, since 1970; not kept with the workout. */
    val millis: Long = 0,
)

/** The samples of a workout, for its live values and its charts, as WorkoutRecorder in the watchOS app. */
internal class Recorder {
    var samples: List<Sample> = emptyList()
        private set

    /** About one each few seconds; of a long workout every other one is kept. True when it is. */
    fun add(sample: Sample): Boolean {
        val last = samples.lastOrNull()
        if (last != null && sample.seconds - last.seconds < INTERVAL_S && sample.meters - last.meters < DISTANCE_M) {
            return false
        }
        val all = samples + sample
        samples = if (all.size <= MAX_COUNT) all else all.filterIndexed { i, _ -> i % 2 == 0 || i == all.lastIndex }
        return true
    }

    /** The last half minute and a little: the current speed needs one at least that long ago. */
    fun recent(): List<Sample> = samples.takeLast(RECENT)

    companion object {
        private const val INTERVAL_S = 5.0
        private const val DISTANCE_M = 25.0
        private const val RECENT = 20
        const val MAX_COUNT = 2000
    }
}
