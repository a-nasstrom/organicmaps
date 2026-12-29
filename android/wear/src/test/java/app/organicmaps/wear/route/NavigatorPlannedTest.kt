package app.organicmaps.wear.route

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.R
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.core.SessionNative
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.MapFit
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.MockedStatic
import org.mockito.Mockito.RETURNS_DEFAULTS
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockConstructionWithAnswer
import org.mockito.Mockito.mockStatic
import org.mockito.Mockito.mockingDetails
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

// The route planned stays when another asked for in its place does not come. Instrumented, the core's bridge loads no
// library here.
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class NavigatorPlannedTest {
    private val renderer = mock(MapRenderer::class.java)
    private val model = mock(MapModel::class.java)
    private val workout = mock(Workout::class.java).also { `when`(it.way).thenReturn(WayDone()) }

    // What the router tells of each build, once the test wants it.
    private val builds = mutableListOf<(BuildResult?) -> Unit>()
    private val routers =
        mockConstructionWithAnswer(RouterThread::class.java, { call ->
            @Suppress("UNCHECKED_CAST")
            if (call.method.name.startsWith("run")) builds.add(call.arguments[1] as (BuildResult?) -> Unit)
            RETURNS_DEFAULTS.answer(call)
        })
    private val natives = mutableListOf<MockedStatic<*>>()
    private lateinit var navigator: Navigator
    private val first = route(14.31f)

    @Before
    fun plan() {
        natives += told(RouterNative::class.java, "nativeArrivalLight" to longArrayOf(0, 0))
        natives += told(WearMapNative::class.java, "nativeStopIndex" to 0, "nativeMayRemoveStop" to true)
        natives += mockStatic(SessionNative::class.java)
        `when`(model.fit).thenReturn(mock(MapFit::class.java))
        `when`(model.myPosition()).thenReturn(46.62 to 14.30)
        navigator =
            Navigator(
                ApplicationProvider.getApplicationContext<Context>(),
                renderer,
                model,
                mock(TurnTaps::class.java),
                mock(VoiceGuide::class.java),
                workout,
            )
    }

    private fun told(native: Class<*>, vararg answers: Pair<String, Any>): MockedStatic<*> =
        mockStatic(native) { call -> answers.toMap()[call.method.name] ?: RETURNS_DEFAULTS.answer(call) }

    @After
    fun closeMocks() {
        routers.close()
        natives.forEach { it.close() }
    }

    private fun route(lon: Float): RouteData {
        val approach = Approach(FloatArray(0), 0.0, 0.0)
        return RouteData(floatArrayOf(46.62f, 14.30f, 46.63f, lon), 1000.0, 900.0, approach, null, null)
    }

    private fun told(result: BuildResult) = builds.last().invoke(result)

    private fun built(route: RouteData) = told(BuildResult(RouteResult.SUCCESS, route, emptyList()))

    private fun failed(code: RouteResult = RouteResult.ROUTE_NOT_FOUND, missing: List<String> = emptyList()) =
        told(BuildResult(code, null, missing))

    /** To Lendhafen, through Kreuzbergl. */
    private fun planFirst() {
        navigator.routeTo("Lendhafen", 46.63, 14.31)
        built(route(14.31f))
        navigator.addStop("Kreuzbergl", 46.625, 14.305)
        built(first)
    }

    private fun assertFirst() {
        assertEquals(Navigator.Phase.PREVIEW, navigator.phase)
        assertSame(first, navigator.route)
        assertEquals("Lendhafen", navigator.destination?.name)
        assertEquals(listOf("Kreuzbergl"), navigator.stops.map { it.name })
        assertEquals(RouteType.PEDESTRIAN, navigator.type)
        assertTrue(navigator.canStart)
    }

    private fun routerCalls(): List<String> {
        val calls = mockingDetails(navigator.router).invocations.map { it.method.name }
        return calls.filter { it in setOf("putAside", "dropAside", "takeBack") }
    }

    @Test
    fun aNewFinishWithoutARoute() {
        planFirst()
        navigator.routeTo("Island", 46.60, 14.20)
        assertEquals(Navigator.Phase.BUILDING, navigator.phase)
        // On the map till the new one is there.
        assertSame(first, navigator.route)
        assertEquals(listOf("Kreuzbergl"), navigator.shownStops.map { it.name })
        assertNull(navigator.plannedFinish)
        failed()
        assertFirst()
        assertEquals(R.string.dialog_routing_unable_locate_route, navigator.errorMessage)
        assertEquals("takeBack", routerCalls().last())
    }

    @Test
    fun anAddedPointWithoutARoute() {
        planFirst()
        navigator.addStop("Island", 46.60, 14.20)
        assertEquals(2, navigator.stops.size)
        assertEquals(1, navigator.shownStops.size)
        failed()
        assertFirst()
        navigator.appendDestination("Island", 46.60, 14.20)
        assertEquals("Island", navigator.destination?.name)
        failed()
        assertFirst()
    }

    @Test
    fun theCrossWhileItIsBuilt() {
        planFirst()
        navigator.routeTo("Island", 46.60, 14.20)
        navigator.cancelBuilding()
        assertFirst()
        assertNull(navigator.errorMessage)
        // Its result comes late.
        built(route(14.20f))
        assertFirst()
        assertEquals("takeBack", routerCalls().last())
    }

    @Test
    fun withoutItsMapItIsBuiltOnceTheMapIsThere() {
        planFirst()
        navigator.setStart(Navigator.Point("Graz", 47.07, 15.43))
        assertNull(navigator.shownStart)
        failed(RouteResult.NEED_MORE_MAPS, listOf("Graz"))
        assertFirst()
        assertNull(navigator.startPoint)
        assertEquals(Navigator.MissingMaps(listOf("Graz"), blocksRoute = true), navigator.missingMaps)
        navigator.mapsChanged(listOf("Graz"))
        assertEquals(Navigator.Phase.BUILDING, navigator.phase)
        assertEquals("Graz", navigator.startPoint?.name)
        val next = route(14.4f)
        built(next)
        assertSame(next, navigator.route)
    }

    @Test
    fun theMapsScreenIsLeft() {
        planFirst()
        navigator.routeTo("Graz", 47.07, 15.43)
        failed(RouteResult.NEED_MORE_MAPS, listOf("Graz"))
        navigator.dismissMissingMaps()
        assertNull(navigator.missingMaps)
        navigator.mapsChanged(listOf("Graz"))
        assertFirst()
    }

    /** Along the route planned a map is missing too; it comes while another one is asked for. */
    @Test
    fun aMapOfTheRoutePlannedThatCameIsNotMissing() {
        navigator.routeTo("Lendhafen", 46.63, 14.31)
        told(BuildResult(RouteResult.SUCCESS, first, listOf("Villach", "Lienz")))
        navigator.routeTo("Graz", 47.07, 15.43)
        failed(RouteResult.NEED_MORE_MAPS, listOf("Graz"))
        `when`(navigator.router.countries).thenReturn(listOf("Villach"))
        navigator.dismissMissingMaps()
        assertEquals(Navigator.MissingMaps(listOf("Lienz"), blocksRoute = false), navigator.missingMaps)
    }

    @Test
    fun withoutOnePlannedBeforeNoneIsLeft() {
        navigator.routeTo("Island", 46.60, 14.20)
        failed()
        assertEquals(Navigator.Phase.IDLE, navigator.phase)
        assertNull(navigator.route)
        assertNull(navigator.destination)
        assertNotNull(navigator.errorMessage)
        navigator.routeTo("Graz", 47.07, 15.43)
        failed(RouteResult.NEED_MORE_MAPS, listOf("Graz"))
        assertEquals(Navigator.Phase.IDLE, navigator.phase)
        navigator.mapsChanged(listOf("Graz"))
        assertEquals(Navigator.Phase.BUILDING, navigator.phase)
        navigator.cancelBuilding()
        assertEquals(Navigator.Phase.IDLE, navigator.phase)
        assertEquals(emptyList<String>(), routerCalls())
    }

    @Test
    fun anotherWayOfTravelAndARoundTrip() {
        planFirst()
        navigator.changeType(RouteType.BICYCLE)
        assertEquals(RouteType.BICYCLE, navigator.type)
        failed()
        assertFirst()
        // One after another, before any is there.
        navigator.changeType(RouteType.BICYCLE)
        navigator.follow(floatArrayOf(46.60f, 14.20f, 46.60f, 14.21f), RouteType.BICYCLE, "Track")
        assertTrue(navigator.isFollowingTrack)
        failed()
        assertFirst()
        assertEquals(false, navigator.isFollowingTrack)
        val points = floatArrayOf(46.63f, 14.32f, 46.64f, 14.33f)
        val loop = Loop(points, listOf("Lake", "Hill"), 9000.0, 100.0, 2, FloatArray(0))
        navigator.follow(loop, LoopRequest(RouteType.BICYCLE, 46.62, 14.30, 9000.0, 0, null), "Round trip")
        assertEquals(2, navigator.stops.size)
        failed()
        assertFirst()
    }

    @Test
    fun theNewOneIsTheRoutePlanned() {
        planFirst()
        navigator.routeTo("Strandbad", 46.62, 14.25)
        val next = route(14.25f)
        built(next)
        assertEquals("dropAside", routerCalls().last())
        navigator.routeTo("Island", 46.60, 14.20)
        failed()
        assertSame(next, navigator.route)
        assertEquals("Strandbad", navigator.destination?.name)
        navigator.cancel()
        assertEquals(Navigator.Phase.IDLE, navigator.phase)
        assertNull(navigator.route)
    }
}
