package app.organicmaps.wear.protocol

/** A workout done on the watch, for the phone's health data. Times in milliseconds since 1970. */
data class WearWorkout(
    val startMillis: Long,
    val endMillis: Long,
    val activity: WearActivity,
    val title: String,
    val meters: Double,
    val ascent: Double? = null,
    /** With what the body burns at rest. */
    val kcal: Double? = null,
    val steps: Long? = null,
    val route: List<Position> = emptyList(),
    val heartRates: List<HeartRate> = emptyList(),
    /** When the user stood, from and to. */
    val pauses: List<Pair<Long, Long>> = emptyList(),
) {
    data class Position(val millis: Long, val lat: Double, val lon: Double, val altitude: Double?)

    data class HeartRate(val millis: Long, val beatsPerMinute: Int)
}

/** In the order of the wire: new ones go to the end. */
enum class WearActivity { WALKING, HIKING, BIKING }
