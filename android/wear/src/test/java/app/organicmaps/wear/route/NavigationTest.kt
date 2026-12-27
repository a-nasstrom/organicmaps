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
        assertEquals(TO_STOP, state.metersToStop!!, 0.0)
        assertEquals("Carrer de la Cúria", state.nextStreet)
        assertEquals("Turn left.", state.voiceText)
        // To the finish with the rests, last.
        assertEquals(ARRIVAL, state.arrivalSeconds!!, 0.0)
    }

    /**
     * Run G6: the sunset's notice waits until it can be seen, then begins its 8 s: not before the first state, not over
     * the way back or the wrong way, another notice or a close turn.
     */
    @Test
    fun aNoticeWaitsUntilItCanBeSeen() {
        val onRoute = NavigationState.read(state(flags = ON_ROUTE))!!
        assertFalse(mayTellPassing(null, isRerouting = false, isPassing = false, mayOverTurn = true))
        assertTrue(mayTellPassing(onRoute, isRerouting = false, isPassing = false, mayOverTurn = true))
        assertFalse(mayTellPassing(onRoute, isRerouting = false, isPassing = false, mayOverTurn = false))
        assertFalse(mayTellPassing(onRoute, isRerouting = true, isPassing = false, mayOverTurn = true))
        assertFalse(mayTellPassing(onRoute, isRerouting = false, isPassing = true, mayOverTurn = true))
        val off = NavigationState.read(state(flags = OFF_ROUTE))!!
        assertFalse(mayTellPassing(off, isRerouting = false, isPassing = false, mayOverTurn = true))
        val wrongWay = NavigationState.read(state(flags = ON_ROUTE or WRONG_WAY))!!
        assertFalse(mayTellPassing(wrongWay, isRerouting = false, isPassing = false, mayOverTurn = true))
    }

    /** The arrival shown: the watch's own while it guides, else the phone's time left, else none; as on watchOS. */
    @Test
    fun arrivalShownIsTheWatchsElseThePhones() {
        val own = NavigationState.read(state(flags = ON_ROUTE))!!
        assertEquals(1200.0, shownArrivalSeconds(own, 1200.0, 600.0)!!, 0.0)
        assertEquals(600.0, shownArrivalSeconds(null, 0.0, 600.0)!!, 0.0)
        assertNull(shownArrivalSeconds(null, 0.0, null))
    }

    @Test
    fun offTheRouteThereIsNoPointOnIt() {
        val state = NavigationState.read(state(flags = OFF_ROUTE))!!
        assertTrue(state.isOffRoute)
        assertFalse(state.onRoute)
        assertNull(state.snap)
        assertEquals(60.0, state.rejoinMeters, 0.0)
        assertEquals(270.0, state.rejoinCourse, 0.0)
        assertEquals(60.0, state.metersToRoute!!, 0.0)
        assertNull(NavigationState.read(state(flags = ON_ROUTE))!!.metersToRoute)
    }

    /** Against the route the user is on its line, turned as the core tells: back along it. */
    @Test
    fun wrongWayHasTheCoresCourse() {
        val state = NavigationState.read(state(flags = ON_ROUTE or WRONG_WAY or SNAPPED))!!
        assertTrue(state.isWrongWay)
        assertEquals(NavigationState.read(state(flags = ON_ROUTE or SNAPPED))!!.snap, state.snap)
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

    /** WriteElevation's layout: each point's distance, height and climb from the start, then the totals. */
    @Test
    fun elevationIsReadWithItsClimb() {
        val buffer = ByteBuffer.allocate(4 + 3 * 3 * 4 + 8 + 8 + 4 * 4).order(ByteOrder.LITTLE_ENDIAN)
        buffer.putInt(3)
        for ((distance, altitude, climb) in listOf(
            Triple(0f, 100f, 0f),
            Triple(100f, 120f, 20f),
            Triple(200f, 110f, 20f),
        )) {
            buffer.putFloat(distance).putFloat(altitude).putFloat(climb)
        }
        buffer.putDouble(20.0).putDouble(10.0).putInt(100).putInt(120).putInt(1).putInt(2)
        buffer.flip()
        val elevation = Elevation.read(buffer)!!
        assertEquals(listOf(0f, 100f, 200f), elevation.distances.toList())
        assertEquals(listOf(100f, 120f, 110f), elevation.altitudes.toList())
        assertEquals(listOf(0f, 20f, 20f), elevation.cumAscents.toList())
        assertEquals(20.0, elevation.ascent, 0.0)
        assertEquals(2, elevation.cyclingGrade)
        assertEquals(0, buffer.remaining())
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
                putDouble(if (flags and ON_ROUTE == 0) 60.0 else Double.NaN)
                putDouble(if (flags and ON_ROUTE == 0) Double.NaN else TO_STOP)
                putInt(text.size)
                put(text)
                putInt(VOICE.size)
                put(VOICE)
                putDouble(ARRIVAL)
            }.array()
    }

    private companion object {
        const val INTS = 7
        const val DOUBLES = 13
        const val ARRIVAL = 840.0
        const val TO_STOP = 330.0
        val VOICE = "Turn left.".toByteArray()
        const val ON_ROUTE = 1
        const val WRONG_WAY = 1 shl 3
        const val SNAPPED = 1 shl 4
        const val OFF_ROUTE = 1 shl 5
    }
}
