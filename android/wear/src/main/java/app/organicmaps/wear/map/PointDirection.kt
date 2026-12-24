package app.organicmaps.wear.map

import app.organicmaps.wear.core.WearMapNative

/**
 * The direction to a chosen point, with a recording or without one, never together with a guided route
 * (wearable::PointDirection): [saved] is what [save] gave before the restart, or empty.
 */
internal class PointDirection(saved: String) {
    private val direction = WearMapNative.nativeDirectionCreate(saved)

    /** Latitude and longitude, null without one. */
    val target: Pair<Double, Double>?
        get() = WearMapNative.nativeDirectionTarget(direction).takeIf { it.isNotEmpty() }?.let { it[0] to it[1] }

    /** May be empty. */
    val name: String get() = WearMapNative.nativeDirectionName(direction)

    fun set(lat: Double, lon: Double, name: String) = WearMapNative.nativeDirectionSet(direction, lat, lon, name)

    fun clear() = WearMapNative.nativeDirectionClear(direction)

    /** To be kept after [set], [clear] and once the point is reached. */
    fun save(): String = WearMapNative.nativeDirectionSave(direction)

    /** Whether the point is reached: true once for a target, to tell it with one tap. It stays until it is cleared. */
    fun onPosition(lat: Double, lon: Double): Boolean = WearMapNative.nativeDirectionOnPosition(direction, lat, lon)

    /** From the position, in the user's units. */
    fun distance(lat: Double, lon: Double): String = WearMapNative.nativeDirectionDistance(direction, lat, lon)
}

/** The middles of what is drawn, pixels of the screen; null for what is not shown (wearable::DirectionMarks). */
internal data class DirectionMarks(
    val target: Pair<Float, Float>?,
    val edge: Pair<Float, Float>?,
    /** Of the edge mark, degrees clockwise from the screen's top. */
    val angle: Float,
    /** Of the distance. */
    val text: Pair<Float, Float>?,
) {
    companion object {
        fun read(values: DoubleArray): DirectionMarks {
            // Whether it is shown, x, y.
            fun point(at: Int) = if (values[at] == 0.0) null else values[at + 1].toFloat() to values[at + 2].toFloat()
            return DirectionMarks(target = point(0), edge = point(3), angle = values[9].toFloat(), text = point(6))
        }
    }
}
