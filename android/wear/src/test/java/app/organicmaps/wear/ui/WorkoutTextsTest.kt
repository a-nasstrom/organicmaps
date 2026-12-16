package app.organicmaps.wear.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class WorkoutTextsTest {
    @Test
    fun elapsedTime() {
        assertEquals("0:00", WorkoutTexts.elapsed(0.4))
        assertEquals("5:07", WorkoutTexts.elapsed(307.9))
        assertEquals("1:05:07", WorkoutTexts.elapsed(3907.0))
    }

    @Test
    fun paceOfAKilometerAndOfAMile() {
        assertEquals(720, WorkoutTexts.paceSeconds(1000 / 720.0, imperial = false))
        assertEquals(1159, WorkoutTexts.paceSeconds(1000 / 720.0, imperial = true))
        // Standing has no pace.
        assertNull(WorkoutTexts.paceSeconds(0.0, imperial = false))
        assertNull(WorkoutTexts.paceSeconds(0.1, imperial = false))
    }
}
