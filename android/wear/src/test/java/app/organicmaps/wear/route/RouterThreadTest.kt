package app.organicmaps.wear.route

import android.content.Context
import android.os.Looper
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.map.MapRenderer
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mock
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class RouterThreadTest {
    /** The map's data goes only after a work still running on the router's thread is over, however long it takes. */
    @Test
    fun mapGoesOnlyAfterTheRouter() {
        val context = ApplicationProvider.getApplicationContext<Context>()
        val working = CountDownLatch(1)
        val workEnds = CountDownLatch(1)
        val renderer = mock(MapRenderer::class.java)
        // A work reads the map's handle first: it is held there until the test lets it go.
        `when`(renderer.mapHandle).thenAnswer {
            working.countDown()
            workEnds.await()
            0L
        }
        val router = RouterThread(context, renderer, context.getSharedPreferences("router-test", Context.MODE_PRIVATE))
        var isTold = false
        router.run({ }) { isTold = true }
        assertTrue(working.await(5, TimeUnit.SECONDS))

        val gone = CountDownLatch(1)
        var goneOn = ""
        router.release {
            goneOn = Thread.currentThread().name
            gone.countDown()
        }
        // Past the old two seconds' wait, the work still runs: the map is kept.
        assertEquals(false, gone.await(2500, TimeUnit.MILLISECONDS))

        workEnds.countDown()
        assertTrue(gone.await(5, TimeUnit.SECONDS))
        assertEquals("MapRouter", goneOn)
        // The work's result is not told to the released session.
        shadowOf(Looper.getMainLooper()).idle()
        assertFalse(isTold)
    }
}
