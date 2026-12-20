package app.organicmaps.wear

import android.content.Context
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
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
 * that, is ignored. Listened to while the app is in front; the route is kept. Main thread.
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
    private var refreshes = 0

    /** The route the phone plans or follows, as sent; null without one or without the phone. */
    var route by mutableStateOf<WearRoute?>(null)
        private set

    var isNavigating by mutableStateOf(false)
        private set

    /** What the phone sent, by its id (WearNavigationData.KEY_NAVIGATION_ID); 0 when nothing is sent. */
    var navigationId by mutableStateOf(0L)
        private set

    /** What the phone sent as the watch tells it apart (phoneRouteKey); null while it is not known. */
    var navigationKey: Long? = null
        private set

    /** The phone navigates what it sent, and ends it on the watch's word. */
    val canStopOnPhone: Boolean get() = isNavigating && navigationId != 0L

    /** A route the user sent from the phone came, not taken in by the watch before (PhoneRouteMemory.arrived). */
    var onArrived: (() -> Unit)? = null

    /** The phone's last guidance while it navigates, gone when none came for a while. */
    var details by mutableStateOf<WearNavigationDetails?>(null)
        private set

    /** The route or the navigation changed. */
    var onChanged: (() -> Unit)? = null

    fun resume() {
        val generation = ui.resume()
        messageClient.addListener(this).addOnSuccessListener {
            if (ui.isCurrent(generation)) {
                activeUi.activate(this)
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
        details = null
        dataClient.removeListener(this)
        messageClient.removeListener(this)
        capabilityClient.removeListener(this, WearNavigationData.CAPABILITY_PHONE_APP)
        activeUi.deactivate(this)
    }

    /** The phone ends this navigation, as by its own Stop; told whether the phone could be reached. */
    fun stopOnPhone(onDone: (Boolean) -> Unit) {
        val request = WearNavigationData.stopRequest(navigationId)
        link.request(WearNavigationData.PATH_STOP_NAVIGATION, request) { answer -> onDone(answer != null) }
    }

    override fun onDataChanged(events: DataEventBuffer) {
        if (ui.resumed && NavigationStateSource.requiresRefresh(events)) refresh()
    }

    override fun onCapabilityChanged(capability: CapabilityInfo) {
        if (ui.resumed && capability.name == WearNavigationData.CAPABILITY_PHONE_APP) refresh()
    }

    override fun onMessageReceived(event: MessageEvent) {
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
            main.removeCallbacks(expire)
            main.postDelayed(expire, DETAILS_STALE_MS)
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
                if (phone == null) apply(null, null, 0L) else read(phone.id, generation)
            }.addOnFailureListener { if (generation == refreshes) apply(null, null, 0L) }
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
                    map?.let(WearNavigationDataMapCodec::decodeNavigationId) ?: 0L,
                )
            }
        }
    }

    private fun apply(state: WearNavigationMode?, stateRoute: WearRoute?, newId: Long) {
        // The phone out of reach for a while, its state unreadable: what it sent stays until it says otherwise.
        if (state == null && navigationId != 0L) return
        navigationKey = phoneRouteKey(state, newId)
        // Unsent, there is nothing.
        val isSent = newId != 0L
        val newRoute = stateRoute.takeIf { isSent }
        val mode = if (isSent) state ?: WearNavigationMode.NORMAL else WearNavigationMode.NORMAL
        ui.setMode(mode)
        if (mode == WearNavigationMode.NORMAL) details = null
        val navigating = mode == WearNavigationMode.NAVIGATION && newRoute != null
        if (newRoute != route || navigating != isNavigating || newId != navigationId) {
            route = newRoute
            isNavigating = navigating
            navigationId = newId
            onChanged?.invoke()
        }
        if (memory.arrived(navigationKey, newRoute != null)) onArrived?.invoke()
    }

    /** The user hid what the phone sent on the watch: not shown again by itself until the phone ends it. */
    fun hide() = memory.hide(navigationKey)

    val isHidden: Boolean get() = memory.isHidden(navigationKey)

    companion object {
        /**
         * The watch's way of travel for the phone's; the phone's ruler is followed on foot, its car route not at all
         * (shown with the phone's guidance only), as on watchOS.
         */
        fun type(router: WearRouter): RouteType? = when (router) {
            WearRouter.VEHICLE -> null
            WearRouter.BICYCLE -> RouteType.BICYCLE
            WearRouter.TRANSIT -> RouteType.TRANSIT
            else -> RouteType.PEDESTRIAN
        }

        /** A turn of the phone's route is told in full this near, as the watch's own; its car route's 30 s before. */
        fun closeTurnMeters(router: WearRouter): Double = type(router)?.closeTurnMeters ?: CAR_CLOSE_TURN_METERS

        private const val CAR_CLOSE_TURN_METERS = 400.0

        private const val TAG = "PhoneRoute"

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
