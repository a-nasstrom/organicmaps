package app.organicmaps.wear.ui

import app.organicmaps.wear.R
import org.junit.Assert.assertEquals
import org.junit.Test

class SpokenTest {
    private fun words(text: String) = signsInWords(text) {
        when (it) {
            R.string.elevation_profile_ascent -> "Ascent"
            R.string.elevation_profile_descent -> "Descent"
            R.string.watch_elevation -> "Elevation"
            R.string.placepage_distance -> "Distance"
            R.string.watch_heart_rate -> "Heart rate"
            else -> word(it)
        }
    }

    private fun word(name: Int) = when (name) {
        R.string.watch_beats_per_minute -> "beats per minute"
        R.string.watch_average -> "Avg."
        R.string.watch_told_minimum -> "Minimum"
        R.string.watch_told_maximum -> "Maximum"
        else -> error("Unknown word")
    }

    private fun chart(name: String, values: List<Double>, average: Double? = null, most: Double? = null) =
        chartInWords(name, ChartFigures(values, average, most), ::word) { "${it.toInt()} m" }

    @Test
    fun signsAreNamed() {
        assertEquals("4.2 km, Ascent 202 m", words("4.2 km  ↗ 202 m"))
        assertEquals("4.2 km, Ascent 202 m, Descent 98 m", words("4.2 km  ↗ 202 m  ↘ 98 m"))
        assertEquals("Ascent 202 m, Descent 98 m", words("↗ 202 m ↘ 98 m"))
        assertEquals("Elevation 526 m, 2.1 km", words("▲ 526 m • 2.1 km"))
        assertEquals("Distance 300 m", words("➤ 300 m"))
    }

    @Test
    fun heartRateHasItsUnit() {
        assertEquals("26 Dec, 5.1 km, 45 min, Heart rate 95 beats per minute", words("26 Dec • 5.1 km • 45 min • ♥ 95"))
    }

    @Test
    fun aChartIsItsNameItsLeastAndItsMost() {
        assertEquals("Elevation, Minimum 526 m, Maximum 610 m", chart("Elevation", listOf(540.0, 526.0, 610.0, 580.0)))
        // The most of the readings, not of the smoothed line.
        assertEquals("Heart, Avg. 5 m, Minimum 3 m, Maximum 9 m", chart("Heart", listOf(3.0, 7.0), 5.0, most = 9.0))
        // Nothing yet.
        assertEquals("Speed", chart("Speed", emptyList()))
    }

    @Test
    fun textWithoutSignsIsAsItIs() {
        for (text in listOf("", "Klagenfurt am Wörthersee", "Bakery, 24/7", "13.5 km/h", "U1–U2")) {
            assertEquals(text, words(text))
        }
        assertEquals("Round trip, 3", words("Round trip • 3"))
    }
}
