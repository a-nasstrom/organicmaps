package app.organicmaps.wear.route

import android.Manifest
import android.app.Application
import android.content.Context
import android.location.Location
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.R
import app.organicmaps.wear.core.RouteEndsNative
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.core.SessionNative
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.MapFit
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.ui.RouteStep
import app.organicmaps.wear.ui.ScreenLists.PlaceAction
import app.organicmaps.wear.ui.goBack
import app.organicmaps.wear.ui.step
import app.organicmaps.wear.ui.wantedAction
import java.io.File
import org.junit.After
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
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
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

// The route planned stays when another asked for in its place does not come, the one followed goes on. Instrumented,
// the core's bridge loads no library here.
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
    private val locationListeners = ArrayList<(Location) -> Unit>()
    private val first = route(14.31f)
    private val island = Navigator.Point("Island", 46.60, 14.20)

    // The core's answers.
    private var ends = RoutePoints(null, emptyList(), null)
    private var reversed: RoutePoints? = null

    @Before
    fun plan() {
        val handOver = arrayOf("nativeHandOverLine" to floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f))
        val light = "nativeArrivalLight" to longArrayOf(0, 0)
        natives += told(RouterNative::class.java, light, "nativeIsPositionFreshForStart" to true, *handOver)
        natives += told(WearMapNative::class.java, "nativeStopIndex" to 0, "nativeMayRemoveStop" to true)
        natives += mockStatic(SessionNative::class.java)
        natives +=
            mockStatic(RouteEndsNative::class.java) { call ->
                when (call.method.name) {
                    "nativeSet" -> ends.bytes()
                    "nativeReversed" -> reversed?.bytes() ?: ByteArray(0)
                    else -> RETURNS_DEFAULTS.answer(call)
                }
            }
        `when`(model.fit).thenReturn(mock(MapFit::class.java))
        `when`(model.myPosition()).thenReturn(46.62 to 14.30)
        `when`(model.locationListeners).thenReturn(locationListeners)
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

    private fun route(lon: Float, approach: Approach = Approach(FloatArray(0), 0.0, 0.0)): RouteData =
        RouteData(floatArrayOf(46.62f, 14.30f, 46.63f, lon), 1000.0, 900.0, approach, null, null)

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

    // After the finish, which the core makes the last stop.
    private fun addIsland() {
        val now = navigator.routePoints
        ends = RoutePoints(now.start, now.stops + listOfNotNull(now.finish), island)
        navigator.setEnd(RouteEnd.NEXT, EndChoice.ON_MAP, island)
    }

    private fun names(points: RoutePoints?) =
        listOf(points?.start?.name) + points?.stops.orEmpty().map { it.name } + points?.finish?.name

    private fun routerCalls(): List<String> {
        val calls = mockingDetails(navigator.router).invocations.map { it.method.name }
        return calls.filter { it in setOf("putAside", "dropAside", "takeBack") }
    }

    /** The stops keep their letters on the way: the start they came after is not on the map any more. */
    @Test
    fun goingFromAMarkedStart() {
        followFirst()
        assertFalse(navigator.wasStartMarked)
        navigator.cancel()
        planFirst()
        navigator.routeFrom("Kardinalplatz", 46.61, 14.29)
        built(first)
        assertFalse(navigator.wasStartMarked)
        navigator.start()
        assertNull(navigator.startPoint)
        assertTrue(navigator.wasStartMarked)
        navigator.cancel()
        assertFalse(navigator.wasStartMarked)
    }

    /** The first position, or a next one. */
    private fun locate() {
        `when`(model.myPosition()).thenReturn(46.60 to 14.30)
        val location = Location("gps")
        locationListeners.forEach { it(location) }
    }

    private fun planFromAStartWithoutAPosition() {
        `when`(model.myPosition()).thenReturn(null)
        navigator.routeFrom("Kardinalplatz", 46.61, 14.29)
        navigator.routeTo("Lendhafen", 46.63, 14.31)
        built(late)
    }

    private val late = route(14.31f).apply { isApproachKnown = false }
    private val withApproach =
        route(14.31f, Approach(floatArrayOf(46.60f, 14.30f, 46.62f, 14.30f), 2200.0, 1800.0))

    // What the router tells of the way to the start.
    @Suppress("UNCHECKED_CAST")
    private fun found(route: RouteData, by: (Nothing?) -> Unit = builds.last()) = (by as (Any?) -> Unit).invoke(route)

    /** From a chosen start planned without a position: the way there comes with the first one, once. */
    @Test
    fun theApproachComesWithThePosition() {
        planFromAStartWithoutAPosition()
        assertSame(late, navigator.route)
        val before = builds.size
        locate()
        locate()
        assertEquals(before + 1, builds.size)
        assertEquals(Navigator.Phase.PREVIEW, navigator.phase)
        found(withApproach)
        assertSame(withApproach, navigator.route)
        assertEquals("Kardinalplatz", navigator.startPoint?.name)
        locate()
        assertEquals(before + 1, builds.size)
    }

    /** The position came while the route was built, then another one was asked for. */
    @Test
    fun theApproachComesAfterTheRoute() {
        `when`(model.myPosition()).thenReturn(null)
        navigator.routeFrom("Kardinalplatz", 46.61, 14.29)
        navigator.routeTo("Lendhafen", 46.63, 14.31)
        locate()
        val before = builds.size
        built(late)
        assertEquals(before + 1, builds.size)
        val approach = builds.last()
        navigator.addStop("Kreuzbergl", 46.625, 14.305)
        found(withApproach, by = approach)
        assertSame("Not the way of the route planned meanwhile", late, navigator.route)
        built(first)
        assertSame(first, navigator.route)
        assertEquals("Built with it", before + 2, builds.size)
    }

    /** Go before the way to the start is there: the guidance starts with it. */
    @Test
    fun theGuidanceWaitsForTheApproach() {
        val application = ApplicationProvider.getApplicationContext<Application>()
        shadowOf(application).grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        planFromAStartWithoutAPosition()
        locate()
        navigator.start()
        assertEquals(Navigator.Phase.PREVIEW, navigator.phase)
        assertTrue(navigator.isWaitingForPosition)
        found(withApproach)
        assertEquals(Navigator.Phase.NAVIGATING, navigator.phase)
        assertSame(withApproach, navigator.route)
        // The wait given up meanwhile.
        navigator.cancel()
        planFromAStartWithoutAPosition()
        locate()
        navigator.start()
        navigator.cancelWaitingForPosition()
        found(withApproach)
        assertEquals(Navigator.Phase.PREVIEW, navigator.phase)
        assertSame(withApproach, navigator.route)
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
        addIsland()
        assertEquals("Island", navigator.destination?.name)
        failed()
        assertFirst()
    }

    /** The points it was made of are on the map again as they were in it. */
    @Test
    fun aRouteClosedLeavesItsPoints() {
        planFirst()
        assertNull(navigator.pointsLeft)
        navigator.cancel()
        assertEquals(listOf(null, "Kreuzbergl", "Lendhafen"), names(navigator.takePointsLeft()))
        assertNull(navigator.takePointsLeft())
        navigator.setStart(island)
        navigator.plan(Navigator.Point("Graz", 47.07, 15.43), listOf(Navigator.Point("Lendhafen", 46.63, 14.31)))
        failed()
        assertEquals(Navigator.Phase.IDLE, navigator.phase)
        assertEquals(listOf("Island", "Lendhafen", "Graz"), names(navigator.takePointsLeft()))
        // Not of a route that is no more.
        assertTrue(navigator.stops.isEmpty())
    }

    /** Built, it ends on the road; its points are the places asked for. */
    @Test
    fun aRouteLeavesThePlacesAskedFor() {
        navigator.routeTo("Lendhafen", 46.6301, 14.3102)
        built(route(14.31f))
        assertEquals(14.31, navigator.destination?.lon ?: 0.0, 1e-5)
        assertEquals(46.6301 to 14.3102, navigator.routePoints.finish?.let { it.lat to it.lon })
    }

    @Test
    fun theCrossOfAnEndWantedKeepsTheRoute() {
        planFirst()
        navigator.wantedEnd = RouteEnd.START
        assertEquals(Navigator.PointKind.START, navigator.wantedPoint)
        assertEquals(PlaceAction.ROUTE_FROM, navigator.wantedAction)
        assertEquals(RouteStep.Ask(Navigator.PointKind.START), navigator.step(canLocate = true))
        // Where a new start leads to.
        assertEquals(46.625 to 14.305, navigator.wayFrom)
        navigator.stopAsking()
        assertNull(navigator.wantedAction)
        assertFirst()
        navigator.wantedEnd = RouteEnd.NEXT
        assertEquals(PlaceAction.ADD_DESTINATION, navigator.wantedAction)
        assertEquals(Navigator.PointKind.FINISH, navigator.wantedPoint)
        addIsland()
        assertNull(navigator.wantedEnd)
        assertEquals(listOf("Kreuzbergl", "Lendhafen"), navigator.stops.map { it.name })
    }

    @Test
    fun aStartWithoutAFinishWaitsForAnother() {
        navigator.setStart(island)
        navigator.routeTo("Lendhafen", 46.63, 14.31)
        built(first)
        navigator.removeFinish()
        assertEquals(Navigator.Phase.IDLE, navigator.phase)
        assertEquals("Island", navigator.startPoint?.name)
        assertEquals(Navigator.PointKind.FINISH, navigator.wantedPoint)
        assertEquals(listOf("Island", null), names(navigator.takePointsLeft()))
    }

    @Test
    fun aRouteOfPointsIsTurnedByTheCore() {
        planFirst()
        assertFalse(navigator.canReverse)
        reversed = RoutePoints(null, listOf(Navigator.Point("Lendhafen", 46.63, 14.31)), island)
        assertTrue(navigator.canReverse)
        navigator.reverse()
        assertEquals(Navigator.Phase.BUILDING, navigator.phase)
        assertEquals("Island", navigator.destination?.name)
        assertEquals(listOf("Lendhafen"), navigator.stops.map { it.name })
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
        navigator.follow(roundTrip, asked, "Round trip")
        assertEquals(2, navigator.stops.size)
        failed()
        assertFirst()
    }

    private val asked = LoopRequest(RouteType.BICYCLE, 46.62, 14.30, 9000.0)
    private val roundTrip =
        Loop(floatArrayOf(46.63f, 14.32f, 46.64f, 14.33f), listOf("Lake", "Hill"), 9000.0, 100.0, 2, FloatArray(0))

    private fun planRoundTrip() {
        navigator.follow(roundTrip, asked, "Round trip")
        built(route(14.30f))
    }

    @Test
    fun theCrossOfARoundTripLeadsToTheOthers() {
        planRoundTrip()
        assertSame(roundTrip, navigator.loop)
        assertSame(roundTrip, navigator.goBack(RouteStep.Ready))
        assertEquals(Navigator.Phase.IDLE, navigator.phase)
        assertNull(navigator.loop)
        // Not built yet.
        navigator.follow(roundTrip, asked, "Round trip")
        assertSame(roundTrip, navigator.goBack(RouteStep.Building))
        // The other way round it is the same one, by the roads through its points.
        planRoundTrip()
        navigator.reverse()
        built(route(14.30f))
        assertEquals(listOf("Hill", "Lake"), navigator.stops.map { it.name })
        assertEquals(false, navigator.isFollowingTrack)
        assertSame(roundTrip, navigator.goBack(RouteStep.Ready))
    }

    @Test
    fun aRoundTripNotDroppedByTheCross() {
        planFirst()
        navigator.follow(roundTrip, asked, "Round trip")
        assertNull(navigator.goBack(RouteStep.Building))
        assertFirst()
        planRoundTrip()
        assertNull(navigator.goBack(RouteStep.Starting))
        // Another one does not come.
        navigator.addStop("Island", 46.60, 14.20)
        failed()
        assertSame(roundTrip, navigator.loop)
    }

    @Test
    fun aChangedRoundTripIsARouteOfItsOwn() {
        val changes =
            listOf<() -> Unit>(
                { navigator.addStop("Island", 46.60, 14.20) },
                { navigator.removeStop(navigator.stops.first()) },
                { navigator.moveStop(navigator.stops.first(), 1) },
                ::addIsland,
                { navigator.removeFinish() },
                { navigator.changeType(RouteType.PEDESTRIAN) },
                { navigator.routeFrom("Island", 46.60, 14.20) },
            )
        for (change in changes) {
            planRoundTrip()
            change()
            assertEquals(Navigator.Phase.BUILDING, navigator.phase)
            built(route(14.30f))
            assertNull(navigator.loop)
            assertNull(navigator.goBack(RouteStep.Ready))
        }
    }

    @Test
    fun theFirstStopGoesNoEarlierAndTheLastNoLater() {
        fun moves() = navigator.stops.map { stop -> listOf(-1, 1).filter { navigator.canMoveStop(stop, it) } }
        planFirst()
        assertEquals(listOf(emptyList<Int>()), moves())
        assertEquals(false, navigator.canMoveStop(island, 1))
        planRoundTrip()
        assertEquals(listOf(listOf(1), listOf(-1)), moves())
        navigator.moveStop(navigator.stops.first(), -1)
        assertEquals("Nothing to build", Navigator.Phase.PREVIEW, navigator.phase)
        navigator.moveStop(navigator.stops.first(), 1)
        built(route(14.30f))
        assertEquals(listOf("Hill", "Lake"), navigator.stops.map { it.name })
    }

    @Test
    fun aPointOfAnEndIsRemoved() {
        fun ends() = RouteEnd.entries.filter(navigator::hasPoint)
        assertEquals(emptyList<RouteEnd>(), ends())
        planFirst()
        assertEquals("The user's place is none", listOf(RouteEnd.FINISH), ends())
        navigator.routeFrom("Kardinalplatz", 46.61, 14.29)
        built(first)
        assertEquals(listOf(RouteEnd.START, RouteEnd.FINISH), ends())
        navigator.removePoint(RouteEnd.NEXT)
        assertEquals(listOf(RouteEnd.START, RouteEnd.FINISH), ends())
        navigator.removePoint(RouteEnd.START)
        built(first)
        assertEquals(listOf(RouteEnd.FINISH), ends())
        assertEquals("Lendhafen", navigator.destination?.name)
        navigator.removePoint(RouteEnd.FINISH)
        built(route(14.30f))
        assertEquals("Kreuzbergl", navigator.destination?.name)
        navigator.removePoint(RouteEnd.FINISH)
        assertEquals(emptyList<RouteEnd>(), ends())
    }

    @Test
    fun thePlannedRouteIsShownWhole() {
        fun shown() = mockingDetails(model).invocations.filter { it.method.name == "showArea" }.map { it.arguments[0] }
        navigator.showWhole()
        assertEquals(0, shown().size)
        planFirst()
        val before = shown().size
        navigator.showWhole()
        assertEquals(before + 1, shown().size)
        assertArrayEquals(first.line, shown().last() as FloatArray, 0f)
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

    private val application = ApplicationProvider.getApplicationContext<Application>()
    private val followed get() = FollowedRoute.read(File(application.filesDir, "workout.route"))
    private val toStart = BackChoice(mark = 0, isByTrack = false)

    /** On the way to Lendhafen, through Kreuzbergl; the walk began to the west. */
    private fun followFirst() {
        shadowOf(application).grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        planFirst()
        navigator.start()
        assertEquals(Navigator.Phase.NAVIGATING, navigator.phase)
        `when`(workout.isRunning).thenReturn(true)
        `when`(workout.type).thenReturn(RouteType.BICYCLE)
        `when`(workout.wayBack(toStart)).thenReturn(WayBack(46.61, 14.28, FloatArray(0), IntArray(0)))
    }

    private fun assertFollowsFirst() {
        assertEquals(Navigator.Phase.NAVIGATING, navigator.phase)
        assertSame(first, navigator.route)
        assertEquals("Lendhafen", navigator.destination?.name)
        assertEquals(listOf("Kreuzbergl"), navigator.stops.map { it.name })
        assertEquals(RouteType.PEDESTRIAN, navigator.type)
        // What a killed app goes on along.
        assertEquals("Lendhafen", followed?.name)
        assertEquals(listOf("Kreuzbergl"), followed?.stops?.map { it.name })
    }

    @Test
    fun onTheWayAWayBackIsNotFound() {
        followFirst()
        navigator.goBack(toStart, "Start")
        assertTrue(navigator.isBuilding)
        assertEquals("Start", navigator.askedName)
        assertFollowsFirst()
        // Its stop is not to be skipped now.
        assertEquals(false, navigator.canRemoveStop)
        val asked = builds.size
        navigator.guide.update(mock(Location::class.java))
        assertEquals("The position waits", asked, builds.size)
        assertEquals("The map turns with the user meanwhile", 1, calls(model, "holdRouteSnap"))
        failed()
        assertEquals("It is guided by", asked + 1, builds.size)
        // Matched for a moment: the next one only waits, but not two.
        navigator.guide.update(mock(Location::class.java))
        assertEquals(1, calls(model, "holdRouteSnap"))
        navigator.guide.update(mock(Location::class.java))
        assertEquals(2, calls(model, "holdRouteSnap"))
        assertEquals(false, navigator.isBuilding)
        assertFollowsFirst()
        assertEquals(R.string.dialog_routing_unable_locate_route, navigator.errorMessage)
        assertEquals(listOf("putAside", "takeBack"), routerCalls().takeLast(2))
        assertEquals(0, calls(workout, "end"))
    }

    @Test
    fun onTheWayTheCrossWhileAWayBackIsBuilt() {
        followFirst()
        navigator.goBack(toStart, "Start")
        navigator.cancelBuilding()
        assertEquals(false, navigator.isBuilding)
        assertFollowsFirst()
        assertNull(navigator.errorMessage)
        // Its result comes late.
        built(route(14.28f))
        assertFollowsFirst()
        assertEquals("takeBack", routerCalls().last())
    }

    @Test
    fun onTheWayAWayBackWithoutItsMap() {
        followFirst()
        navigator.goBack(toStart, "Start")
        failed(RouteResult.NEED_MORE_MAPS, listOf("Villach"))
        assertFollowsFirst()
        assertEquals(Navigator.MissingMaps(listOf("Villach"), blocksRoute = true), navigator.missingMaps)
        navigator.mapsChanged(listOf("Villach"))
        assertTrue(navigator.isBuilding)
        failed(RouteResult.NEED_MORE_MAPS, listOf("Graz"))
        // Their screen is left: not built once they are there.
        navigator.dismissMissingMaps()
        assertNull(navigator.missingMaps)
        navigator.mapsChanged(listOf("Graz"))
        assertEquals(false, navigator.isBuilding)
        assertFollowsFirst()
    }

    @Test
    fun onTheWayAWayBackIsFollowedAtOnce() {
        followFirst()
        navigator.goBack(toStart, "Start")
        val back = route(14.28f)
        built(back)
        assertEquals(Navigator.Phase.NAVIGATING, navigator.phase)
        assertSame(back, navigator.route)
        assertEquals("Start", navigator.destination?.name)
        assertEquals(0, navigator.destination?.backMark)
        assertEquals(emptyList<Navigator.Point>(), navigator.stops)
        assertEquals(RouteType.BICYCLE, navigator.type)
        assertEquals("Start", followed?.name)
        assertEquals("dropAside", routerCalls().last())
        assertEquals(1, calls(workout, "begin"))
        assertEquals(0, calls(workout, "end"))
    }

    @Test
    fun aRecordingGoesOnWhenItsWayBackIsNotFound() {
        `when`(workout.isRunning).thenReturn(true)
        `when`(workout.type).thenReturn(RouteType.PEDESTRIAN)
        `when`(workout.wayBack(toStart)).thenReturn(WayBack(46.61, 14.28, FloatArray(0), IntArray(0)))
        navigator.goBack(toStart, "Start")
        assertEquals(Navigator.Phase.BUILDING, navigator.phase)
        failed()
        assertEquals(Navigator.Phase.IDLE, navigator.phase)
        assertNull(navigator.route)
        assertEquals(0, calls(workout, "end"))
        assertEquals(emptyList<String>(), routerCalls())
    }

    // Killed as the way back was built: the one followed before is taken again.
    @Test
    fun killedWhileAWayBackIsBuilt() {
        followFirst()
        navigator.goBack(toStart, "Start")
        val again =
            Navigator(application, renderer, model, mock(TurnTaps::class.java), mock(VoiceGuide::class.java), workout)
        `when`(model.myPosition()).thenReturn(null)
        again.recovery.resume()
        assertTrue(again.recovery.isWaiting)
        assertArrayEquals(first.line, again.recovery.line, 0f)
    }

    private fun calls(of: Any, name: String) = mockingDetails(of).invocations.count { it.method.name == name }

    /** The phone's route taken over: followed at once, by the approach to its start, or back to it when under way. */
    @Test
    fun thePhonesRouteIsTakenOverWithItsApproach() {
        shadowOf(application).grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        for ((left, title) in listOf(null to R.string.watch_to_start, 900.0 to R.string.watch_off_route)) {
            navigator.includeApproachInWorkout(left != null)
            navigator.takeOver(floatArrayOf(46.61f, 14.30f, 46.63f, 14.31f), RouteType.PEDESTRIAN, "Phone", left)
            built(withApproach)
            assertEquals(Navigator.Phase.NAVIGATING, navigator.phase)
            assertSame(withApproach, navigator.route)
            assertEquals(title, navigator.toStartTitle)
            // What a killed app goes on by: on the approach until the start, whether the workout counts it or not.
            val kept = checkNotNull(followed).entry
            assertEquals(true to (left != null), kept.isOnApproach to kept.isUnderWay)
            navigator.didReachRouteStart()
            assertEquals(false, followed?.entry?.isOnApproach)
            navigator.cancel()
        }
    }
}
