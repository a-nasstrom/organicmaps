package app.organicmaps.wear.route

import android.content.Context

/** What round trip was asked for the last time; the length in the units of the settings. */
internal data class LoopSettings(
    val type: RouteType = RouteType.PEDESTRIAN,
    val length: Int = 10,
    /** 0 for any difficulty, else 1 (easy) to 5. */
    val grade: Int = 3,
    /** An eighth of the compass from the north clockwise, negative for any direction. */
    val direction: Int = -1,
) {
    private val lengths: IntRange get() = if (type == RouteType.BICYCLE) 5..200 else 1..60

    /** Within the lengths of the way of travel. */
    fun by(newType: RouteType) = copy(type = newType).let { it.copy(length = it.length.coerceIn(it.lengths)) }

    fun longer(by: Int): LoopSettings {
        val step = if (type == RouteType.BICYCLE) BICYCLE_STEP else 1
        return copy(length = (length + by * step).coerceIn(lengths))
    }

    fun harder(by: Int) = copy(grade = (grade + by).coerceIn(0, HARDEST))

    /** Any, then around the compass. */
    fun turned(by: Int) = copy(direction = (direction + 1 + by).mod(DIRECTIONS + 1) - 1)

    fun save(context: Context) = prefs(context)
        .edit()
        .putInt(TYPE, type.code)
        .putInt(LENGTH, length)
        .putInt(GRADE, grade)
        .putInt(DIRECTION, direction)
        .apply()

    companion object {
        const val HARDEST = 5
        private const val DIRECTIONS = 8
        private const val BICYCLE_STEP = 5
        private const val TYPE = "type"
        private const val LENGTH = "length"
        private const val GRADE = "grade"
        private const val DIRECTION = "direction"

        private fun prefs(context: Context) = context.getSharedPreferences("loop", Context.MODE_PRIVATE)

        fun load(context: Context): LoopSettings {
            val prefs = prefs(context)
            val defaults = LoopSettings()
            return LoopSettings(
                length = prefs.getInt(LENGTH, defaults.length),
                grade = prefs.getInt(GRADE, defaults.grade),
                direction = prefs.getInt(DIRECTION, defaults.direction),
            ).by(RouteType.of(prefs.getInt(TYPE, defaults.type.code)) ?: defaults.type)
        }
    }
}
