package app.organicmaps.wear.glance

import android.content.Context
import app.organicmaps.wear.R
import app.organicmaps.wear.route.FaceContent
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
    /** For a form that wants a word with its sign: the first short enough. */
    private val words: List<String> = listOf(text),
) {
    /** Empty where no word is so short: a cut one tells less than the sign alone. */
    val shortOrWord: String get() = short.ifEmpty { words.find { it.length <= WORD_LENGTH }.orEmpty() }

    companion object {
        const val SHORT_LENGTH = 7

        // Faces write words in capitals, wider than the digits.
        private const val WORD_LENGTH = 6

        // The sign known from cameras, the same in all languages: not a string to translate.
        private const val RECORDING = "REC"

        fun of(
            content: FaceContent,
            context: Context,
            nowMillis: Long,
            clock: (Long) -> String = { clockText(context, it) },
        ): FaceTexts = when (content) {
            is FaceContent.Rest -> context.getString(R.string.map).let {
                FaceTexts(R.drawable.ic_map, "", null, it, it)
            }

            is FaceContent.Recording -> context.getString(R.string.watch_workout).let {
                FaceTexts(content.type.icon, "", null, it, it, words = listOf(RECORDING))
            }

            is FaceContent.Route -> route(content, context, nowMillis, clock)
        }

        private fun route(
            content: FaceContent.Route,
            context: Context,
            nowMillis: Long,
            clock: (Long) -> String,
        ): FaceTexts {
            fun texts(icon: Int, short: String, text: String, told: String) = FaceTexts(
                icon,
                short,
                title = content.name.ifEmpty { null },
                text,
                description = listOf(content.name, told).filter(String::isNotEmpty).joinToString(),
                content.done,
            )
            if (content.isPaused) {
                val paused = context.getString(R.string.watch_paused)
                return texts(R.drawable.ic_pause, "", paused, paused)
                    .copy(words = listOf(paused, context.getString(R.string.watch_pause)))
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
