package app.organicmaps.wear.glance

import android.content.Context
import app.organicmaps.wear.R
import app.organicmaps.wear.route.FaceContent
import app.organicmaps.wear.route.WorkoutKind
import app.organicmaps.wear.route.arrivalDayMark
import app.organicmaps.wear.ui.clockText
import app.organicmaps.wear.ui.named
import java.text.DateFormatSymbols
import java.util.Calendar

/** A complication of the map in words: the round ones take [short], the wide one the [title] and the [text]. */
internal data class FaceTexts(
    val icon: Int,
    /** At most the [SHORT_LENGTH] characters a small complication has; empty where the sign tells it. */
    val short: String,
    val title: String?,
    val text: String,
    /** For TalkBack. */
    val description: String,
    /** Of the route, from 0 to 1. */
    val done: Double = 0.0,
    /** For a form that wants a word with its sign. */
    private val word: String = text,
) {
    /** Empty where no word is so short: a cut one tells less than the sign alone. */
    val shortOrWord: String get() = short.ifEmpty { word.takeIf { it.length <= WORD_LENGTH }.orEmpty() }

    companion object {
        const val SHORT_LENGTH = 7

        // Faces write words in capitals, wider than the digits.
        private const val WORD_LENGTH = 6

        fun of(
            content: FaceContent,
            context: Context,
            nowMillis: Long,
            clock: (Long) -> String = { clockText(context, it) },
        ): FaceTexts = when (content) {
            is FaceContent.Rest -> context.getString(R.string.map).let {
                FaceTexts(R.drawable.ic_map, "", null, it, it)
            }

            is FaceContent.Recording -> {
                val word = context.getString(WorkoutKind.entries.first { it.type == content.type }.title)
                context.getString(R.string.watch_workout).let {
                    FaceTexts(content.type.icon, "", null, it, it, word = word)
                }
            }

            is FaceContent.Route -> route(content, context, nowMillis, clock)
        }

        private fun route(
            content: FaceContent.Route,
            context: Context,
            nowMillis: Long,
            clock: (Long) -> String,
        ): FaceTexts {
            fun texts(icon: Int, short: String, text: String, words: String) = FaceTexts(
                icon,
                short,
                title = content.name.ifEmpty { null },
                text,
                description = listOf(content.name, words).filter(String::isNotEmpty).joinToString(),
                content.done,
            )
            if (content.isPaused) {
                return context.getString(R.string.watch_paused).let { texts(R.drawable.ic_pause, "", it, it) }
            }
            val time = clock(content.arrivalMillis)
            val dayMark = arrivalDayMark(nowMillis, content.arrivalMillis).trim()
            val text = if (dayMark.isEmpty()) time else weekday(content.arrivalMillis) + " " + time
            return texts(R.drawable.ic_route_finish, time + dayMark, text, context.named(R.string.watch_arrival, text))
        }

        private fun weekday(millis: Long): String {
            val day = Calendar.getInstance().apply { timeInMillis = millis }.get(Calendar.DAY_OF_WEEK)
            return DateFormatSymbols.getInstance().shortWeekdays[day]
        }
    }
}
