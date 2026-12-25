package app.organicmaps.wear.ui

import kotlin.math.hypot
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** The dial's buttons on the round screens, 192 to 240 dp: whole on the screen, a finger's 48 dp for each. */
class SpeedDialTest {
    private val screens = listOf(192f, 204f, 213f, 225f, 240f)

    @Test
    fun everyButtonIsWholeInsideTheRoundScreen() = forAll { screen, places ->
        for (place in places.actions + places.main) {
            assertTrue("$screen", hypot(place.x, place.y) + TARGET / 2 <= screen / 2 + EPS)
        }
    }

    @Test
    fun noTwoButtonsShareWhatAFingerNeeds() = forAll { screen, places ->
        val all = places.actions + places.main
        for ((i, a) in all.withIndex()) {
            for (b in all.drop(i + 1)) assertTrue("$screen", hypot(a.x - b.x, a.y - b.y) >= TARGET - EPS)
        }
    }

    // The clock is 28 dp from the top, within 30 dp of the middle.
    @Test
    fun theClockIsLeftFree() = forAll { screen, places ->
        for (place in places.actions) {
            val isUnder = place.y - TARGET / 2 >= -screen / 2 + 28
            assertTrue("$screen", isUnder || place.x - TARGET / 2 >= 30)
        }
    }

    @Test
    fun theFirstActionIsAtTheTop() {
        val places = SpeedDialPlaces(192f, 3).actions
        assertEquals(places.sortedBy { it.y }, places)
        assertTrue(places.all { it.x > 0 })
    }

    // Three fit beside the main button on the small screen, the fourth is at its left and has no room for a word.
    @Test
    fun theFourthIsAtTheLeftOnTheSmallScreen() {
        val places = SpeedDialPlaces(192f, 4).actions
        assertTrue(places.last().x < 0)
        assertNull(places.last().word)
        places.dropLast(1).forEach { assertNotNull(it.word) }
        assertTrue(SpeedDialPlaces(240f, 4).actions.all { it.x > 0 })
    }

    @Test
    fun wordsAreBesideTheirButtonsOneOverAnother() = forAll { screen, places ->
        // Clear of the button at the left too.
        var highest = (places.actions.filter { it.word == null } + places.main).minOf { it.y } - DISC / 2
        for (place in places.actions.filter { it.word != null }.reversed()) {
            val word = checkNotNull(place.word)
            assertEquals(place.x - TARGET / 2, word.right, EPS)
            assertTrue("$screen", word.bottom < highest)
            assertTrue("$screen", word.bottom >= place.y - DISC / 2 - 1 && word.bottom - LINE < place.y + DISC / 2)
            assertTrue("$screen", word.width >= 80)
            highest = word.bottom - LINE
        }
    }

    private fun forAll(check: (Float, SpeedDialPlaces) -> Unit) {
        for (screen in screens) for (count in 2..4) check(screen, SpeedDialPlaces(screen, count))
    }

    private companion object {
        const val TARGET = 48f
        const val DISC = 42f
        const val LINE = 23f
        const val EPS = 0.01f
    }
}
