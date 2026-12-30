package app.organicmaps.wear.map

import app.organicmaps.wear.core.WearMapNative
import java.util.concurrent.TimeUnit
import org.junit.After
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.RETURNS_DEFAULTS
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockStatic
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.shadows.ShadowSystemClock

/** When what is shown whole is fitted, and by which controls; the fit itself is in navigation_screen_tests. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class MapFitTest {
    // The controls and the marks of each fit.
    private val fits = ArrayList<Pair<FloatArray, DoubleArray>>()
    private val natives =
        mockStatic(WearMapNative::class.java) { call ->
            when (call.method.name) {
                "nativeFreeArea" -> FloatArray(4)

                // As the core tells: within a second of the last fit, up to 3 s after it was shown.
                "nativeFollowsControls" -> (call.arguments[0] as Double) < 1 && (call.arguments[1] as Double) < 3

                "nativeFitOnScreen" -> {
                    fits += (call.arguments[2] as FloatArray) to (call.arguments[1] as DoubleArray)
                    doubleArrayOf(46.6, 14.3, 14.0)
                }

                else -> RETURNS_DEFAULTS.answer(call)
            }
        }
    private val host =
        object : MapFit.Host {
            override val tileSizePx = 256
            override val widthPx = 480
            override val heightPx = 480
            override val tiltRule = mock(TiltRule::class.java)

            override fun camera() = mock(MapCamera::class.java)

            override fun cameraToBe() = camera()

            override fun place(lat: Double, lon: Double, zoom: Double) = Unit

            override fun slideTo(lat: Double, lon: Double) = Unit

            override fun controlsChanged(controls: FloatArray, screen: FloatArray) = Unit

            override fun zoomDialMoved() = Unit
        }
    private val fit = MapFit(host)

    @After
    fun closeMocks() = natives.close()

    private fun lay(controls: FloatArray) = fit.setControls(controls, 2f, true)

    private fun pass(millis: Long) = ShadowSystemClock.advanceBy(millis, TimeUnit.MILLISECONDS)

    @Test
    fun aFitWaitsForTheFirstLayout() {
        fit.show(ROUTE, MARKS)
        assertEquals(0, fits.size)
        lay(DRAFT)
        assertEquals(1, fits.size)
        assertArrayEquals(DRAFT, fits.last().first, 0f)
        assertArrayEquals(MARKS, fits.last().second, 0.0)
    }

    // The planned route's overview covers the map of its points, which has no menu; shown on the map from there, or
    // built meanwhile, the route is clear of the menu that comes back with the map.
    @Test
    fun aRouteShownWhileTheMapIsCoveredWaitsForItsControls() {
        lay(DRAFT)
        fit.controlsGone()
        pass(10_000)
        fit.show(ROUTE, MARKS)
        assertEquals(0, fits.size)
        pass(10_000)
        lay(WITH_MENU)
        assertEquals(1, fits.size)
        assertArrayEquals(WITH_MENU, fits.last().first, 0f)
    }

    // The same controls as before are still a layout to fit by.
    @Test
    fun theSameControlsComeBack() {
        lay(DRAFT)
        fit.controlsGone()
        fit.show(ROUTE, MARKS)
        lay(DRAFT)
        assertEquals(1, fits.size)
    }

    // Covered before its controls settled: made again by those the map comes back with.
    @Test
    fun aRouteShownRightBeforeTheMapIsCoveredIsFittedAgain() {
        lay(DRAFT)
        fit.show(ROUTE, MARKS)
        assertEquals(1, fits.size)
        pass(500)
        fit.controlsGone()
        pass(10_000)
        lay(WITH_MENU)
        assertEquals(2, fits.size)
        assertArrayEquals(WITH_MENU, fits.last().first, 0f)
    }

    @Test
    fun aSettledMapStaysAfterAScreenOverIt() {
        lay(DRAFT)
        fit.show(ROUTE, MARKS)
        pass(5_000)
        fit.controlsGone()
        pass(1_000)
        lay(WITH_MENU)
        assertEquals(1, fits.size)
    }

    @Test
    fun aMapMovedByTheUserStays() {
        lay(DRAFT)
        fit.show(ROUTE, MARKS)
        fit.dropAll()
        fit.controlsGone()
        lay(WITH_MENU)
        assertEquals(1, fits.size)
    }

    private companion object {
        val ROUTE = floatArrayOf(46.60f, 14.28f, 46.62f, 14.30f)
        val MARKS = doubleArrayOf(46.60, 14.28, 46.62, 14.30, 46.61, 14.29)
        val DRAFT = floatArrayOf(0f, 370f, 480f, 480f)
        val WITH_MENU = DRAFT + floatArrayOf(65f, 65f, 130f, 130f)
    }
}
