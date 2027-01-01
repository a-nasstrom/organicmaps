package app.organicmaps.wear

import android.app.Application
import android.os.Looper
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute
import app.organicmaps.wear.protocol.WearRouter
import app.organicmaps.wear.protocol.gms.WearNavigationDataMapCodec
import app.organicmaps.wear.protocol.gms.WearNavigationDetailsDataMapCodec
import app.organicmaps.wear.route.RouteType
import com.google.android.gms.tasks.Tasks
import com.google.android.gms.wearable.CapabilityClient
import com.google.android.gms.wearable.CapabilityInfo
import com.google.android.gms.wearable.DataClient
import com.google.android.gms.wearable.DataItem
import com.google.android.gms.wearable.DataItemBuffer
import com.google.android.gms.wearable.DataMap
import com.google.android.gms.wearable.MessageClient
import com.google.android.gms.wearable.MessageEvent
import com.google.android.gms.wearable.Node
import com.google.android.gms.wearable.Wearable
import java.time.Duration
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
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

/**
 * The phone's state as it comes: a send lasts while it has no line, and with the wrist down its guidance is not asked
 * for, and nothing old is on the screen raised again.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class PhoneRouteStateTest {
    private val app = ApplicationProvider.getApplicationContext<Application>()

    private val capabilities = mock(CapabilityClient::class.java) { call ->
        when (call.method.name) {
            "addLocalCapability" -> Tasks.forResult<Void>(null).also { isAsked = true }
            "removeLocalCapability" -> Tasks.forResult<Void>(null).also { isAsked = false }
            "getCapability" -> Tasks.forResult(phone())
            "addListener" -> Tasks.forResult<Void>(null)
            "removeListener" -> Tasks.forResult(true)
            else -> RETURNS_DEFAULTS.answer(call)
        }
    }
    private val data = mock(DataClient::class.java) { call ->
        when (call.method.name) {
            "getDataItems" -> Tasks.forResult(state())
            "addListener" -> Tasks.forResult<Void>(null)
            "removeListener" -> Tasks.forResult(true)
            else -> RETURNS_DEFAULTS.answer(call)
        }
    }
    private val messages = mock(MessageClient::class.java) { call ->
        when (call.method.name) {
            "addListener" -> Tasks.forResult<Void>(null)
            "removeListener" -> Tasks.forResult(true)
            else -> RETURNS_DEFAULTS.answer(call)
        }
    }
    private val wearable = mockStatic(Wearable::class.java) { call ->
        when (call.method.name) {
            "getCapabilityClient" -> capabilities
            "getDataClient" -> data
            "getMessageClient" -> messages
            else -> RETURNS_DEFAULTS.answer(call)
        }
    }
    private val router = mockStatic(RouterNative::class.java) { call ->
        if (call.method.name == "nativePhoneRouteType") RouteType.BICYCLE.ordinal else RETURNS_DEFAULTS.answer(call)
    }
    private lateinit var route: PhoneRoute
    private var mode = WearNavigationMode.NAVIGATION
    private var line: WearRoute? = WearRoute(floatArrayOf(46f, 14f, 46.1f, 14.1f), WearRouter.BICYCLE)
    private var sentId = System.currentTimeMillis()
    private var isAutomatic = false

    private fun phone(): CapabilityInfo {
        val node = mock(Node::class.java) { if (it.method.name == "getId") "phone" else RETURNS_DEFAULTS.answer(it) }
        return mock(CapabilityInfo::class.java) {
            if (it.method.name == "getNodes") setOf(node) else RETURNS_DEFAULTS.answer(it)
        }
    }

    private fun state(): DataItemBuffer {
        val map = DataMap()
        WearNavigationDataMapCodec.encode(map, mode, line, sentId, isAutomatic = isAutomatic)
        val item = mock(DataItem::class.java) {
            when (it.method.name) {
                "getData" -> map.toByteArray()
                "getAssets" -> emptyMap<String, Any>()
                "freeze" -> it.mock
                else -> RETURNS_DEFAULTS.answer(it)
            }
        }
        return mock(DataItemBuffer::class.java) {
            when (it.method.name) {
                "getCount" -> 1
                "get" -> item
                else -> RETURNS_DEFAULTS.answer(it)
            }
        }
    }

    private fun idle(time: Duration = Duration.ZERO) = shadowOf(Looper.getMainLooper()).idleFor(time)

    private fun phoneChanges(mode: WearNavigationMode, line: WearRoute?, sentId: Long = this.sentId) {
        this.mode = mode
        this.line = line
        this.sentId = sentId
        val info = mock(CapabilityInfo::class.java) {
            if (it.method.name == "getName") {
                WearNavigationData.CAPABILITY_PHONE_APP
            } else {
                RETURNS_DEFAULTS.answer(it)
            }
        }
        route.onCapabilityChanged(info)
        idle()
    }

    private fun tell() {
        val map = DataMap()
        WearNavigationDetailsDataMapCodec.encode(map, WearNavigationDetails(metersToTurn = 120.0, metersLeft = 900.0))
        route.onMessageReceived(
            mock(MessageEvent::class.java) {
                when (it.method.name) {
                    "getPath" -> WearNavigationData.PATH_NAVIGATION_DETAILS
                    "getData" -> map.toByteArray()
                    else -> RETURNS_DEFAULTS.answer(it)
                }
            },
        )
    }

    @Before
    fun guided() {
        route = PhoneRoute(app)
        route.resume()
        idle()
        assertTrue(route.isNavigating)
    }

    @After
    fun tearDown() {
        route.pause()
        idle()
        router.close()
        wearable.close()
    }

    /** Planned again on the phone, then started: the same send, with no line while it is built. */
    @Test
    fun aSendLastsWhileItsRouteIsPlannedAgain() {
        val sent = line
        var arrived = 0
        route.onArrived = { ++arrived }
        phoneChanges(WearNavigationMode.NORMAL, null)
        assertNull(route.route)
        assertFalse(route.isNavigating)
        assertEquals(sentId, route.navigationId)
        phoneChanges(WearNavigationMode.NAVIGATION, sent)
        assertEquals(sent, route.route)
        assertTrue(route.isNavigating)
        assertEquals(0, arrived)
        phoneChanges(WearNavigationMode.NORMAL, null, sentId = 0L)
        assertEquals(0L, route.navigationId)
    }

    /** By the phone's switch: it arrives as any send, each start anew, without the tap of the user's own. */
    @Test
    fun aSendOfTheSwitchGivesNoTap() {
        val taps = route.arrivals
        var arrived = 0
        route.onArrived = { ++arrived }
        isAutomatic = true
        phoneChanges(WearNavigationMode.NAVIGATION, line, sentId + 1)
        assertTrue(route.isAutomatic)
        assertEquals(1, arrived)
        phoneChanges(WearNavigationMode.NAVIGATION, line, sentId + 1)
        assertEquals(2, arrived)
        assertEquals(taps, route.arrivals)
        isAutomatic = false
        phoneChanges(WearNavigationMode.NAVIGATION, line, sentId + 1)
        assertFalse(route.isAutomatic)
        assertEquals(taps + 1, route.arrivals)
    }

    /** Something is asked about first: the send arrives once, after it, also when the app was killed meanwhile. */
    @Test
    fun aHeldSendArrivesAfterwards() {
        var isHeld = true
        var arrived = 0
        fun listen() {
            route.isHeld = { isHeld }
            route.onArrived = { ++arrived }
        }
        listen()
        phoneChanges(WearNavigationMode.NAVIGATION, line, sentId + 1)
        route.takeIn()
        assertEquals(0, arrived)
        route.pause()
        route = PhoneRoute(app)
        listen()
        route.resume()
        idle()
        assertEquals(0, arrived)
        isHeld = false
        route.takeIn()
        route.takeIn()
        assertEquals(1, arrived)
    }

    /** Lost on the way: the phone navigates on, and ends it on the watch's word. */
    @Test
    fun theNavigationGoesOnWithoutALine() {
        phoneChanges(WearNavigationMode.NAVIGATION, null)
        assertTrue(route.isNavigating)
        assertTrue(route.canStopOnPhone)
        assertEquals(RouteType.BICYCLE, route.type)
        idle(Duration.ofMillis(WearNavigationData.PHONE_LOST_MS + 1))
        assertTrue(route.isPhoneLost)
        assertFalse(route.asksAboutLostPhone)
    }

    @Test
    fun thePhoneIsAskedOnlyWithTheScreenBright() {
        assertTrue(isAsked)
        route.isDimmed = true
        idle()
        assertFalse(isAsked)
        // Back in front with the wrist still down.
        route.pause()
        route.resume()
        idle()
        assertFalse(isAsked)
        route.isDimmed = false
        idle()
        assertTrue(isAsked)
        // Behind the watch face, whatever the screen.
        route.pause()
        route.isDimmed = true
        route.isDimmed = false
        idle()
        assertFalse(isAsked)
    }

    /** For the watch that goes on by itself when the phone is lost; of that line only. */
    @Test
    fun whatWasLeftStaysWithoutTheGuidance() {
        assertNull(route.metersLeft)
        tell()
        idle(Duration.ofMillis(WearNavigationData.PHONE_LOST_MS + 1))
        assertTrue(route.isPhoneLost)
        assertNull(route.details)
        assertEquals(900.0, route.metersLeft)
        phoneChanges(WearNavigationMode.NAVIGATION, WearRoute(floatArrayOf(46.6f, 14.3f, 46.7f, 14.3f), line!!.router))
        assertNull(route.metersLeft)
    }

    @Test
    fun noOldDistanceAfterTheWristWasDown() {
        tell()
        assertEquals(120.0, route.details?.metersToTurn)
        route.isDimmed = true
        assertNull(route.details)
        // Sent before the phone knew.
        tell()
        assertNull(route.details)
        route.isDimmed = false
        assertNull(route.details)
        tell()
        assertNotNull(route.details)
    }

    @Test
    fun theSilenceWithTheWristDownIsNotALostPhone() {
        val lost = Duration.ofMillis(WearNavigationData.PHONE_LOST_MS + 1)
        route.isDimmed = true
        idle(lost)
        assertFalse(route.isPhoneLost)
        route.isDimmed = false
        idle(lost)
        assertTrue(route.isPhoneLost)
    }

    private companion object {
        /**
         * The phone is told to send its guidance (WearNavigationData.CAPABILITY_ACTIVE_WATCH_UI). One for all the
         * tests, as the registry keeps the first one's client.
         */
        var isAsked = false
    }
}
