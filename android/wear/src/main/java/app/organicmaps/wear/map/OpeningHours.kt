package app.organicmaps.wear.map

import app.organicmaps.wear.core.WearMapNative

/** The opening hours of OSM read by the core as the phone's place page reads them (wearable::GetOpeningHoursStatus). */
internal object OpeningHours {
    enum class State { UNKNOWN, OPEN, CLOSED, ALL_DAY }

    /** Open or closed now, and when that changes, in milliseconds; null when not known. */
    data class Status(val state: State, val nextChangeMillis: Long?)

    /** A row of the week: a day, or the following days with the same hours (Sunday 1, as Calendar). */
    data class Row(val firstDay: Int, val lastDay: Int, val allDay: Boolean, val shifts: List<Pair<Int, Int>>)

    private const val MS_PER_S = 1000L

    fun status(hours: String, nowMillis: Long): Status {
        val values = WearMapNative.nativeOpeningHoursStatus(hours, nowMillis / MS_PER_S)
        val next = values[1].takeIf { it > 0 }?.times(MS_PER_S)
        return Status(State.entries[values[0].toInt()], next)
    }

    /** The week from today; empty when open 24/7; null when the hours cannot be listed so. */
    fun week(hours: String, today: Int): List<Row>? = WearMapNative.nativeWeekSchedule(hours, today)?.let(::readWeek)

    /** The rows of nativeWeekSchedule. */
    fun readWeek(values: IntArray): List<Row> {
        val rows = ArrayList<Row>()
        var i = 0
        while (i < values.size) {
            val count = values[i + SHIFTS]
            val shifts = List(count) { values[i + ROW_FIELDS + 2 * it] to values[i + ROW_FIELDS + 2 * it + 1] }
            rows.add(Row(values[i], values[i + 1], values[i + 2] != 0, shifts))
            i += ROW_FIELDS + 2 * count
        }
        return rows
    }

    // First day, last day, all day, the count of shifts; the shifts follow.
    private const val ROW_FIELDS = 4
    private const val SHIFTS = 3
}
