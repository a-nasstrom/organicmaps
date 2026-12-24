package app.organicmaps.wear.map

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class FrameWaitTest {
    private val wait = FrameWait()

    @Test
    fun theLastPictureStaysForAMomentAtMost() {
        assertFalse(wait.waits(isTooSmall = false, nowMs = 1000))
        assertTrue(wait.waits(isTooSmall = true, nowMs = 2000))
        assertTrue(wait.waits(isTooSmall = true, nowMs = 3499))
        assertTrue(wait.mayWait(3499))
        assertFalse(wait.mayWait(3500))
        assertFalse(wait.waits(isTooSmall = true, nowMs = 3500))
    }

    @Test
    fun theNextZoomOutWaitsAnew() {
        assertTrue(wait.waits(isTooSmall = true, nowMs = 1000))
        assertFalse(wait.waits(isTooSmall = false, nowMs = 2600))
        assertTrue(wait.mayWait(2600))
        assertTrue(wait.waits(isTooSmall = true, nowMs = 2700))
    }
}
