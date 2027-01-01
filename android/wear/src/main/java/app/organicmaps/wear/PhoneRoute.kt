package app.organicmaps.wear

import android.content.Context
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute
import app.organicmaps.wear.protocol.WearRouter
import app.organicmaps.wear.protocol.gms.WearNavigationDataMapCodec
import app.organicmaps.wear.protocol.gms.WearNavigationDetailsDataMapCodec
import app.organicmaps.wear.route.RouteType
import com.google.android.gms.wearable.CapabilityClient
import com.google.android.gms.wearable.CapabilityInfo
import com.google.android.gms.wearable.DataClient
import com.google.android.gms.wearable.DataEventBuffer
import com.google.android.gms.wearable.DataMap
import com.google.android.gms.wearable.DataMapItem
import com.google.android.gms.wearable.MessageClient
import com.google.android.gms.wearable.MessageEvent
import com.google.android.gms.wearable.PutDataRequest
import com.google.android.gms.wearable.Wearable

/**
 * The phone's route and navigation, as PhoneLink's routeState and details on watchOS: the route of the phone's state
 * item and, while it navigates, the details it sends to the watches whose app is in front (the active UI capability).
 * Only what the user sent from the phone counts (the owner's decision B3): an older phone app, which sends without
 * that, is ignored, and so is a route by car or public transport an older phone app still sends (C10). Listened to
 * while the app is in front; the route is kept. Main thread.
 */
