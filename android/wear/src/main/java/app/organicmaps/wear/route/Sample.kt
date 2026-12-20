package app.organicmaps.wear.route

/** The workout at a moment, as the core samples it: the moving time and the way since its start, what was measured. */
internal data class Sample(
    val seconds: Double,
    val meters: Double,
    val altitude: Double?,
    val heartRate: Double?,
    /** When it was, since 1970; not kept with the workout. */
    val millis: Long = 0,
)
