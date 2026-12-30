package app.organicmaps.wear.route

import app.organicmaps.wear.core.DraftNative
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import java.nio.ByteBuffer
import java.nio.ByteOrder
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.RETURNS_DEFAULTS
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockStatic
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.shadows.ShadowSystemClock

/** What the holder of a route by points does around the core's rules, which its own tests are of. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class RouteDraftTest {
    private val calls = ArrayList<String>()
    private val natives =
        listOf(
            mockStatic(DraftNative::class.java) { call ->
                calls += call.method.name
                when (call.method.name) {
                    "nativeCreate" -> CORE
                    "nativeButtonGuardSeconds" -> 0.5
                    "nativeSetUser", "nativeSetLeg" -> true
                    "nativeTakeAwaited" -> awaited
                    "nativeIsAwaited" -> isLegAwaited
                    "nativeState" -> state()
                    "nativeLines" -> ByteArray(0)
                    else -> RETURNS_DEFAULTS.answer(call)
                }
            },
            mockStatic(RouterNative::class.java),
        )
    private val legs = ArrayList<(Long?) -> Unit>()
    private val router = mock(RouterThread::class.java) { call ->
        if (call.method.name == "run") {
            @Suppress("UNCHECKED_CAST")
            legs += call.arguments[1] as (Long?) -> Unit
        }
        RETURNS_DEFAULTS.answer(call)
    }
    private val navigator = mock(Navigator::class.java)
    private val workout = mock(Workout::class.java)
    private val model = mock(MapModel::class.java)
    private lateinit var draft: RouteDraft

    // The core's answers.
    private var isEmpty = false
    private var cross = DraftCross.ASK
    private var hasLeg = false
    private var awaited = -1
    private var isLegAwaited = true

    @Before
    fun start() {
        `when`(navigator.phase).thenReturn(Navigator.Phase.IDLE)
        `when`(navigator.type).thenReturn(RouteType.PEDESTRIAN)
        `when`(navigator.workout).thenReturn(workout)
        `when`(navigator.router).thenReturn(router)
        `when`(model.myPosition()).thenReturn(46.62 to 14.30)
        draft = RouteDraft(navigator, model, mock(MapRenderer::class.java), 1f, { true }, {})
        draft.start(Navigator.Point("A", 46.63, 14.31))
    }

    @After
    fun closeMocks() = natives.forEach { it.close() }

    private fun state(): ByteArray {
        val buffer = ByteBuffer.allocate(BUFFER_SIZE).order(ByteOrder.LITTLE_ENDIAN)

        fun flags(vararg values: Int) = values.forEach { buffer.put(it.toByte()) }
        flags(1, if (isEmpty) 1 else 0, 1, 0, 0, 0, cross.ordinal)
        // The card, its three empty texts.
        flags(0, 0, 0, 1, 0, 0, 0, 0)
        repeat(3) { buffer.putInt(0) }
        // No marks, no pin.
        buffer.putInt(0)
        flags(0, if (hasLeg) 1 else 0)
        if (hasLeg) buffer.putInt(LEG).putDouble(46.62).putDouble(14.30).putDouble(46.63).putDouble(14.31)
        return buffer.array().copyOf(buffer.position())
    }

    @Test
    fun itIsOnTheMapOnlyWithNothingElseGoingOn() {
        assertTrue(draft.isOpen)
        assertNotNull(draft.shown)
        `when`(navigator.phase).thenReturn(Navigator.Phase.PREVIEW)
        draft.routeChanged()
        assertFalse(draft.isOpen)
        assertNull(draft.shown)
        // Kept to come back to.
        assertTrue(draft.exists)
        `when`(navigator.phase).thenReturn(Navigator.Phase.IDLE)
        draft.routeChanged()
        assertTrue(draft.isOpen)
        `when`(workout.isRunning).thenReturn(true)
        draft.routeChanged()
        assertFalse(draft.isOpen)
        assertTrue(draft.exists)
        `when`(navigator.phase).thenReturn(Navigator.Phase.NAVIGATING)
        draft.routeChanged()
        assertFalse(draft.exists)
    }

    @Test
    fun theButtonThatBecameAnotherWaits() {
        ShadowSystemClock.advanceBy(java.time.Duration.ofSeconds(5))
        assertFalse(draft.isButtonGuarded)
        draft.accept()
        assertTrue(draft.isButtonGuarded)
        ShadowSystemClock.advanceBy(java.time.Duration.ofMillis(400))
        assertTrue(draft.isButtonGuarded)
        ShadowSystemClock.advanceBy(java.time.Duration.ofMillis(200))
        assertFalse(draft.isButtonGuarded)
    }

    @Test
    fun theCross() {
        draft.close()
        assertTrue(draft.isAsking)
        assertTrue(draft.exists)
        cross = DraftCross.BACK
        draft.remove()
        draft.close()
        assertTrue("nativeBack" in calls)
        cross = DraftCross.END
        draft.remove()
        draft.close()
        assertFalse(draft.exists)
        assertFalse(draft.isAsking)
        assertTrue("nativeDestroy" in calls)
    }

    @Test
    fun withoutPointsItIsGone() {
        isEmpty = true
        draft.remove()
        assertFalse(draft.exists)
        assertNull(draft.state)
    }

    @Test
    fun oneLegIsLookedForAtATime() {
        assertEquals(0, legs.size)
        hasLeg = true
        draft.accept()
        draft.accept()
        assertEquals(1, legs.size)
        hasLeg = false
        legs.last()(FOUND)
        assertTrue("nativeSetLeg" in calls)
        assertEquals(1, legs.size)
    }

    /** Its memory is the core's: given back. */
    @Test
    fun theLegOfADroppedDraftIsLetGo() {
        hasLeg = true
        draft.accept()
        draft.drop()
        draft.start(Navigator.Point("A", 46.63, 14.31))
        assertEquals(1, legs.size)
        legs.first()(FOUND)
        assertTrue("nativeDropLeg" in calls)
        assertFalse("nativeSetLeg" in calls)
        // The new one's is next.
        assertEquals(2, legs.size)
    }

    @Test
    fun thePositionWaitedForIsToldOnce() {
        val told = ArrayList<Boolean>()
        draft.onAwaited = { told += it }
        draft.userMoved()
        assertTrue(told.isEmpty())
        awaited = 1
        draft.userMoved()
        assertEquals(listOf(true), told)
        // Not while its route is planned.
        `when`(navigator.phase).thenReturn(Navigator.Phase.BUILDING)
        draft.userMoved()
        assertEquals(1, told.size)
    }

    private companion object {
        const val CORE = 7L
        const val LEG = 3
        const val FOUND = 9L
        const val BUFFER_SIZE = 200
    }
}
