package app.organicmaps.wear.map

import android.location.Location
import app.organicmaps.wear.map.LocationSource.Request
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/** The accuracy is followed beside the plan's own positions, which keep their filter. */
class PositionSourceTest {
    private class Fake : LocationSource {
        var running: Request? = null

        override fun start(request: Request, onLocations: (List<Location>) -> Unit) {
            running = request
        }

        override fun stop() {
            running = null
        }
    }

    private val filtered = Fake()
    private val each = Fake()
    private val source = PositionSource(filtered, each)

    private fun update(plan: PowerPlan?) = source.update(
        plan,
        Request.of(plan ?: PowerPlan(), isResting = false, isAwaited = false),
        onLocation = { _, _ -> },
        onAccuracy = {},
    )

    @Test
    fun theFilterStaysWhileTheAccuracyIsFollowed() {
        val plan = PowerPlan(LocationAccuracy.PRECISE, distanceFilterMeters = 5.0, followsAccuracy = true)
        update(plan)
        assertEquals(5f, filtered.running?.distanceMeters)
        assertEquals(0f, each.running?.distanceMeters)

        // The wrist down: the recording's own goes on as it was.
        val before = filtered.running
        update(plan.copy(followsAccuracy = false))
        assertEquals(before, filtered.running)
        assertNull(each.running)
    }

    @Test
    fun nothingRunsWithoutTheAccessOrWithTheLocationOff() {
        val plan = PowerPlan(LocationAccuracy.BROWSE, distanceFilterMeters = 10.0, followsAccuracy = true)
        for (stopped in listOf(null, PowerPlan())) {
            update(plan)
            update(stopped)
            assertNull(filtered.running)
            assertNull(each.running)
        }
    }
}
