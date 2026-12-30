package app.organicmaps.wear.route

import android.content.Context
import app.organicmaps.wear.core.WearMapNative

/** What round trip was asked for the last time; the length in the units of the settings. */
internal data class LoopSettings(
    val type: RouteType = RouteType.PEDESTRIAN,
    val length: Int = 10,
    val climb: LoopClimb = LoopClimb.ANY,
    val surface: LoopSurface = LoopSurface.ANY,
    /** An eighth of the compass from the north clockwise, negative for any direction. */
    val side: Int = -1,
) {
    /** Those to choose from. */
    val lengths: List<Int> get() = WearMapNative.nativeLoopLengths(type == RouteType.BICYCLE).toList()

    /** With a length of the way of travel. */
    fun by(newType: RouteType) =
        copy(type = newType, length = WearMapNative.nativeLoopLength(newType == RouteType.BICYCLE, length))

    fun save(context: Context) = prefs(context)
        .edit()
        .putInt(TYPE, type.code)
        .putInt(LENGTH, length)
        .putInt(CLIMB, climb.ordinal)
        .putInt(SURFACE, surface.ordinal)
        .putInt(SIDE, side)
        .apply()

    companion object {
        private const val TYPE = "type"
        private const val LENGTH = "length"
        private const val CLIMB = "climb"
        private const val SURFACE = "surface"
        private const val SIDE = "direction"

        private fun prefs(context: Context) = context.getSharedPreferences("loop", Context.MODE_PRIVATE)

        fun load(context: Context): LoopSettings {
            val prefs = prefs(context)
            val defaults = LoopSettings()
            return LoopSettings(
                length = prefs.getInt(LENGTH, defaults.length),
                climb = LoopClimb.entries[prefs.getInt(CLIMB, defaults.climb.ordinal)],
                surface = LoopSurface.entries[prefs.getInt(SURFACE, defaults.surface.ordinal)],
                side = prefs.getInt(SIDE, defaults.side),
            ).by(RouteType.of(prefs.getInt(TYPE, defaults.type.code)) ?: defaults.type)
        }
    }
}
