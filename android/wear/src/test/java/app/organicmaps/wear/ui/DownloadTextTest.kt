package app.organicmaps.wear.ui

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.maps.MapDownloads.State
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class DownloadTextTest {
    private val context = ApplicationProvider.getApplicationContext<Context>()

    private fun text(state: State) = statusText(context, state, failure = null)

    @Test
    fun theSizeOfTheFileIsBesideThePercent() {
        val left = State.Downloading(0.38f, remainingBytes = 74_400_000, sizeBytes = 120_000_000)
        assertEquals("38 % • 120 MB", text(left))
        // Not known yet, after a launch.
        assertEquals("0 %", text(State.Downloading(0f)))
        assertEquals("100 %", text(State.Checking))
    }
}
