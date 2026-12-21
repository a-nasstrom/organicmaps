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
            WatchRequestService.stopNavigation(stop(), {
                stoppedOnMain = Looper.myLooper() == Looper.getMainLooper()
            }, { SENT_AT + 2_000 }) { NAVIGATION }
        assertFalse(answer.isComplete)
        shadowOf(Looper.getMainLooper()).idle()
        assertTrue(stoppedOnMain)
        assertTrue(answer.isSuccessful)
        assertEquals(0, answer.result.size)
    }

    @Test
    fun aNavigationStartedMeanwhileIsLeft() {
        var stops = 0
        val answer = WatchRequestService.stopNavigation(stop(), { ++stops }, { SENT_AT }) { NAVIGATION + 1 }
        shadowOf(Looper.getMainLooper()).idle()
        assertEquals(0, stops)
        assertTrue(answer.isSuccessful)
    }

    @Test
    fun aStopThatCameTooLateIsDropped() {
        var stops = 0
        // Past the phone's limit, still within the watch's wait: the watch says it failed, so the phone must not stop.
        assertTrue(WearNavigationData.STOP_ACCEPT_MS < WearNavigationData.STOP_WAIT_MS)
        val late = SENT_AT + WearNavigationData.STOP_ACCEPT_MS + 1
        val answer = WatchRequestService.stopNavigation(stop(), { ++stops }, { late }) { NAVIGATION }
        shadowOf(Looper.getMainLooper()).idle()
        assertEquals(0, stops)
        assertFalse(answer.isSuccessful)
        // The watch's clock a little ahead of the phone's: still in time.
        assertTrue(WearNavigationData.StopRequest(NAVIGATION, SENT_AT).isInTime(SENT_AT - 3_000))
    }

    @Test
    fun anOlderWatchsStopOfEightBytesIsTakenAsInTime() {
        var stops = 0
        val untimed = java.nio.ByteBuffer.allocate(Long.SIZE_BYTES).putLong(NAVIGATION).array()
        val answer = WatchRequestService.stopNavigation(untimed, { ++stops }, { SENT_AT + 60_000 }) { NAVIGATION }
        shadowOf(Looper.getMainLooper()).idle()
        assertEquals(1, stops)
        assertTrue(answer.isSuccessful)
    }

    @Test
    fun withoutTheAppOrANavigationTheWatchIsToldItFailed() {
        assertFalse(WatchRequestService.stopNavigation(stop(), null, { SENT_AT }) { 0L }.isSuccessful)
        assertFalse(WatchRequestService.stopNavigation(ByteArray(4), {}, { SENT_AT }) { NAVIGATION }.isSuccessful)
    }

    private fun stop() = WearNavigationData.stopRequest(NAVIGATION, SENT_AT)

    private companion object {
        const val NAVIGATION = 1_734_700_000_000L
        const val SENT_AT = 1_734_700_600_000L
    }
}
