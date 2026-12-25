package app.organicmaps.wear.map

import android.content.SharedPreferences
import app.organicmaps.wear.core.WearMapNative

/**
 * The direction to a chosen point, with a recording or without one, never together with a guided route
 * (wearable::PointDirection): kept in [prefs] through a restart of the app, as a recording is.
 */
internal class PointDirection(private val prefs: SharedPreferences) : DirectionTarget {
    private val direction = WearMapNative.nativeDirectionCreate(prefs.getString(KEY, null).orEmpty())

    override val target: Pair<Double, Double>?
        get() = WearMapNative.nativeDirectionTarget(direction).takeIf { it.isNotEmpty() }?.let { it[0] to it[1] }

    override fun set(lat: Double, lon: Double, name: String) {
        WearMapNative.nativeDirectionSet(direction, lat, lon, name)
        save()
    }

    override fun clear() {
        WearMapNative.nativeDirectionClear(direction)
        save()
    }

    override fun isReached(lat: Double, lon: Double): Boolean {
        val isReached = WearMapNative.nativeDirectionOnPosition(direction, lat, lon)
        if (isReached) save()
        return isReached
    }

    override fun distance(lat: Double, lon: Double): String = WearMapNative.nativeDirectionDistance(direction, lat, lon)

    private fun save() = prefs.edit().putString(KEY, WearMapNative.nativeDirectionSave(direction)).apply()

    private companion object {
        const val KEY = "saved"
    }
}

/** The point as the screens know it (ui/DirectionState.kt). */
internal interface DirectionTarget {
    /** Latitude and longitude, null without one. */
    val target: Pair<Double, Double>?

    /** The [name] may be empty. */
    fun set(lat: Double, lon: Double, name: String)

    fun clear()

    /** The user is there now: true once for a target, which stays until it is cleared. */
    fun isReached(lat: Double, lon: Double): Boolean

    /** From the position, in the user's units. */
    fun distance(lat: Double, lon: Double): String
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