internal class PhoneRoute(context: Context) :
    DataClient.OnDataChangedListener,
    MessageClient.OnMessageReceivedListener,
    CapabilityClient.OnCapabilityChangedListener {
    private val app = context.applicationContext
    private val dataClient = Wearable.getDataClient(app)
    private val messageClient = Wearable.getMessageClient(app)
    private val capabilityClient = Wearable.getCapabilityClient(app)
    private val activeUi = ActiveWearUiCapabilityRegistry.get(app)
    private val link = PhoneLink(app)
    private val memory = PhoneRouteMemory(app.getSharedPreferences(PhoneRouteMemory.PREFS, Context.MODE_PRIVATE))
    private val ui = WearNavigationUiState()
    private val main = Handler(Looper.getMainLooper())
    private val expire = Runnable { if (ui.expireDetails()) details = null }

    // Only a phone that says it is here every 2 s, also without a position, is judged by silence: an older one is not.
    private val lose =
        Runnable {
            if (ui.resumed && isNavigating && phoneLink >= WearNavigationData.PHONE_LINK_ALIVE) isPhoneLost = true
        }
    private var refreshes = 0

    /**
     * The route the phone plans or follows, as sent; null without one or without the phone, and while the phone plans
     * what it sent again or looks for a lost route: the send (navigationId) lasts through that.
     */
    var route by mutableStateOf<WearRoute?>(null)
        private set

    /** The route's way of travel, on foot or by bicycle, as the watch follows it; the last one's without a line. */
    var type = RouteType.PEDESTRIAN
        private set

    var isNavigating by mutableStateOf(false)
        private set

    /** What the phone sent, by its id (WearNavigationData.KEY_NAVIGATION_ID); 0 when nothing is sent. */
    var navigationId by mutableStateOf(0L)
        private set

    /** Sent by the phone's switch (WearNavigationData.KEY_AUTOMATIC): nothing is asked and no tap is given. */
    var isAutomatic = false
        private set

    /** What the phone sent as the watch tells it apart (phoneRouteKey); null while it is not known. */
    var navigationKey: Long? = null
        private set

    /** What the phone's side of the link knows (WearNavigationData.KEY_PHONE_LINK); 1 from an older phone. */
    private var phoneLink = 1

    private val sentRoute get() = WearNavigationData.sentRoute(seenAt, System.currentTimeMillis())

    /** The phone navigates what it sent, and ends it on the watch's word. */
    val canStopOnPhone: Boolean get() = isNavigating && navigationId != 0L

    /**
     * A route the user sent from the phone came, not taken in by the watch before (PhoneRouteMemory.arrived): each send
     * is one, the same route sent again too.
     */
    var onArrived: (() -> Unit)? = null

    /** Something is asked about first: what comes meanwhile is not taken in, also over a relaunch, until [takeIn]. */
    var isHeld: () -> Boolean = { false }

    /** Counts the user's sends that came: each gives a tap on the wrist, the same route sent again too. */
    var arrivals by mutableIntStateOf(0)
        private set

    /**
     * What the phone sent is asked about (wearos P2-6): only a send within WearNavigationData.SEND_ASKED_MS, judged as
     * it comes and again as the app comes to the front. An older one, read as the app opens late or reaching a second
     * watch late, is shown when the watch is free and stays in the menu, never asked about: the newest state wins.
     */
    var asksAboutSend by mutableStateOf(false)
        private set

    /**
     * What the phone answered to the user, a string resource (AppState.phoneMessage): told only while the app is in
     * front, and gone as it leaves; opened again, the app shows the phone as it is now, not a queue of old answers.
     */
    var message: Int?
        get() = shownMessage
        set(value) {
            if (value == null || ui.resumed) shownMessage = value
        }
    private var shownMessage by mutableStateOf<Int?>(null)

    /**
     * The phone navigates what it sent, but nothing came from it for WearNavigationData.PHONE_LOST_MS since the app
     * came to the front: out of reach. Its details or its alive packet come every 2 s also without a position; an older
     * phone, which sends no alive packet, is never judged so. The watch offers to go on by itself; anything from the
     * phone ends it.
     */
    var isPhoneLost by mutableStateOf(false)
        private set

    /** The user answered the lost phone's question: not asked again until the phone is back and lost anew. */
    var isLostAnswered by mutableStateOf(false)
        private set

    // Without a line there is nothing to go on along.
    val asksAboutLostPhone: Boolean get() = isPhoneLost && !isLostAnswered && route != null

    fun answerLostPhone() {
        isLostAnswered = true
    }

    /** The phone's last guidance while it navigates, gone when none came for a while. */
    var details by mutableStateOf<WearNavigationDetails?>(null)
        private set

    /**
     * What the phone had left of [route] when it last told, null when it has not: kept without its [details], for the
     * watch that goes on by itself.
     */
    var metersLeft: Double? = null
        private set

    /** The route or the navigation changed. */
    var onChanged: (() -> Unit)? = null

    /** The phone's state was read, changed or not. */
    var onRead: (() -> Unit)? = null

    /** The phone's last word on what it sent: its state item's time, or its packets since. */
    var seenAt = 0L
        private set

    /**
     * The wrist is down: the screen tells nothing of the phone's guidance, so the phone sends none, and its silence is
     * not counted. The last details go at once: raised again, the screen shows no old distance.
     */
    var isDimmed = false
        set(value) {
            if (field == value) return
            field = value
            if (ui.resumed) listenToGuidance()
        }

    fun resume() {
        val generation = ui.resume()
        asksAboutSend = WearNavigationData.isRecentSend(navigationId, System.currentTimeMillis())
        // Kept from an earlier time in front, its phone silent since: gone, also when the phone cannot be read now.
        if (navigationId != 0L && sentRoute == WearNavigationData.SentRoute.GONE) {
            apply(WearNavigationMode.NORMAL, null, UNSENT)
        }
        heard()
        messageClient.addListener(this).addOnSuccessListener {
            if (ui.isCurrent(generation)) {
                if (!isDimmed) activeUi.activate(this)
            } else if (!ui.resumed) {
                messageClient.removeListener(this)
            }
        }
        // Listening first: a change between the read and the listener is not missed.
        dataClient
            .addListener(this, ALL_STATES, DataClient.FILTER_LITERAL)
            .addOnSuccessListener { if (ui.isCurrent(generation)) refresh() }
            .addOnFailureListener { Log.w(TAG, "Cannot listen for the phone's route", it) }
        capabilityClient.addListener(this, WearNavigationData.CAPABILITY_PHONE_APP)
    }

    fun pause() {
        ui.pause()
        ++refreshes
        main.removeCallbacks(expire)
        main.removeCallbacks(lose)
        isPhoneLost = false
        shownMessage = null
        details = null
        dataClient.removeListener(this)
        messageClient.removeListener(this)
        capabilityClient.removeListener(this, WearNavigationData.CAPABILITY_PHONE_APP)
        activeUi.deactivate(this)
    }

    private fun listenToGuidance() {
        main.removeCallbacks(lose)
        if (!isDimmed) {
            activeUi.activate(this)
            main.postDelayed(lose, WearNavigationData.PHONE_LOST_MS)
            return
        }
        activeUi.deactivate(this)
        main.removeCallbacks(expire)
        ui.expireDetails()
        details = null
    }

    /**
     * The phone ends this navigation, as by its own Stop; told whether the phone could be reached within
     * WearNavigationData.STOP_WAIT_MS; the phone drops a stop older than the shorter STOP_ACCEPT_MS. An answer that
     * comes while the app is away is not told (message).
     */
    fun stopOnPhone(onDone: (Boolean) -> Unit) {
        // Timed only for a phone that reads it: an older one takes exactly 8 bytes.
        val request = WearNavigationData.stopRequestFor(navigationId, phoneLink, System.currentTimeMillis())
        link.request(WearNavigationData.PATH_STOP_NAVIGATION, request, WearNavigationData.STOP_WAIT_MS) { answer ->
            onDone(answer != null)
        }
    }

    override fun onDataChanged(events: DataEventBuffer) {
        if (ui.resumed && NavigationStateSource.requiresRefresh(events)) refresh()
    }

    override fun onCapabilityChanged(capability: CapabilityInfo) {
        if (ui.resumed && capability.name == WearNavigationData.CAPABILITY_PHONE_APP) refresh()
    }

    override fun onMessageReceived(event: MessageEvent) {
        // Sent before the phone knew.
        if (isDimmed) return
        if (event.path == WearNavigationData.PATH_NAVIGATION_ALIVE) {
            if (ui.resumed && isNavigating) heardNow()
            return
        }
        if (event.path != WearNavigationData.PATH_NAVIGATION_DETAILS) return
        val received =
            try {
                WearNavigationDetailsDataMapCodec.decode(DataMap.fromByteArray(event.data))
            } catch (e: IllegalArgumentException) {
                Log.w(TAG, "Cannot read the phone's guidance", e)
                null
            } ?: return
        if (ui.acceptDetails(received)) {
            details = received
            received.metersLeft?.let { metersLeft = it }
            main.removeCallbacks(expire)
            main.postDelayed(expire, DETAILS_STALE_MS)
            heardNow()
        }
    }

    // The state of the phone that answers, as the old navigation screen read it.
    private fun refresh() {
        val generation = ++refreshes
        capabilityClient
            .getCapability(WearNavigationData.CAPABILITY_PHONE_APP, CapabilityClient.FILTER_REACHABLE)
            .addOnSuccessListener { capability ->
                if (generation != refreshes) return@addOnSuccessListener
                val phone = NavigationStateSource.selectCompanion(capability.nodes)
                if (phone == null) apply(null, null, UNSENT) else read(phone.id, generation)
            }.addOnFailureListener { if (generation == refreshes) apply(null, null, UNSENT) }
    }

    private fun read(phone: String, generation: Int) {
        dataClient.getDataItems(stateUri(phone), DataClient.FILTER_LITERAL).addOnSuccessListener { items ->
            val map =
                try {
                    // A node owns one item at a path: anything else is no state.
                    if (items.count == 1) DataMapItem.fromDataItem(items[0]).dataMap else null
                } catch (e: IllegalStateException) {
                    Log.w(TAG, "Cannot read the phone's route", e)
                    null
                } finally {
                    items.release()
                }
            if (generation == refreshes) {
                apply(
                    map?.let(WearNavigationDataMapCodec::decode),
                    map?.let(WearNavigationDataMapCodec::decodeRoute),
                    map?.let(::Send) ?: UNSENT,
                )
            }
        }
    }

    // What the state says of the send itself.
    private class Send(val id: Long, val phoneLink: Int, val seenAt: Long, val isAutomatic: Boolean) {
        constructor(map: DataMap) : this(
            WearNavigationDataMapCodec.decodeNavigationId(map),
            WearNavigationDataMapCodec.decodePhoneLink(map),
            WearNavigationDataMapCodec.decodeSeenAt(map),
            WearNavigationDataMapCodec.decodeAutomatic(map),
        )
    }

    private fun apply(state: WearNavigationMode?, stateRoute: WearRoute?, send: Send) {
        // The phone out of reach for a while, its state unreadable: what it sent stays until it says otherwise.
        if (state == null && navigationId != 0L) return
        phoneLink = send.phoneLink
        isAutomatic = send.isAutomatic
        seenAt = lastWord(send)
        val newId = if (isTaken(stateRoute)) send.id else 0L
        navigationKey = phoneRouteKey(state, newId)
        // Unsent, there is nothing.
        val isSent = newId != 0L
        val newRoute = stateRoute.takeIf { isSent }
        val mode = if (isSent) state ?: WearNavigationMode.NORMAL else WearNavigationMode.NORMAL
        ui.setMode(mode)
        if (mode == WearNavigationMode.NORMAL) details = null
        val navigating = mode == WearNavigationMode.NAVIGATION
        newRoute?.let { sent -> type(sent.router) }?.let { type = it }
        if (newRoute != route || navigating != isNavigating || newId != navigationId) {
            route = newRoute
            isNavigating = navigating
            navigationId = newId
            metersLeft = null
            onChanged?.invoke()
        }
        // The phone's state read: it is there.
        if (state != null) heard()
        onRead?.invoke()
        takeIn()
    }

    /** What the phone sent arrives, when it is new to the watch and nothing holds it. */
    fun takeIn() {
        if (!isHeld() && memory.arrived(navigationKey, route != null)) arrived()
    }

    // The packets of the same send may be newer than its item.
    private fun lastWord(send: Send): Long = if (send.id == navigationId) maxOf(seenAt, send.seenAt) else send.seenAt

    private fun arrived() {
        asksAboutSend = WearNavigationData.isRecentSend(navigationId, System.currentTimeMillis())
        if (!isAutomatic) ++arrivals
        onArrived?.invoke()
    }

    // Of a kind the watches do not have, or its phone silent for too long: as if nothing were sent.
    private fun isTaken(sent: WearRoute?): Boolean =
        sentRoute != WearNavigationData.SentRoute.GONE && (sent == null || type(sent.router) != null)

    // A packet of its navigation: what it sent is its state now.
    private fun heardNow() {
        seenAt = System.currentTimeMillis()
        heard()
    }

    // Anything from the phone: it is back, and the time to count it lost starts again.
    private fun heard() {
        isPhoneLost = false
        isLostAnswered = false
        main.removeCallbacks(lose)
        if (!isDimmed) main.postDelayed(lose, WearNavigationData.PHONE_LOST_MS)
    }

    /** The user hid what the phone sent on the watch: not shown again by itself until the phone ends it. */
    fun hide() = memory.hide(navigationKey)

    /**
     * Not shown by itself: the user hid it, or its phone has been silent for an hour and it may be no one's route any
     * more. It stays in the menu, and on the map if it is there already: the phone may have died on the way.
     */
    val isHidden: Boolean
        get() = memory.isHidden(navigationKey) || sentRoute != WearNavigationData.SentRoute.CURRENT

    companion object {
        /**
         * The watch's way of travel for the phone's, as the core decides it for both watches (only on foot and by
         * bicycle); null for a route the watch does not take.
         */
        fun type(router: WearRouter): RouteType? = RouteType.of(RouterNative.nativePhoneRouteType(router.ordinal))

        private const val TAG = "PhoneRoute"
        private val UNSENT = Send(id = 0L, phoneLink = 1, seenAt = 0L, isAutomatic = false)

        // The phone sends its guidance every second or so: after this its last is old.
        private const val DETAILS_STALE_MS = 5_000L

        private val ALL_STATES: Uri = stateUri("*")

        private fun stateUri(authority: String): Uri = Uri
            .Builder()
            .scheme(PutDataRequest.WEAR_URI_SCHEME)
            .authority(authority)
            .path(WearNavigationData.PATH_NAVIGATION_STATE)
            .build()
    }
}
