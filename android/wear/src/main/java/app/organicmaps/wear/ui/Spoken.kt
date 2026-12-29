package app.organicmaps.wear.ui

import android.content.Context
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.text
import androidx.compose.ui.text.AnnotatedString
import app.organicmaps.wear.R

// What the screen reader says where the screen shows less than it, one rule with watchOS (Spoken.swift): a number with
// what it is and its unit, never a sign by its name.

/** One text, in place of what is inside: its bare numbers and signs. */
internal fun Modifier.told(text: String) = clearAndSetSemantics { contentDescription = text }

/** Of a text alone, inside a button too: the other texts there are read as well. */
internal fun Modifier.said(text: String) = clearAndSetSemantics { this.text = AnnotatedString(text) }

/** [said] for the signs of a shown text. */
@Composable
internal fun Modifier.saidInWords(text: String): Modifier {
    val context = LocalContext.current
    val words = remember(text, context) { signsInWords(text, context::getString) }
    return if (words == text) this else said(words)
}

/** "4.2 km  ↗ 202 m" as "4.2 km, Ascent 202 m". */
internal fun signsInWords(text: String, word: (Int) -> String): String {
    var words =
        HEART.replace(GAPS.replace(text, ", ")) {
            "${word(R.string.watch_heart_rate)} ${it.groupValues[1]} ${word(R.string.watch_beats_per_minute)}"
        }
    words = BEFORE_SIGN.replace(words, ", ")
    for ((sign, name) in SIGNS) words = words.replace("$sign ", word(name) + " ")
    return words
}

/** A name and its value: "Distance 1.2 km". */
internal fun Context.named(name: Int, value: String): String = getString(name) + " " + value

/** What is told of a chart's values: the [most] may be known better than from the drawn line, which is smoothed. */
internal class ChartFigures(values: List<Double>, average: Double? = null, most: Double? = null) {
    val named =
        listOf(
            R.string.watch_average to average,
            R.string.watch_told_minimum to values.minOrNull(),
            R.string.watch_told_maximum to (most ?: values.maxOrNull()),
        )
}

/** A chart in one text, in place of its line: its name, the average where it is told, the least and the most. */
internal fun chartInWords(
    name: String,
    figures: ChartFigures,
    word: (Int) -> String,
    format: (Double) -> String,
): String {
    val told = figures.named.mapNotNull { (figure, value) -> value?.let { word(figure) + " " + format(it) } }
    return (listOf(name) + told).joinToString(", ")
}

/** A bar of progress, which tells nothing by itself: "Downloading 38 %". */
@Composable
internal fun Modifier.toldProgress(name: Int, progress: Float): Modifier =
    told(LocalContext.current.named(name, percentText(progress)))

/** A heart rate with its unit, which the screen leaves to the heart beside it. */
internal fun Context.beats(value: String): String = value + " " + getString(R.string.watch_beats_per_minute)

/** The facts of a place: what it is, how far and how high. */
internal fun Context.placeFacts(types: String?, distance: String?, elevation: Double?): String = listOfNotNull(
    types,
    distance?.let { named(R.string.placepage_distance, it) },
    elevation?.let { named(R.string.watch_elevation, PlaceTexts.altitudeValue(it)) },
).joinToString(", ")

private val HEART = Regex("♥ (\\d+)")

// Between the facts of a line.
private val GAPS = Regex(" [•·] | {2,}")
private val BEFORE_SIGN = Regex("(?<=[^ ,]) (?=[↗↘▲➤] )")
private val SIGNS =
    listOf(
        "↗" to R.string.elevation_profile_ascent,
        "↘" to R.string.elevation_profile_descent,
        "▲" to R.string.watch_elevation,
        "➤" to R.string.placepage_distance,
    )
