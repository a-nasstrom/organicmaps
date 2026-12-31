package app.organicmaps.wear.route

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.map.MapFit
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.RETURNS_DEFAULTS
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockConstructionWithAnswer
import org.mockito.Mockito.mockStatic
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** Which planned routes can be kept among the tracks, and what they are called there. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class NavigatorSaveTest {
    private val builds = mutableListOf<(BuildResult?) -> Unit>()
    private val routers =
        mockConstructionWithAnswer(RouterThread::class.java, { call ->
            @Suppress("UNCHECKED_CAST")
            if (call.method.name.startsWith("run")) builds.add(call.arguments[1] as (BuildResult?) -> Unit)
            RETURNS_DEFAULTS.answer(call)
        })
    private val native =
        mockStatic(RouterNative::class.java) { call ->
            if (call.method.name == "nativeArrivalLight") longArrayOf(0, 0) else RETURNS_DEFAULTS.answer(call)
        }
    private val model = mock(MapModel::class.java).also {
        `when`(it.myPosition()).thenReturn(46.62 to 14.30)
        `when`(it.fit).thenReturn(mock(MapFit::class.java))
    }
    private val navigator =
        Navigator(
            ApplicationProvider.getApplicationContext<Context>(),
            mock(MapRenderer::class.java),
            model,
            mock(TurnTaps::class.java),
            mock(VoiceGuide::class.java),
            mock(Workout::class.java).also { `when`(it.way).thenReturn(WayDone()) },
        )

    @After
    fun closeMocks() {
        routers.close()
        native.close()
    }

    // It ends on the road, not at the place asked for.
    private fun built() {
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f)
        val route = RouteData(line, 1000.0, 900.0, Approach(FloatArray(0), 0.0, 0.0), null, null)
        builds.last().invoke(BuildResult(RouteResult.SUCCESS, route, emptyList()))
    }

    private val island = Navigator.Point("Island", 46.60, 14.20)
    private val lake = Navigator.Point("Lake", 46.63, 14.32)
    private val bare = Navigator.Point("46.63010, 14.31020", 46.6301, 14.3102)

    private fun plan(from: Navigator.Point?, to: Navigator.Point) {
        navigator.plan(RoutePoints(from, emptyList(), to))
        built()
    }

    private fun planRoundTrip(lat: Double) {
        val loop = Loop(floatArrayOf(46.63f, 14.32f), listOf("Hill"), 9000.0, 100.0, 2, FloatArray(0))
        navigator.follow(loop, LoopRequest(RouteType.BICYCLE, lat, 14.30, 9000.0), "Round trip")
        built()
    }

    @Test
    fun aRouteByItsPointsOnceItIsBuilt() {
        assertFalse(navigator.canBeSaved)
        plan(null, lake)
        assertTrue(navigator.canBeSaved)
        navigator.changeType(RouteType.BICYCLE)
        assertFalse(navigator.canBeSaved)
        built()
        assertTrue(navigator.canBeSaved)
        navigator.changeType(RouteType.RULER)
        built()
        assertEquals(Navigator.Phase.PREVIEW, navigator.phase)
        assertFalse(navigator.canBeSaved)
        planRoundTrip(46.62)
        assertTrue(navigator.canBeSaved)
        navigator.follow(floatArrayOf(46.60f, 14.20f, 46.60f, 14.21f), RouteType.BICYCLE, "Track")
        built()
        assertEquals(Navigator.Phase.PREVIEW, navigator.phase)
        assertFalse(navigator.canBeSaved)
    }

    @Test
    fun itIsCalledByTheNamesOfItsEnds() {
        fun name(from: Navigator.Point?, to: Navigator.Point): String {
            plan(from, to)
            return navigator.nameToSave
        }
        val me = navigator.myPlace!!
        assertEquals("Island - Lake", name(island, lake))
        assertEquals("Lake", name(null, lake))
        assertEquals("Lake", name(bare, lake))
        assertEquals("Lake", name(me, lake))
        assertEquals("Island", name(island, bare))
        assertEquals("Island", name(island, me))
        assertEquals("", name(null, bare))
        assertEquals("", name(bare, me))
        assertEquals("", name(null, Navigator.Point("", 46.63, 14.32)))
    }

    /** From a start chosen too. */
    @Test
    fun aRoundTripIsCalledByItsTitle() {
        planRoundTrip(46.62)
        assertEquals("Round trip", navigator.nameToSave)
        planRoundTrip(46.70)
        assertNotNull(navigator.startPoint)
        assertEquals("Round trip", navigator.nameToSave)
    }
}
