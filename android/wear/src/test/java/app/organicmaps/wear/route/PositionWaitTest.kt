package app.organicmaps.wear.route

import java.util.concurrent.TimeUnit
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.shadows.ShadowLooper

/** Review 9 P1-5: Go with an old position waits, tells it, asks for a fresh one, and can be cancelled. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class PositionWaitTest {
    private val asked = mutableListOf<Boolean>()
    private val wait = PositionWait(asked::add)

    @Test
    fun asksForAPositionWhileItWaits() {
        wait.begin(expires = true)
        // An old position came: still waiting, asked for once.
        wait.begin(expires = true)
        assertTrue(wait.isWaiting)
        assertEquals(listOf(true), asked)
        wait.end()
        wait.end()
        assertFalse(wait.isWaiting)
        assertEquals(listOf(true, false), asked)
    }

    @Test
    fun aStartAskedForDoesNotComeLongAfter() {
        wait.begin(expires = true)
        ShadowLooper.idleMainLooper(PositionWait.WAIT_MS - 1, TimeUnit.MILLISECONDS)
        assertTrue(wait.isWaiting)
        ShadowLooper.idleMainLooper(1, TimeUnit.MILLISECONDS)
        assertFalse(wait.isWaiting)
        assertEquals(listOf(true, false), asked)
    }

    // Cancelled and asked for again, the first wait's end does not cut the second.
    @Test
    fun aNewWaitIsWhole() {
        wait.begin(expires = true)
        ShadowLooper.idleMainLooper(PositionWait.WAIT_MS / 2, TimeUnit.MILLISECONDS)
        wait.end()
        wait.begin(expires = true)
        ShadowLooper.idleMainLooper(PositionWait.WAIT_MS - 1, TimeUnit.MILLISECONDS)
        assertTrue(wait.isWaiting)
    }

    @Test
    fun aRecoveredRouteWaitsOn() {
        wait.begin(expires = false)
        ShadowLooper.idleMainLooper(PositionWait.WAIT_MS * 10, TimeUnit.MILLISECONDS)
        assertTrue(wait.isWaiting)
    }
}
