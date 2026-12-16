package app.organicmaps.wear.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class MainActionsTest {
    @Test
    fun theTopmostOnTheScreenIsDone() {
        val done = ArrayList<String>()
        val actions = MainActions()
        assertFalse(actions.perform())
        val map = { done += "map" }
        val place = { done += "place" }
        actions.add(map)
        actions.add(place)
        assertTrue(actions.perform())
        // The card is closed.
        actions.remove(place)
        assertTrue(actions.perform())
        assertEquals(listOf("place", "map"), done)
        actions.remove(map)
        assertFalse(actions.perform())
    }
}
