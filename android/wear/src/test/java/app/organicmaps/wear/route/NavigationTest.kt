package app.organicmaps.wear.route

import app.organicmaps.wear.ui.shares
import java.nio.ByteBuffer
import java.nio.ByteOrder
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class NavigationTest {
    /** The layout of WearRouter::Update. */
    @Test
    fun readsTheGuidanceOnTheRoute() {
        val state = NavigationState.read(state(flags = ON_ROUTE or SNAPPED, street = "Carrer de la Cúria"))!!
        assertTrue(state.onRoute)
        assertFalse(state.isFinished || state.isStopReached || state.isWrongWay || state.isOffRoute)
        assertFalse(state.isOnApproach)
        assertEquals(Notice.TURN, state.notice)
        assertEquals(Turn.LEFT, state.turn)
        assertEquals(Turn.SHARP_RIGHT, state.thenTurn)
        assertEquals(2, state.roundaboutExit)
        assertEquals(
            listOf(120.0, 900.0, 700.0, 850.0, 0.25),
            state.run {
                listOf(metersToTurn, metersLeft, secondsLeft, routeMetersLeft, completion)
            },
        )
        assertEquals(NavigationState.Snap(42.5, 1.5, 90.0), state.snap)
        assertEquals("Carrer de la Cúria", state.nextStreet)
        assertEquals("Turn left.", state.voiceText)
    }

    @Test
    fun offTheRouteThereIsNoPointOnIt() {
        val state = NavigationState.read(state(flags = OFF_ROUTE))!!
        assertTrue(state.isOffRoute)
        assertFalse(state.onRoute)
        assertNull(state.snap)
        assertEquals(60.0, state.rejoinMeters, 0.0)
        assertEquals(270.0, state.rejoinCourse, 0.0)
    }

    /** Against the route the user is on its line, but is not turned along it. */
    @Test
    fun wrongWayHasNoCourse() {
        val state = NavigationState.read(state(flags = ON_ROUTE or WRONG_WAY or SNAPPED))!!
        assertTrue(state.isWrongWay)
        assertEquals(-1.0, state.snap!!.course, 0.0)
    }

    @Test
    fun noRouteIsNull() = assertNull(NavigationState.read(ByteArray(0)))

    /** The ordinals cross from the core: WatchTurn of the watch apps and RouteFollower::Notice. */
    @Test
    fun turnsMatchTheCore() {
        assertEquals(17, Turn.entries.size)
        assertEquals(7, Notice.entries.size)
        val left = setOf(Turn.LEFT, Turn.SHARP_LEFT, Turn.SLIGHT_LEFT, Turn.U_TURN_LEFT, Turn.EXIT_HIGHWAY_LEFT)
        assertEquals(left, Turn.entries.filter { it.side == Turn.Side.LEFT }.toSet())
        assertEquals(left.size, Turn.entries.count { it.side == Turn.Side.RIGHT })
    }

    @Test
    fun ascentLeftCountsTheWayAhead() {
        val elevation =
            Elevation(
                distances = floatArrayOf(0f, 100f, 200f, 300f, 400f),
                // Up 20, down 10, 3 of noise, up 30.
                altitudes = floatArrayOf(100f, 120f, 110f, 113f, 140f),
                ascent = 50.0,
                descent = 10.0,
                minAltitude = 100,
                maxAltitude = 140,
                hikingGrade = 1,
                cyclingGrade = 1,
            )
        assertEquals(50.0, elevation.ascentLeft(400.0), 0.0)
        assertEquals(30.0, elevation.ascentLeft(200.0), 0.0)
        assertEquals(0.0, elevation.ascentLeft(0.0), 0.0)
    }

    @Test
    fun sharesAreTheLargestFirstWithoutCrumbs() {
        assertEquals(listOf(2 to 0.745, 0 to 0.25), shares(listOf(250.0, 5.0, 745.0, 0.0)))
        assertTrue(shares(listOf(0.0, 0.0)).isEmpty())
    }

    private fun state(flags: Int, street: String = ""): ByteArray {
        val text = street.toByteArray()
        return ByteBuffer
            .allocate(Int.SIZE_BYTES * INTS + Double.SIZE_BYTES * DOUBLES + text.size + VOICE.size)
            .order(ByteOrder.LITTLE_ENDIAN)
            .apply {
                listOf(flags, Notice.TURN.ordinal, Turn.LEFT.ordinal, Turn.SHARP_RIGHT.ordinal, 2).forEach(::putInt)
                listOf(120.0, 900.0, 700.0, 850.0, 0.25, 42.5, 1.5, 90.0, 60.0, 270.0).forEach(::putDouble)
                putInt(text.size)
                put(text)
                putInt(VOICE.size)
                put(VOICE)
            }.array()
    }

    private companion object {
        const val INTS = 7
        const val DOUBLES = 10
        val VOICE = "Turn left.".toByteArray()
        const val ON_ROUTE = 1
        const val WRONG_WAY = 1 shl 3
        const val SNAPPED = 1 shl 4
        const val OFF_ROUTE = 1 shl 5
    }
}
