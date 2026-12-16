package app.organicmaps.wear.core

/** The metric pages of a workout and its live values (wearable::workout_metrics). */
internal object MetricsNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** "0,1,2,3;8,9": the pages kept, or the kind's own for an empty or a broken text; the kind's ordinal. */
    @JvmStatic
    external fun nativePages(kept: String, kind: Int, navigating: Boolean): String

    @JvmStatic
    external fun nativeChoices(kind: Int, navigating: Boolean): IntArray

    /** Meters per second over the last half minute, negative when not known. */
    @JvmStatic
    external fun nativeCurrentSpeed(times: DoubleArray, distances: DoubleArray): Double

    /** The ascent and the descent; NaN for a height not known. */
    @JvmStatic
    external fun nativeClimbs(altitudes: DoubleArray): DoubleArray?

    /** The summary of the samples, whose unknown values are NaN; see WorkoutAnalysis.read for the layout. */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeAnalysis(
        times: DoubleArray,
        distances: DoubleArray,
        altitudes: DoubleArray,
        heartRates: DoubleArray,
        unitMeters: Double,
        maxHeartRate: Double,
    ): DoubleArray

    /** 1 to 5, 0 below the first. */
    @JvmStatic
    external fun nativeZone(heartRate: Double, maxHeartRate: Double): Int
}
