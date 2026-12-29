package app.organicmaps.wear.map

import android.os.Looper
import app.organicmaps.wear.core.WearMapNative
import java.time.Duration
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mockStatic
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import org.robolectric.shadows.ShadowSystemClock

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class CurrentViewTest {
    private val asked = ArrayList<List<Any>>()
    private var answer = longArrayOf(1, 600)
    private val native =
        mockStatic(WearMapNative::class.java) { call ->
            asked += call.arguments.toList()
            answer
        }
    private var due = 0
    private val current = CurrentView { due++ }

    @After
    fun close() = native.close()

    @Test
    fun byThePositionElseTheLastOneElseTheMap() {
        val here = 46.62 to 14.30
        val last = 48.21 to 16.37
        val center = 35.68 to 139.69
        assertEquals(View.DARK, current.at(Appearance.AUTO, null, null))
        current.at(Appearance.AUTO, null, center)
        current.lastPlace = last
        current.at(Appearance.AUTO, null, center)
        current.at(Appearance.AUTO, here, center)
        val nowhere = Double.NaN to Double.NaN
        assertEquals(listOf(nowhere, center, last, here).map { listOf(0, it.first, it.second) }, asked)
    }

    @Test
    fun askedAgainOnceAsTheSunSets() {
        answer = longArrayOf(0, 600)
        current.at(Appearance.AUTO, 46.62 to 14.30, null)
        // Asked anew, as the screen is lit: the earlier check does not come as well.
        pass(300)
        answer = longArrayOf(0, 300)
        current.at(Appearance.AUTO, 46.62 to 14.30, null)
        pass(299)
        assertEquals(0, due)
        pass(3600)
        assertEquals(1, due)
    }

    @Test
    fun aChosenViewIsNotAskedAgain() {
        current.at(Appearance.AUTO, 46.62 to 14.30, null)
        answer = longArrayOf(View.ROADSTER.ordinal.toLong(), 0)
        assertEquals(View.ROADSTER, current.at(Appearance.ROADSTER, 46.62 to 14.30, null))
        pass(24 * 3600)
        assertEquals(0, due)
    }

    @Test
    fun farAwayTheSunIsAskedAnew() {
        assertTrue(current.isOutdated(46.62, 14.30))
        current.lastPlace = 46.62 to 14.30
        current.at(Appearance.AUTO, null, null)
        assertFalse(current.isOutdated(46.9, 14.9))
        assertTrue(current.isOutdated(48.21, 16.37))
    }

    @Test
    fun aChangeSleptThroughIsAskedAtTheNextPosition() {
        current.at(Appearance.AUTO, 46.62 to 14.30, null)
        ShadowSystemClock.simulateDeepSleep(Duration.ofSeconds(599))
        assertFalse(current.isOutdated(46.62, 14.30))
        ShadowSystemClock.simulateDeepSleep(Duration.ofSeconds(1))
        assertEquals(0, due)
        assertTrue(current.isOutdated(46.62, 14.30))
    }

    private fun pass(seconds: Long) = shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(seconds))
}
