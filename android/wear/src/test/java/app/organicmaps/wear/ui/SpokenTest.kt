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
            R.string.watch_beats_per_minute -> "beats per minute"
            else -> error("Unknown word")
        }
    }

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
    fun textWithoutSignsIsAsItIs() {
        for (text in listOf("", "Klagenfurt am Wörthersee", "Bakery, 24/7", "13.5 km/h", "U1–U2")) {
            assertEquals(text, words(text))
        }
        assertEquals("Round trip, 3", words("Round trip · 3"))
    }
}
