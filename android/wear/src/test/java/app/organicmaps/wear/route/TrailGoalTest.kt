package app.organicmaps.wear.route

import java.util.concurrent.TimeUnit
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockingDetails
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.shadows.ShadowLooper.idleMainLooper

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class TrailGoalTest {
    private val router = mock(RouterThread::class.java)
    private val goal = TrailGoal(router)
    private val trail = Trail("Andorra", 42, "GR 7", TrailKind.HIKING, 0, 320.0)
    private val found = mutableListOf<TrailGoal.Found>()

    private fun find() = goal.find(trail, 46.62 to 14.28) { found += it }

    // The router's answer to the search begun as this one, by its order.
    @Suppress("UNCHECKED_CAST")
    private fun answer(number: Int, vararg values: Double) {
        val runs = mockingDetails(router).invocations.filter { it.method.name == "run" }
        (runs[number].arguments[1] as (DoubleArray?) -> Unit)(values)
    }

    @Test
    fun onlyTheLastOneAskedForIsTold() {
        find()
        find()
        answer(0, 46.63, 14.29, 0.0)
        assertTrue(goal.isLooking)
        answer(1, 46.64, 14.30, 1.0)
        assertFalse(goal.isLooking)
        assertEquals(listOf(TrailGoal.Found(46.64, 14.30, isOnTrail = true)), found)
    }

    // The next position looks again.
    @Test
    fun aTrailThatCannotBeReadTellsNothing() {
        find()
        answer(0)
        assertFalse(goal.isLooking)
        assertTrue(found.isEmpty())
    }

    @Test
    fun onTheTrailIsToldForAWhile() {
        goal.tellOnTrail()
        idleMainLooper(5, TimeUnit.SECONDS)
        assertTrue(goal.isToldOnTrail)
        goal.tellOnTrail()
        idleMainLooper(5, TimeUnit.SECONDS)
        assertTrue(goal.isToldOnTrail)
        idleMainLooper(1, TimeUnit.SECONDS)
        assertFalse(goal.isToldOnTrail)
    }
}
