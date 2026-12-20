package app.organicmaps.sdk.wear.gms

import android.os.Looper
import app.organicmaps.wear.protocol.WearNavigationData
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
    fun theWatchsStopEndsItsNavigationOnTheMainThreadThenAnswers() {
        var stoppedOnMain = false
        val answer =
            WatchRequestService.stopNavigation(WearNavigationData.stopRequest(NAVIGATION), {
                stoppedOnMain = Looper.myLooper() == Looper.getMainLooper()
            }) { NAVIGATION }
        assertFalse(answer.isComplete)
        shadowOf(Looper.getMainLooper()).idle()
        assertTrue(stoppedOnMain)
        assertTrue(answer.isSuccessful)
        assertEquals(0, answer.result.size)
    }

    @Test
    fun aNavigationStartedMeanwhileIsLeft() {
        var stops = 0
        val answer =
            WatchRequestService.stopNavigation(WearNavigationData.stopRequest(NAVIGATION), { ++stops }) {
                NAVIGATION + 1
            }
        shadowOf(Looper.getMainLooper()).idle()
        assertEquals(0, stops)
        assertTrue(answer.isSuccessful)
    }

    @Test
    fun withoutTheAppOrANavigationTheWatchIsToldItFailed() {
        val request = WearNavigationData.stopRequest(NAVIGATION)
        assertFalse(WatchRequestService.stopNavigation(request, null) { 0L }.isSuccessful)
        assertFalse(WatchRequestService.stopNavigation(ByteArray(0), {}) { NAVIGATION }.isSuccessful)
    }

    private companion object {
        const val NAVIGATION = 1_734_700_000_000L
    }
}
