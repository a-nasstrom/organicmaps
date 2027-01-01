package app.organicmaps.wear.route

import android.content.Context
import android.os.Looper
import android.view.View
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.core.OtherWaysNative
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.ui.SpokenWays
import app.organicmaps.wear.ui.label
import app.organicmaps.wear.ui.spoken
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.time.Duration
import org.junit.After
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.RETURNS_DEFAULTS
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockStatic
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

// The other ways of the route planned: when they are looked for, told and gone. Instrumented, the core's bridge loads
// no library here.
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class OtherWaysTest {
    // The works of the router's thread, done one by one when the test wants it, and the calls of the core.
    private val works = ArrayDeque<() -> Unit>()
    private val calls = mutableListOf<String>()
    private val router =
        mock(RouterThread::class.java) { call ->
            when (call.method.name) {
                "run" -> {
                    @Suppress("UNCHECKED_CAST")
                    val work = call.arguments[0] as (Long) -> Any?

                    @Suppress("UNCHECKED_CAST")
                    val onResult = call.arguments[1] as (Any?) -> Unit
                    works.add { onResult(work(1L)) }
                }

                "cancel" -> calls.add("cancel")
            }
            RETURNS_DEFAULTS.answer(call)
        }

    // The core's ways of this route: longer by these minutes, found one at a time.
    private var left = listOf(9, 15)
    private var found = listOf<Int>()
    private val ways =
        mockStatic(OtherWaysNative::class.java) { call ->
            calls.add(call.method.name.removePrefix("native"))
            when (call.method.name) {
                "nativeFind" -> left.isNotEmpty().also {
                    found = found + left.take(1)
                    left = left.drop(1)
                }

                "nativeFound" -> bytes(found)

                "nativeChoose" -> {
                    val index = call.arguments[1] as Int
                    val minutes = found[index]
                    found = found.mapIndexed { i, other -> if (i == index) -minutes else other - minutes }
                    null
                }

                "nativeClear" -> null.also { found = emptyList() }

                "nativeKnownRoads" -> ""

                else -> RETURNS_DEFAULTS.answer(call)
            }
        }
    private val route =
        mockStatic(RouterNative::class.java) { call ->
            when (call.method.name) {
                "nativeRouteData" -> routeBytes()
                "nativeBreaks" -> DoubleArray(0)
                "nativeGround" -> IntArray(0)
                "nativeMissingMapsAlongRoute" -> emptyArray<String>()
                else -> RETURNS_DEFAULTS.answer(call)
            }
        }

    private var planned: RouteData? = null
    private val shown = mutableListOf<List<Int>>()
    private val chosen = mutableListOf<RouteData>()
    private val otherWays =
        OtherWays(router, { planned }) {
            planned = it.route
            chosen.add(it.route)
        }

    @Before
    fun plan() {
        planned = RouteData.read(routeBytes())
        otherWays.onFound = { all -> shown.add(all.ways.map { it.moreMinutes }) }
    }

    @After
    fun closeMocks() {
        ways.close()
        route.close()
    }

    private fun bytes(minutes: List<Int>): ByteArray {
        val buffer = ByteBuffer.allocate(BUFFER).order(ByteOrder.LITTLE_ENDIAN).putInt(minutes.size)
        minutes.forEach { more ->
            buffer.line(46.62f, 14.30f, 46.63f, 14.31f)
            // Its own parts.
            buffer.putInt(2)
            buffer.line(46.62f, 14.30f)
            buffer.line(46.625f, 14.305f, 46.63f, 14.31f)
            buffer.putInt(more)
        }
        return buffer.array().copyOf(buffer.position())
    }

    private fun routeBytes(): ByteArray {
        val buffer = ByteBuffer.allocate(BUFFER).order(ByteOrder.LITTLE_ENDIAN)
        buffer.line(46.62f, 14.30f, 46.63f, 14.31f)
        buffer.putDouble(1000.0).putDouble(900.0)
        buffer.line()
        buffer.putDouble(0.0).putDouble(0.0)
        // Neither heights nor surfaces.
        buffer.putInt(0).putDouble(0.0).putDouble(0.0).putInt(0).putInt(0).putInt(0).putInt(0).put(0)
        buffer.putDouble(900.0)
        return buffer.array().copyOf(buffer.position())
    }

    private fun ByteBuffer.line(vararg latLons: Float) {
        putInt(latLons.size / 2)
        latLons.forEach(::putFloat)
    }

    private fun workAll() {
        while (works.isNotEmpty()) works.removeFirst()()
    }

    private fun pass(seconds: Long) = shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(seconds))

    @Test
    fun nothingIsLookedForBeforeAsked() {
        assertTrue(otherWays.mayHaveWays)
        otherWays.drop()
        assertTrue(works.isEmpty())
        assertTrue(calls.isEmpty())
    }

    @Test
    fun theyComeOneAfterAnother() {
        otherWays.find()
        otherWays.find()
        assertEquals(1, works.size)
        works.removeFirst()()
        assertTrue(otherWays.isSearching)
        workAll()
        assertFalse(otherWays.isSearching)
        assertFalse(otherWays.tellsNone)
        assertEquals(listOf(listOf(9), listOf(9, 15)), shown)
        assertArrayEquals(floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f), otherWays.found.ways.last().line, 0f)
        // Found already: the button only opens the map.
        otherWays.find()
        assertTrue(works.isEmpty())
    }

    @Test
    fun noneIsToldForAMomentEachTimeAsked() {
        left = emptyList()
        repeat(2) {
            otherWays.find()
            workAll()
            assertTrue(otherWays.tellsNone)
            pass(seconds = 5)
            assertFalse(otherWays.tellsNone)
        }
        assertEquals(1, calls.count { it == "Find" })
        assertTrue(shown.isEmpty())
    }

    @Test
    fun aTrailHasNone() {
        planned = null
        assertFalse(otherWays.mayHaveWays)
        otherWays.find()
        assertTrue(works.isEmpty())
    }

    @Test
    fun droppedTheSearchEndsAndTellsNothing() {
        otherWays.find()
        works.removeFirst()()
        otherWays.drop()
        assertFalse(otherWays.isSearching)
        assertEquals(listOf(listOf(9), emptyList()), shown)
        workAll()
        assertEquals(1, calls.count { it == "Find" })
        assertTrue("cancel" in calls && "Clear" in calls)
        assertFalse(otherWays.tellsNone)
        assertTrue(otherWays.found.ways.isEmpty())
    }

    @Test
    fun chosenTheRouteTakesItsPlace() {
        otherWays.find()
        workAll()
        planned?.isApproachKnown = false
        otherWays.choose(1)
        workAll()
        assertSame(planned, chosen.single())
        assertFalse(chosen.single().isApproachKnown)
        assertEquals(listOf(-6, -15), shown.last())
        // And back.
        otherWays.choose(1)
        workAll()
        assertEquals(listOf(9, 15), shown.last())
        assertEquals(2, calls.count { it == "Choose" })
    }

    @Test
    fun chosenDuringTheSearchItGoesOnAfter() {
        otherWays.find()
        works.removeFirst()()
        otherWays.choose(0)
        // Only one at a time.
        otherWays.choose(0)
        workAll()
        assertEquals(1, calls.count { it == "Choose" })
        assertFalse(otherWays.isSearching)
        assertEquals(2, otherWays.found.ways.size)
    }

    @Test
    fun goWaitsForTheWayChosen() {
        otherWays.find()
        works.removeFirst()()
        assertFalse(otherWays.isAwaited {})
        otherWays.choose(0)
        var starts = 0
        assertTrue(
            otherWays.isAwaited {
                assertEquals(1, chosen.size)
                ++starts
            },
        )
        workAll()
        assertEquals(1, starts)
        // The start ends the search.
        assertEquals(1, calls.count { it == "Find" })
    }

    @Test
    fun aWayTakenTooLateIsNotShown() {
        otherWays.find()
        workAll()
        otherWays.choose(0)
        otherWays.isAwaited { error("Another route is planned") }
        planned = RouteData.read(routeBytes())
        workAll()
        assertTrue(chosen.isEmpty())
        assertFalse(otherWays.isAwaited {})
    }

    @Test
    fun theDifferenceHasItsSign() {
        val context = ApplicationProvider.getApplicationContext<Context>()
        val texts =
            mockStatic(WearMapNative::class.java) { call -> call.arguments[0] }.use {
                listOf(75, -9, 0).map {
                    OtherWay(FloatArray(0), it).let { way -> way.label(context) to way.spoken(context) }
                }
            }
        assertEquals(
            listOf(
                "+1 h 15 min" to "Other way, 1 h 15 min longer",
                "−9 min" to "Other way, 9 min shorter",
                "0 min" to "Other way, same time",
            ),
            texts,
        )
    }

    // An action of the map for each, gone with it.
    @Test
    fun theScreenReaderChoosesThem() {
        val map = View(ApplicationProvider.getApplicationContext())
        val taken = mutableListOf<Int>()
        val spoken = SpokenWays(taken::add)

        fun actions() = map.createAccessibilityNodeInfo().actionList.mapNotNull { it.label?.toString() }
        spoken.tell(map, FoundWays(bytes(listOf(9))))
        spoken.tell(map, FoundWays(bytes(listOf(9, -4))))
        assertEquals(listOf("Other way, 9 min longer", "Other way, 4 min shorter"), actions())
        val last = map.createAccessibilityNodeInfo().actionList.last { it.label != null }
        assertTrue(map.performAccessibilityAction(last.id, null))
        assertEquals(listOf(1), taken)
        spoken.tell(map, FoundWays())
        assertTrue(actions().isEmpty())
    }

    private companion object {
        const val BUFFER = 1024
    }
}
