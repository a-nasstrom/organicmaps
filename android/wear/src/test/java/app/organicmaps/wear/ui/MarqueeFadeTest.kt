package app.organicmaps.wear.ui

import org.junit.Assert.assertEquals
import org.junit.Test

class MarqueeFadeTest {
    @Test
    fun rimComesInTowardTheTopAndTheBottom() {
        assertEquals(0f, rimInset(y = 100f, diameter = 200f), EPS)
        assertEquals(20f, rimInset(y = 40f, diameter = 200f), EPS)
        assertEquals(20f, rimInset(y = 160f, diameter = 200f), EPS)
        assertEquals(100f, rimInset(y = 0f, diameter = 200f), EPS)
    }

    @Test
    fun lineBeyondTheScreenHasNoRoom() {
        assertEquals(100f, rimInset(y = -10f, diameter = 200f), EPS)
        assertEquals(100f, rimInset(y = 210f, diameter = 200f), EPS)
    }

    private companion object {
        const val EPS = 0.01f
    }
}
