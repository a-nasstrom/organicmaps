package app.organicmaps.wear.ui

import android.content.Context
import android.text.format.DateFormat
import android.text.format.DateUtils
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.OpeningHours
import app.organicmaps.wear.route.arrivalDayMark
import java.text.DateFormatSymbols
import java.util.Calendar
import java.util.Date

/** The texts of a place, as the watchOS app's PlaceScreen writes them. */
internal object PlaceTexts {
    /** Open or closed now in the phone's words, whether that is good, and when that changes when it is soon. */
    data class Status(val state: String, val isOpen: Boolean, val details: String?)

    private const val MS_PER_MINUTE = 60_000L
    private const val MINUTES_PER_HOUR = 60
    private const val SOON_MINUTES = 3 * 60
    private const val DAY_MINUTES = 24 * 60
    private const val WEEK_MINUTES = 7 * DAY_MINUTES
    private const val SEPARATOR = " • "

    /** The height above the sea, as on the phone's place page. */
    fun altitude(meters: Double): String = "▲ " + WearMapNative.nativeFormatAltitude(meters)

    /** A height or a climb in the units of the settings. */
    fun altitudeValue(meters: Double): String = WearMapNative.nativeFormatAltitude(meters)

    /** "9:45", "9:45 +1" on the next day. */
    fun arrival(context: Context, now: Long, arrival: Long): String = WearMapNative.nativeKeepSign(
        DateFormat.getTimeFormat(context).format(Date(arrival)) + arrivalDayMark(now, arrival),
    )

    fun distance(meters: Double): String = WearMapNative.nativeFormatDistance(meters)

    /** As the phone's place page shows the hours now; null when they cannot be read now. */
    fun status(context: Context, hours: String, nowMillis: Long): Status? {
        val status = OpeningHours.status(hours, nowMillis)
        val next = status.nextChangeMillis
        return when (status.state) {
            OpeningHours.State.ALL_DAY -> Status(context.getString(R.string.twentyfour_seven), true, null)

            OpeningHours.State.OPEN -> Status(
                context.getString(R.string.editor_time_open),
                true,
                next?.let {
                    closes(context, it, nowMillis)
                },
            )

            OpeningHours.State.CLOSED -> Status(
                context.getString(R.string.closed_now),
                false,
                next?.let {
                    opens(context, it, nowMillis)
                },
            )

            OpeningHours.State.UNKNOWN -> null
        }
    }

    private fun closes(context: Context, next: Long, now: Long): String? {
        val minutes = ((next - now) / MS_PER_MINUTE).toInt()
        val time = time(context, next)
        return when {
            minutes < SOON_MINUTES -> context.getString(R.string.closes_in, interval(context, minutes)) + SEPARATOR +
                time

            minutes < DAY_MINUTES -> context.getString(R.string.closes_at, time)

            else -> null
        }
    }

    private fun opens(context: Context, next: Long, now: Long): String? {
        val minutes = ((next - now) / MS_PER_MINUTE).toInt()
        val time = time(context, next)
        return when {
            minutes < SOON_MINUTES -> context.getString(R.string.opens_in, interval(context, minutes)) + SEPARATOR +
                time

            DateUtils.isToday(next) -> context.getString(R.string.opens_at, time)

            minutes < DAY_MINUTES -> context.getString(R.string.opens_tomorrow_at, time)

            minutes < WEEK_MINUTES -> {
                val day = Calendar.getInstance().apply { timeInMillis = next }.get(Calendar.DAY_OF_WEEK)
                context.getString(R.string.opens_dayoftheweek_at, DateFormatSymbols.getInstance().weekdays[day], time)
            }

            else -> null
        }
    }

    /** "1 h 20 min", "45 min". */
    fun interval(context: Context, minutes: Int): String {
        val hours =
            if (minutes >=
                MINUTES_PER_HOUR
            ) {
                "${minutes / MINUTES_PER_HOUR} ${context.getString(R.string.hour)} "
            } else {
                ""
            }
        return hours + "${minutes % MINUTES_PER_HOUR} ${context.getString(R.string.minute)}"
    }

    /** "Mon" or "Mon-Thu". */
    fun days(row: OpeningHours.Row): String {
        val names = DateFormatSymbols.getInstance().shortWeekdays
        val first = names[row.firstDay]
        return if (row.firstDay == row.lastDay) first else "$first-${names[row.lastDay]}"
    }

    /** The shifts one per line, "All day", or "Closed". */
    fun hours(context: Context, row: OpeningHours.Row): String {
        if (row.allDay) return context.getString(R.string.editor_time_allday)
        if (row.shifts.isEmpty()) return context.getString(R.string.closed)
        return row.shifts.joinToString("\n") { (from, to) ->
            "${minutesTime(context, from)}—${minutesTime(context, to)}"
        }
    }

    private fun minutesTime(context: Context, minutes: Int): String {
        val calendar = Calendar.getInstance()
        calendar.set(Calendar.HOUR_OF_DAY, minutes / MINUTES_PER_HOUR % 24)
        calendar.set(Calendar.MINUTE, minutes % MINUTES_PER_HOUR)
        return DateFormat.getTimeFormat(context).format(calendar.time)
    }

    private fun time(context: Context, millis: Long): String = DateFormat.getTimeFormat(context).format(Date(millis))

    /** The watch has no HTML view: paragraphs and line breaks stay, the markup goes (PlaceScreen.plainText). */
    fun plainText(html: String): String {
        if (html.isEmpty()) return ""
        var text = html.replace(Regex("<br\\s*/?>|</p>|</li>|</h\\d>", RegexOption.IGNORE_CASE), "\n")
        text = text.replace(Regex("<[^>]+>"), "")
        val entities =
            mapOf(
                "&nbsp;" to " ",
                "&amp;" to "&",
                "&quot;" to "\"",
                "&#39;" to "'",
                "&apos;" to "'",
                "&lt;" to "<",
                "&gt;" to ">",
            )
        for ((entity, character) in entities) text = text.replace(entity, character)
        text = text.replace(Regex("\n\\s*\n+"), "\n")
        return text.trim()
    }
}
