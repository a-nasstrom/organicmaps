package app.organicmaps.wear.route

import java.time.Duration
import java.util.concurrent.TimeUnit
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.shadows.ShadowLooper
import org.robolectric.shadows.ShadowSystemClock

/** Review 9 P1-5: Go with an old position waits, tells it, asks for a fresh one, and can be cancelled. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class PositionWaitTest {
    private val asked = mutableListOf<Boolean>()
    private var expired = 0
    private val wait = PositionWait(asked::add) { expired++ }

    @Test
    fun asksForAPositionWhileItWaits() {
        wait.begin(isAfterGo = true)
        // An old position came: still waiting, asked for once.
        wait.begin(isAfterGo = true)
        assertTrue(wait.isWaiting)
        assertTrue(wait.isAfterGo)
        assertEquals(listOf(true), asked)
        wait.end()
        wait.end()
        assertFalse(wait.isWaiting)
        assertEquals(listOf(true, false), asked)
        ShadowLooper.idleMainLooper(PositionWait.WAIT_MS, TimeUnit.MILLISECONDS)
        assertEquals(0, expired)
    }

    @Test
    fun aStartAskedForDoesNotComeLongAfter() {
        wait.begin(isAfterGo = true)
        ShadowLooper.idleMainLooper(PositionWait.WAIT_MS - 1, TimeUnit.MILLISECONDS)
        assertTrue(wait.isWaiting)
        assertEquals(0, expired)
        ShadowLooper.idleMainLooper(1, TimeUnit.MILLISECONDS)
        assertFalse(wait.isWaiting)
        assertEquals(listOf(true, false), asked)
        // The user is told so.
        assertEquals(1, expired)
    }

    // Cancelled and asked for again, the first wait's end does not cut the second.
    @Test
    fun aNewWaitIsWhole() {
        wait.begin(isAfterGo = true)
        ShadowLooper.idleMainLooper(PositionWait.WAIT_MS / 2, TimeUnit.MILLISECONDS)
        wait.end()
        wait.begin(isAfterGo = true)
        ShadowLooper.idleMainLooper(PositionWait.WAIT_MS - 1, TimeUnit.MILLISECONDS)
        assertTrue(wait.isWaiting)
    }

    @Test
    fun aRecoveredRouteWaitsOn() {
        wait.begin(isAfterGo = false)
        ShadowLooper.idleMainLooper(PositionWait.WAIT_MS * 10, TimeUnit.MILLISECONDS)
        assertTrue(wait.isStillWaiting())
        assertFalse(wait.isAfterGo)
    }

    // Review 9: asleep, the handler's clock stands and the time does not: the first position after it starts nothing.
    @Test
    fun theWatchesSleepCounts() {
        wait.begin(isAfterGo = true)
        ShadowSystemClock.simulateDeepSleep(Duration.ofMillis(PositionWait.WAIT_MS - 1))
        assertTrue(wait.isStillWaiting())
        ShadowSystemClock.simulateDeepSleep(Duration.ofMillis(1))
        assertFalse(wait.isStillWaiting())
        assertEquals(listOf(true, false), asked)
    }
}
