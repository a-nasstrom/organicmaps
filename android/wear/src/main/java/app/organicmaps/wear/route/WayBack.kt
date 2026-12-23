package app.organicmaps.wear.route

import app.organicmaps.wear.core.SessionNative

/** What Back offers (wearable::BackChoice): to a mark by its number or, 0, to the outing's start, and how. */
internal data class BackChoice(val mark: Int, val isByTrack: Boolean) {
    companion object {
        /** The layout of SessionNative.nativeBackChoices. */
        fun readAll(values: DoubleArray): List<BackChoice> = List(values.size / SessionNative.BACK_CHOICE_SIZE) { i ->
            val at = i * SessionNative.BACK_CHOICE_SIZE
            BackChoice(values[at].toInt(), isByTrack = values[at + 1].toInt() == SessionNative.BACK_BY_TRACK)
        }
    }
}

/** Where Back leads by, the user's setting (wearable::BackSetting order). */
internal enum class BackSetting { TRACK, SHORTEST, ASK }

/**
 * A way back (wearable::WayBack): to [lat] and [lon] along [line], latitude and longitude pairs, the way to the points
 * at [breaks] not known; no line by the shortest way, the router then goes to the target.
 */
internal class WayBack(val lat: Double, val lon: Double, val line: FloatArray, val breaks: IntArray) {
    companion object {
        /** The layout of SessionNative.WayBack; null for none. */
        fun read(values: FloatArray): WayBack? {
            if (values.isEmpty()) return null
            val line = SessionNative.WayBack.BREAKS + values[SessionNative.WayBack.BREAK_COUNT].toInt()
            return WayBack(
                lat = values[SessionNative.WayBack.TARGET_LAT].toDouble(),
                lon = values[SessionNative.WayBack.TARGET_LON].toDouble(),
                line = values.copyOfRange(line, values.size),
                breaks = IntArray(line - SessionNative.WayBack.BREAKS) {
                    values[SessionNative.WayBack.BREAKS + it].toInt()
                },
            )
        }
    }
}
