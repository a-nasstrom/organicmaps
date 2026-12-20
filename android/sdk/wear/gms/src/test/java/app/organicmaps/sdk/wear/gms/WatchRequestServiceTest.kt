package app.organicmaps.sdk.wear.gms

import android.os.Looper
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import org.robolectric.annotation.LooperMode

@RunWith(RobolectricTestRunner::class)
@LooperMode(LooperMode.Mode.PAUSED)
@Config(sdk = [35], manifest = Config.NONE)
class WatchRequestServiceTest {
    @Test
    fun theWatchsStopEndsTheNavigationOnTheMainThreadThenAnswers() {
        var stoppedOnMain = false
        val answer =
            WatchRequestService.stopNavigation {
                stoppedOnMain = Looper.myLooper() == Looper.getMainLooper()
            }
        assertFalse(answer.isComplete)
        shadowOf(Looper.getMainLooper()).idle()
        assertTrue(stoppedOnMain)
        assertTrue(answer.isSuccessful)
        assertEquals(0, answer.result.size)
    }

    @Test
    fun withoutTheAppTheWatchIsToldItFailed() {
        val answer = WatchRequestService.stopNavigation(null)
        assertTrue(answer.isComplete)
        assertFalse(answer.isSuccessful)
    }
}
