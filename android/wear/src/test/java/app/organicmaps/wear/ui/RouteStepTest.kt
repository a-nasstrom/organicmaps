package app.organicmaps.wear.ui

import app.organicmaps.wear.route.Navigator.Phase
import app.organicmaps.wear.route.Navigator.PointKind
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class RouteStepTest {
    private fun step(
        phase: Phase,
        wanted: PointKind? = null,
        isWaitingAfterGo: Boolean = false,
        canLocate: Boolean = true,
    ) = routeStep(phase, wanted, isWaitingAfterGo, canLocate)

    @Test
    fun noCardWithoutARoutePlanned() {
        assertNull(step(Phase.IDLE))
        assertNull(step(Phase.NAVIGATING))
    }

    @Test
    fun theWantedEndIsAskedFor() {
        assertEquals(RouteStep.Ask(PointKind.FINISH), step(Phase.IDLE, PointKind.FINISH))
        // The next destination, added to a built route.
        assertEquals(RouteStep.Ask(PointKind.FINISH), step(Phase.PREVIEW, PointKind.FINISH))
    }

    @Test
    fun aStartIsThePositionWhereItWillCome() {
        assertEquals(RouteStep.Locating, step(Phase.IDLE, PointKind.START))
        assertEquals(RouteStep.Ask(PointKind.START), step(Phase.IDLE, PointKind.START, canLocate = false))
    }

    @Test
    fun aBuiltRouteWaitsAfterGo() {
        assertEquals(RouteStep.Building, step(Phase.BUILDING))
        assertEquals(RouteStep.Building, step(Phase.BUILDING, PointKind.FINISH))
        assertEquals(RouteStep.Ready, step(Phase.PREVIEW))
        assertEquals(RouteStep.Starting, step(Phase.PREVIEW, isWaitingAfterGo = true))
    }
}
