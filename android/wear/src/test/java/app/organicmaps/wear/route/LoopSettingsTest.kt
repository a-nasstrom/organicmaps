package app.organicmaps.wear.route

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.core.WearMapNative
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mockStatic
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

// Instrumented, the core's bridge loads no library here.
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class LoopSettingsTest {
    private val context = ApplicationProvider.getApplicationContext<Context>()
    private val prefs = context.getSharedPreferences("loop", Context.MODE_PRIVATE)

    // The length stays as it is: the core's rule has its own tests.
    private val native =
        mockStatic(WearMapNative::class.java) { call ->
            if (call.method.name == "nativeLoopLength") call.arguments[1] else null
        }

    @After
    fun close() = native.close()

    @Test
    fun nothingIsWishedAtFirst() {
        assertEquals(
            LoopSettings(climb = LoopClimb.ANY, surface = LoopSurface.ANY, side = -1),
            LoopSettings.load(context),
        )
    }

    @Test
    fun theWishesAreKept() {
        val wished = LoopSettings(RouteType.BICYCLE, 60, LoopClimb.HILLY, LoopSurface.PAVED, side = 7)
        wished.save(context)
        assertEquals(wished, LoopSettings.load(context))
    }

    /** Of the versions with the difficulty: it means nothing now, the rest stays. */
    @Test
    fun anOldGradeIsNoWish() {
        prefs.edit().putInt("grade", 5).putInt("length", 20).putInt("direction", 2).apply()
        assertEquals(LoopSettings(length = 20, side = 2), LoopSettings.load(context))
    }
}
