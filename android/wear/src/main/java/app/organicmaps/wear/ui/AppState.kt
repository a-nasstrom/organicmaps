package app.organicmaps.wear.ui

import android.location.Location
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.geometry.Offset
import app.organicmaps.wear.AutomaticArrival
import app.organicmaps.wear.PhoneRoute
import app.organicmaps.wear.R
import app.organicmaps.wear.automaticArrival
import app.organicmaps.wear.core.LibraryNative
import app.organicmaps.wear.isPhoneRouteOnMap
import app.organicmaps.wear.library.Library
import app.organicmaps.wear.library.PhoneLists
import app.organicmaps.wear.map.CameraRest
import app.organicmaps.wear.map.CompassFace
import app.organicmaps.wear.map.FoundPlace
import app.organicmaps.wear.map.MapMark
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapPin
import app.organicmaps.wear.map.MapPlace
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.map.MapSettings
import app.organicmaps.wear.map.MissingMap
import app.organicmaps.wear.map.PickedPoint
import app.organicmaps.wear.map.PlaceInfo
import app.organicmaps.wear.map.SelectedPlace
import app.organicmaps.wear.map.View
import app.organicmaps.wear.map.coordinateAt
import app.organicmaps.wear.map.pickPoint
import app.organicmaps.wear.map.showAll
import app.organicmaps.wear.map.slideAbove
import app.organicmaps.wear.maps.Catalog
import app.organicmaps.wear.route.AheadPoint
import app.organicmaps.wear.route.DraftState
import app.organicmaps.wear.route.LocationLack
import app.organicmaps.wear.route.MetricPages
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteDraft
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.Trail
import app.organicmaps.wear.route.canRemoveStop
import app.organicmaps.wear.route.letterOfStop
import app.organicmaps.wear.route.plannedFinish
import app.organicmaps.wear.route.removeFinish
import app.organicmaps.wear.route.removeStop
import app.organicmaps.wear.route.routePoint
import app.organicmaps.wear.route.showWhole
import app.organicmaps.wear.showsPhoneRouteAtOnce
import java.util.Locale

/** What the screens show and change; the activity keeps it, the map model tells it about the position button. */
@Suppress("LongParameterList")
internal class AppState(
    val model: MapModel,
    val renderer: MapRenderer,
    val maps: MapsState,
    val navigator: Navigator,
    val trails: TrailsState,
    val draft: RouteDraft,
    val library: Library,
    /** The phone's lists and its share sheet. */
    val phone: PhoneLists,
    /** The phone's route and its navigation. */
    val phoneRoute: PhoneRoute,
    /** To a point, without a route. */
    val direction: DirectionState,
    val pages: MetricPages,
    initialSettings: MapSettings,
    val version: String,
    /** A fingertip around a tap, in pixels. */
    private val fingertipPx: Float,
    private val onSettingsChanged: (MapSettings) -> Unit,
    private val onLocationAnswer: (Boolean) -> Unit,
) {
    var settings by mutableStateOf(initialSettings)
        private set

    /** With the wrist down (Always On) the map and its buttons are not drawn, as on watchOS. */
    var ambient by mutableStateOf<Ambient?>(null)

    /** The app's note before the system asks for the location. */
    var isAskingLocation by mutableStateOf(false)

    /** Why no position will come, null when they come: what the note says and where it leads (F8). */
    var locationLack by mutableStateOf<LocationLack?>(null)

    // What asked for the location, done once it is given (F12).
    private var afterLocation: (() -> Unit)? = null

    /** What the watch's extra button does on the screen now. */
    val mainActions = MainActions()

    /** Something at the bottom of the map has the main action, not the position button. */
    val hasBottomAction: Boolean
        get() =
            openCard != null || selection != null || navigator.workout.isRunning ||
                navigator.phase != Navigator.Phase.IDLE || isShowingPhoneRoute

    /** The app's note before the system asks for the sensors. */
    var isAskingSensors by mutableStateOf(false)
    var onSensorsAnswer: ((Boolean) -> Unit)? = null

    /** The heart rate, the steps or the calories are not measured for want of access: asked for again. */
    var askSensors: (() -> Unit)? = null

    /** Something of the workout is not measured for want of access; told by the session. */
    var lacksSensors by mutableStateOf(false)

    /** Where the north is on the screen, for the arrows of the guidance. */
    var north by mutableFloatStateOf(0f)
        private set
    var isFollowing by mutableStateOf(false)
        private set

    /** The position button's compass while the map turns with the compass or the way. */
    var compassFace: CompassFace? by mutableStateOf(null)
        private set
    var view by mutableStateOf(View.LIGHT)
        private set

    /** The controls over the map are more or less see-through by it. */
    val isDarkMap: Boolean get() = view != View.LIGHT

    /** Where the zoom button and its + and - are (MapFit.zoomDial); null while off or with no room for them. */
    var zoomDial by mutableStateOf<FloatArray?>(null)
        private set

    /** The + and the - are open: they stay so while the map is zoomed. */
    var isZoomDialOpen by mutableStateOf(false)
        private set

    fun openZoomDial(isOpen: Boolean) {
        isZoomDialOpen = isOpen && zoomDial != null
        model.fit.isZoomDialOpen = isZoomDialOpen
    }

    /** The recovery question was answered with Save: the summary after it does not ask about a short workout again. */
    var isRecoverySaved = false

    /** The place selected on the map, shown by a card over it, as the phone's place page preview. */
    var selection by mutableStateOf<SelectedPlace?>(null)
        private set

    /** The dial of what can be done with it is open: the other controls over the map are not shown. */
    var isPlaceDialOpen by mutableStateOf(false)
        private set

    fun openPlaceDial(isOpen: Boolean) {
        isPlaceDialOpen = isOpen && (selection != null || isDraftStartChosen)
    }

    /** Nil while loading, and for a point without an object of the map. */
    var selectionInfo by mutableStateOf<PlaceInfo?>(null)
        private set

    /** The object's own height when it has one, the terrain's otherwise. */
    var selectionElevation by mutableStateOf<Double?>(null)
        private set

    /** Country maps are on the watch; without them a hint tells where to get them. */
    var hasMaps by mutableStateOf(true)

    /**
     * The map of the region in the middle of the screen when it is not on the watch, as the phone offers to download
     * the country seen; only zoomed in to where the country maps are drawn.
     */
    var missingMap by mutableStateOf<MissingMap?>(null)
        private set

    // Maps whose card the user closed: not offered again until the app starts anew.
    private val declinedMaps = HashSet<String>()
    private val cameraRest = CameraRest(::updateMissingMap)

    /** The trail its screen shows. */
    var openTrail by mutableStateOf<Trail?>(null)

    /** A country whose maps a long tap on its region asked for: the download screen opens it. */
    var openDownload by mutableStateOf<String?>(null)

    /** A round trip was dropped by its cross, or an end of one to look for was chosen on the map: its screen opens. */
    var opensLoops by mutableStateOf(false)

    /** A route by points is made: its overview opens. */
    var opensRoute by mutableStateOf(false)

    /** Where the ring of a long tap fills, in pixels of the map; null while there is none. */
    var longPressAt by mutableStateOf<Offset?>(null)

    /** Named by its coordinates only. */
    val isSelectionUnnamed: Boolean
        get() = selection != null && selection?.name == null && selectionInfo?.title.isNullOrEmpty()

    /** What the selected place is called: its name, its kind, or its coordinates. */
    val selectionTitle: String
        get() {
            val place = selection ?: return ""
            selectionInfo?.title?.takeIf { it.isNotEmpty() }?.let { return it }
            return place.name ?: coordinatesText(place.lat, place.lon)
        }

    fun change(newSettings: MapSettings) {
        settings = newSettings
        onSettingsChanged(newSettings)
    }

    fun answerLocation(allow: Boolean) {
        isAskingLocation = false
        if (!allow) afterLocation = null
        onLocationAnswer(allow)
    }

    /** Something needs the location: the note asks for it, and the action is done again once it is given. */
    fun needLocation(retry: () -> Unit) {
        afterLocation = retry
        isAskingLocation = true
    }

    /** The access was answered, or the location switched on: what asked for it goes on when it is given. */
    fun locationAnswered(granted: Boolean) {
        if (granted) isAskingLocation = false
        val action = afterLocation
        afterLocation = null
        if (granted) action?.invoke()
    }

    /** The first position is looked for: none yet, though they may come. */
    val isLocating: Boolean get() = locationLack == null && model.myPosition() == null

    /** The position button; without the location access, or with the location off, it asks for it first. */
    fun tapPosition() {
        if (locationLack == null) model.tapPositionButton() else needLocation(model::tapPositionButton)
    }

    fun answerSensors(allow: Boolean) {
        isAskingSensors = false
        onSensorsAnswer?.invoke(allow)
    }

    /** Told after the user turned Health Connect on: to go on on the phone, or that it is away; a string resource. */
    var phoneMessage: Int? by phoneRoute::message

    /** Asks on the phone, or forgets what waits there. */
    var onHealthConnect: ((Boolean) -> Unit)? = null

    /** A mark where the user is during an outing (AppSession). */
    var onMarkPlace: (() -> Unit)? = null

    fun setHealthConnect(on: Boolean) {
        change(settings.copy(healthConnect = on))
        onHealthConnect?.invoke(on)
    }

    /** The model's position button and map changed. */
    fun refresh() {
        north = model.north.degrees.toFloat()
        isFollowing = model.isFollowing
        compassFace = model.north.face
        view = model.view
        zoomDial = model.fit.zoomDial
        // Something came in their place.
        if (isZoomDialOpen && zoomDial == null) openZoomDial(false)
    }

    /**
     * A tap drops a pin right there, the map staying as it is: on the object when the finger is right on its icon or
     * label, on the point otherwise. Any point can be chosen so; another tap moves the pin (AppModel.dropPin).
     */
    fun dropPin(x: Float, y: Float) {
        if (!mayMapTapOpenCard) return
        if (draft.isOpen) return tapDraft(x, y)
        if (selectDirection(x, y)) return
        val at = model.coordinateAt(x, y) ?: return
        model.otherWays.at(at, fingertipPx, model.zoom) { way ->
            if (way != null) chooseOtherWay(way) else dropPinOffWays(x, y)
        }
    }

    private fun dropPinOffWays(x: Float, y: Float) {
        tap(x, y) { lat, lon, nearest ->
            val place = nearest?.takeIf(::isOn)
            trails.show(null)
            if (selectRoutePoint(x, y, lat, lon)) return@tap
            if (place != null) {
                model.pin = MapPin(place.lat, place.lon)
                select(place.selected())
            } else {
                model.pin = MapPin(lat, lon)
                select(SelectedPlace(name = null, lat = lat, lon = lon))
            }
        }
    }

    // On the icon or the label, not only near it.
    private fun isOn(place: MapPlace) = place.distanceShare <= ON_OBJECT_SHARE

    // The next point of a route by points, or one of its points.
    private fun tapDraft(x: Float, y: Float) = tap(x, y) { lat, lon, nearest ->
        if (!draft.isOpen) return@tap
        val place = nearest?.takeIf(::isOn)
        val target =
            if (place != null) {
                Navigator.Point(place.name, place.lat, place.lon)
            } else {
                Navigator.Point("", lat, lon)
            }
        draft.tap(lat to lon, radiusMeters(x, y, lat, lon, draft.tapReachPx), target)
    }

    /**
     * A long tap selects the nearest object within the fingertip and brings it to the middle, as the phone's tap; where
     * there is none it drops a pin.
     */
    fun selectNearest(x: Float, y: Float) {
        // It may have begun while the finger was held.
        if (!mayMapTapOpenCard) return
        if (draft.isOpen) {
            return tap(x, y) { lat, lon, place -> draft.pick(place?.let { it.lat to it.lon } ?: (lat to lon)) }
        }
        if (selectDirection(x, y)) return
        tap(x, y) { lat, lon, place ->
            // Zoomed out, where the maps of countries are seen as regions, it opens the maps of the country.
            if (model.zoom < COUNTRY_MAPS_ZOOM) {
                openCountryAt(lat, lon)
                return@tap
            }
            model.pin = null
            if (selectRoutePoint(x, y, lat, lon)) {
                trails.show(null)
                return@tap
            }
            selectPlaceOrTrail(lat, lon, radiusMeters(x, y, lat, lon), place)
        }
    }

    // What is nearer to the finger: a trail drawn under it rather than a label beside it.
    private fun selectPlaceOrTrail(lat: Double, lon: Double, radiusMeters: Double, place: MapPlace?) {
        trails.at(lat, lon, radiusMeters, ::isShown) { found ->
            val nearest = found.firstOrNull()
            if (place != null && (nearest == null || place.distanceShare * radiusMeters <= nearest.distanceMeters)) {
                trails.show(null)
                select(place.selected(isLongTapped = true))
                // Over its card and buttons at the bottom of the round screen.
                model.slideAbove(place.lat, place.lon, PLACE_ABOVE_SHARE)
                return@at
            }
            select(null)
            // While navigating, a trail does not change the route being followed.
            if (nearest == null || !navigator.canChangeRoute) {
                trails.show(null)
                model.pin = MapPin(lat, lon)
                select(SelectedPlace(name = null, lat = lat, lon = lon, isLongTapped = true))
                model.slideAbove(lat, lon, PLACE_ABOVE_SHARE)
            } else {
                trails.show(TrailsState.Preview(found, entry = lat to lon))
                model.slideTo(lat, lon)
            }
        }
    }

    /** A trail of the list on the map with its card, as one tapped there. */
    fun open(trail: Trail) {
        select(null)
        trails.show(TrailsState.Preview(listOf(trail)))
        trails.showWhole(trail)
    }

    private fun isShown(trail: Trail) = if (trail.kind.isCycling) settings.cyclingTrails else settings.hikingTrails

    fun clearSelection() = select(null)

    /** Choosing a point under the mark in the middle of the map; after a long tap, from what it selected. */
    fun startPicking() {
        if (draft.isOpen) return draft.pick(at = null)
        val start = selection?.takeIf { it.isLongTapped }?.let { it.lat to it.lon }
        // A trail or a way shown stays: the cross goes back to it.
        select(null)
        model.startPicking(start)
    }

    /**
     * The point under the mark, called so on the plate: its card, as of any place; of a stop, to take it out; of the
     * direction's point, to clear it. The next one of a route by points, accepted.
     */
    fun takePicked(point: PickedPoint, title: String) {
        model.finishPicking()
        val name = title.takeIf { point.kind != PickedPoint.Kind.POINT }
        if (draft.isOpen) {
            draft.put(Navigator.Point(name.orEmpty(), point.lat, point.lon))
            return draft.accept()
        }
        if (point.kind == PickedPoint.Kind.STOP && navigator.canRemoveStop) {
            // Not one passed since it was told.
            val stop = navigator.routePoint(point.lat, point.lon, ON_STOP_M)
            if (stop?.second == Navigator.PointKind.STOP) return selectRoutePoint(stop)
        }
        if (point.kind == PickedPoint.Kind.DIRECTION && selectDirection()) return
        // The last answer may have been of another object already: its page is read after this one.
        if (point.isObject) renderer.pickPoint(point.lat, point.lon, model.zoom, position = null) {}
        // An object keeps its icon with a halo; the rest is told by the pin.
        model.pin = if (point.kind == PickedPoint.Kind.PLACE) null else MapPin(point.lat, point.lon)
        select(SelectedPlace(name, point.lat, point.lon, point.isObject))
    }

    /** Never together with a route: neither the watch's nor the phone's shown here. */
    val offersDirection: Boolean get() = navigator.phase == Navigator.Phase.IDLE && !isShowingPhoneRoute

    /** Which way the place, called so on its card or by its coordinates, is and how far, from where the user is. */
    fun showDirection(place: SelectedPlace, title: String) {
        select(null)
        dropShown()
        isPhoneRouteTaken = false
        direction.show(place.lat, place.lon, title)
        if (locationLack == null) model.showMyPosition() else needLocation(model::showMyPosition)
    }

    /**
     * The route the user sent from the phone, on the map (AppModel.isShowingPhoneRoute): it arrives shown when the
     * watch is free, asked about otherwise (isOfferingPhoneRoute); taken from the menu too. Opening the app shows it
     * again unless the user hid it or does something else.
     */
    val isShowingPhoneRoute: Boolean
        get() = isPhoneRouteOnMap(isPhoneRouteTaken, phoneRoute.route != null, phoneRoute.isNavigating)
    private var isPhoneRouteTaken by mutableStateOf(false)
    private var showsWhenNavigating = false

    // Sent by the phone's switch under a screen over the map: there when the user is back on the map.
    private var awaitsMap = false
    private var drawnPhoneRoute: FloatArray? = null

    fun showPhoneRoute() {
        val route = phoneRoute.route ?: return
        isOfferingPhoneRoute = false
        awaitsMap = false
        direction.clear()
        isPhoneRouteTaken = true
        // It is what is looked at now.
        clearSelection()
        dropShown()
        phoneRouteShown()
        // Guided by the phone, the map follows the position.
        if (!isPhoneGuiding) model.showAll(route.latLons)
    }

    /**
     * A trail, a way of a past workout or points of a route looked at before what the user goes on to: not shown again
     * after it.
     */
    fun dropShown() {
        draft.drop()
        dropPreviews()
    }

    /** The points stay: the route planned of them only changes. */
    fun dropPreviews() {
        if (trails.isShowing) trails.show(null)
    }

    /** Shows whole again a route shown, not followed here (a planned one, the phone's); null without one. */
    val showRouteWhole: (() -> Unit)?
        get() = if (navigator.route != null && navigator.phase == Navigator.Phase.PREVIEW) {
            navigator::showWhole
        } else {
            drawnPhoneRoute?.let { { model.showAll(it) } }
        }

    /** Hidden on the watch only: the phone keeps it, and it is not shown again by itself while it lasts. */
    fun hidePhoneRoute() {
        isAskingPhoneStop = false
        isPhoneRouteTaken = false
        awaitsMap = false
        phoneRoute.hide()
        phoneRouteShown()
    }

    /**
     * The phone sent a route while the watch guides its own, records a workout or has a screen over the map: nothing
     * is replaced before the user accepts it.
     */
    var isOfferingPhoneRoute by mutableStateOf(false)
        private set

    /**
     * Answered before anything the phone sent: the workout a killed app left, and the countdown of a new one. The send
     * waits and is taken in after it by the usual rules. As AppModel.holdsPhoneRoute on watchOS.
     */
    val holdsPhoneRoute: Boolean get() = navigator.recovery.asked != null || navigator.countdown.isRunning

    /** Nothing holds the phone's route any more. */
    fun phoneRouteLetIn() {
        phoneRoute.takeIn()
        phoneRouteChanged()
    }

    /** A route the user sent from the phone arrived: shown when the watch is free, asked about otherwise. */
    fun phoneRouteArrived() {
        awaitsMap = false
        when {
            phoneRoute.isAutomatic -> automaticPhoneRouteArrived()
            isFreeForPhoneRoute() -> showPhoneRoute()
            else -> isOfferingPhoneRoute = true
        }
    }

    /** Back on the map from a screen over it. */
    fun mapShown() {
        if (awaitsMap) phoneRouteArrived()
    }

    private fun automaticPhoneRouteArrived() {
        isOfferingPhoneRoute = false
        // Its phone silent for an hour: in the menu.
        if (phoneRoute.isHidden) return
        when (automaticArrival(isBusyForPhoneRoute, model.isMapShown)) {
            AutomaticArrival.SHOWN -> showPhoneRoute()
            AutomaticArrival.SHOWN_ON_MAP -> awaitsMap = true
            AutomaticArrival.MENU_ONLY -> hidePhoneRoute()
        }
    }

    // A recording with the phone's route on its map already goes on with it.
    private val isBusyForPhoneRoute: Boolean
        get() = navigator.phase != Navigator.Phase.IDLE || navigator.route != null ||
            (navigator.workout.isRunning && !isShowingPhoneRoute) || direction.isSet || draft.isOpen ||
            model.picking.isActive

    /** The watch's own navigation or workout ends as by its Stop (its summary saved and shown), then the phone's. */
    fun acceptPhoneRoute() {
        isOfferingPhoneRoute = false
        if (navigator.route != null || navigator.workout.isRunning) navigator.stop()
        showMap()
        showPhoneRoute()
    }

    /** Not now: reachable from the menu until the phone ends it, not shown again by itself. */
    fun declinePhoneRoute() {
        isOfferingPhoneRoute = false
        phoneRoute.hide()
    }

    /** Asks the screens to go back to the map; counts up. */
    var mapRequests by mutableIntStateOf(0)
        private set

    /** Not over the summary of an ended workout, which comes first and leads back to the map. */
    fun showMap() {
        if (navigator.arrival == null) ++mapRequests
    }

    /** The question of Stop, over any screen; null with none. */
    var stopQuestion by mutableStateOf<Int?>(null)

    /** Stop of the outing's cards and of the menu: asked about first, unless the settings say not to. */
    fun stopOuting() {
        if (!settings.stopConfirmation) return navigator.stop()
        val isRecording = navigator.isRecordingOnly
        stopQuestion =
            if (isRecording) R.string.watch_stop_recording_question else R.string.watch_stop_navigation_question
    }

    /**
     * Stop while the phone navigates asks first: hidden on the watch, or stopped on the phone. A phone that cannot
     * stop from the watch (an older app) is not asked.
     */
    var isAskingPhoneStop by mutableStateOf(false)
        private set

    fun closePhoneRoute() {
        if (phoneRoute.canStopOnPhone) isAskingPhoneStop = true else hidePhoneRoute()
    }

    fun dismissPhoneStop() {
        isAskingPhoneStop = false
    }

    /** Hidden here at once; a phone out of reach is told, and keeps navigating. */
    fun stopPhoneNavigation() {
        val id = phoneRoute.navigationId
        hidePhoneRoute()
        phoneRoute.stopOnPhone { isStopped ->
            // A slow answer from a phone that did stop: nothing to tell.
            if (!isStopped && phoneRoute.navigationId == id) phoneMessage = R.string.watch_phone_not_connected
        }
    }

    /** The phone's route as the watch's own, guided by the watch, as a track is followed. */
    fun followPhoneRoute(name: String) {
        val route = phoneRoute.route ?: return
        val type = phoneRoute.type
        // One tap: started once built (wearos F28), on forward from where the user is on it; its numbers stay until the
        // watch's own navigation starts, also when the phone is lost (the watch's own GPS along the same route, a walk
        // or a ride by its kind), what the phone had left last searched forward from.
        navigator.onNextStart = ::hidePhoneRoute
        navigator.takeOver(route.latLons, type, name, phoneRoute.metersLeft)
        if (navigator.phase != Navigator.Phase.BUILDING) {
            navigator.onNextStart = null
            hidePhoneRoute()
        }
    }

    /** As the app opens: the route the phone sent is shown once it is read, unless the user hid it or does else. */
    fun showPhoneRouteWhenNavigating() {
        showsWhenNavigating = true
        phoneRouteChanged()
    }

    // Not over a workout, the watch's own route, a direction to a point or a screen over the map, nor after the user
    // hid it.
    private fun isFreeForPhoneRoute() = showsPhoneRouteAtOnce(
        hasOwnRoute = navigator.route != null,
        isWorkoutRunning = navigator.workout.isRunning,
        hasDirection = direction.isSet,
        isMapShown = model.isMapShown,
    ) && !phoneRoute.isHidden && !draft.isOpen

    /** The phone's route came, changed or went; or the watch's route did. */
    fun phoneRouteChanged() {
        if (phoneRoute.navigationId == 0L) {
            isPhoneRouteTaken = false
            isOfferingPhoneRoute = false
            awaitsMap = false
        }
        // The phone ended it meanwhile: nothing left to ask.
        if (!phoneRoute.canStopOnPhone) isAskingPhoneStop = false
        // Nothing sent: what waited for it as the app opened is not due; the next send arrives as such.
        if (phoneRoute.navigationKey == 0L) showsWhenNavigating = false
        if (showsWhenNavigating && phoneRoute.route != null && !holdsPhoneRoute) {
            showsWhenNavigating = false
            if (isFreeForPhoneRoute()) showPhoneRoute() else phoneRouteShown()
        } else {
            phoneRouteShown()
        }
    }

    /** The phone's route is shown or not any more, guided by the phone or not. */
    var onPhoneGuiding: (() -> Unit)? = null

    private fun phoneRouteShown() {
        drawPhoneRoute()
        model.setPhoneGuiding(isPhoneGuiding, phoneRoute.type == RouteType.BICYCLE)
        onPhoneGuiding?.invoke()
    }

    // The watch's own route is drawn instead, by the navigator; back to the phone's when it ends.
    private fun drawPhoneRoute() {
        // The watch's own route, or a recovered navigation's line until its route is rebuilt (S11), stays drawn.
        if (navigator.route != null || navigator.recovery.line != null) {
            drawnPhoneRoute = null
            return
        }
        val line = phoneRoute.route?.latLons?.takeIf { isShowingPhoneRoute }
        if (line?.contentEquals(drawnPhoneRoute) == true || (line == null && drawnPhoneRoute == null)) return
        drawnPhoneRoute = line
        renderer.setRoute(line ?: FloatArray(0), FloatArray(0))
    }

    /** A place's link as the phone shares it, through the phone's share sheet: Wear OS has none. */
    fun share(lat: Double, lon: Double, name: String, message: String) {
        val url = LibraryNative.nativeShareUrl(lat, lon, model.camera().zoom, name)
        phone.share("$message\n$url") { isOpen ->
            phoneMessage = if (isOpen) R.string.car_continue_on_the_phone else R.string.watch_phone_not_connected
        }
    }

    /** The selected route point goes from the route, as the phone's "Remove stop". */
    fun removeSelectedRoutePoint() {
        val place = selection ?: return
        val point = place.routePoint ?: return
        select(null)
        when (place.pointKind) {
            Navigator.PointKind.START -> navigator.setStart(null)
            Navigator.PointKind.STOP -> navigator.removeStop(point)
            else -> navigator.removeFinish()
        }
    }

    // The fingertip's radius on the map; nothing is within it before the map is there.
    private fun radiusMeters(x: Float, y: Float, lat: Double, lon: Double, px: Float = fingertipPx): Double {
        // On the map leaned back it is longer ahead than across.
        val edges = listOf(model.coordinateAt(x + px, y), model.coordinateAt(x, y - px))
        val result = FloatArray(1)
        return edges.filterNotNull().maxOfOrNull { (edgeLat, edgeLon) ->
            Location.distanceBetween(lat, lon, edgeLat, edgeLon, result)
            result[0].toDouble()
        } ?: -1.0
    }

    // The direction's mark under the finger, at the edge of the map too, before what it is over.
    private fun selectDirection(x: Float, y: Float) =
        renderer.direction.marks?.isTapped(x, y, fingertipPx) == true && selectDirection()

    // The card of the point the direction to which is shown, to clear it; false once there is none.
    private fun selectDirection(): Boolean {
        val point = direction.drawn ?: return false
        trails.show(null)
        model.pin = null
        select(SelectedPlace(point.name.ifEmpty { null }, point.lat, point.lon, isDirection = true))
        return true
    }

    // A point of the planned route under the finger, before any object: to remove it, as the phone's route marks.
    private fun selectRoutePoint(x: Float, y: Float, lat: Double, lon: Double): Boolean {
        selectRoutePoint(navigator.routePoint(lat, lon, radiusMeters(x, y, lat, lon)) ?: return false)
        return true
    }

    private fun selectRoutePoint(found: Pair<Navigator.Point, Navigator.PointKind>) {
        val (point, kind) = found
        model.pin = null
        select(SelectedPlace(point.name, point.lat, point.lon, routePoint = point, pointKind = kind))
    }

    /**
     * A found place on the map with its card, as AppModel.show: from there the route from or to it (W3.2). The next
     * point of a route by points.
     */
    fun show(found: FoundPlace) {
        if (draft.isOpen) {
            draft.put(Navigator.Point(found.name, found.lat, found.lon))
            return model.show(found.lat, found.lon)
        }
        model.pin = null
        model.show(found.lat, found.lon)
        if (found.isObject) renderer.pickFound(found)
        select(SelectedPlace(found.name.ifEmpty { null }, found.lat, found.lon, found.isObject))
    }

    /** A place ahead on the route, on the map with its card. */
    fun show(point: AheadPoint, title: String) {
        model.pin = null
        model.show(point.lat, point.lon)
        select(SelectedPlace(title, point.lat, point.lon))
    }

    /** The map is drawn anew, moved or not: the one in the middle is looked up once the camera rests. */
    fun cameraDrawn() = cameraRest.setCamera(model.lat, model.lon, model.zoom)

    /** The maps are there to be asked, or others than before: looked up anew where the camera is. */
    fun checkMissingMap() = cameraRest.restart()

    /** A map came or went: the hint, the regions' card and the missing map follow. */
    fun mapsChanged(hasMaps: Boolean) {
        this.hasMaps = hasMaps
        // A damaged map is not routed over: the core did not register it.
        navigator.mapsChanged(maps.countryMaps.map { it.id }.filterNot(maps::isDamaged))
        draft.mapsChanged()
        checkMissingMap()
    }

    private fun openCountryAt(lat: Double, lon: Double) {
        maps.withCatalog({ Catalog.mapAt(lat, lon)?.let { Catalog.country(it.id) } }) { country ->
            country?.let { openDownload = it.id }
        }
    }

    /** The card of the missing map is closed: the map stays usable around it. */
    fun declineMissingMap() {
        val map = missingMap ?: return
        declinedMaps.add(map.id)
        missingMap = null
    }

    private fun updateMissingMap() {
        if (model.zoom < COUNTRY_MAPS_ZOOM) {
            missingMap = null
            return
        }
        renderer.missingMapAt(model.lat, model.lon) { map ->
            missingMap = map?.takeUnless { it.id in declinedMaps }
        }
    }

    fun isSaved(place: SelectedPlace): Boolean = library.isSaved(place.lat, place.lon)

    /** The heart: the place goes to My places on the watch, or out of it. */
    fun toggleSaved(place: SelectedPlace, title: String) {
        if (library.isSaved(place.lat, place.lon)) {
            library.unsave(place.lat, place.lon)
        } else {
            library.save(title, place.lat, place.lon)
        }
    }

    /** The lists' bookmarks and tracks, the hearts of My places, and the selection's halo, unless the pin marks it. */
    fun updateMarks() {
        // The watch's own places as hearts, those of the phone's lists as dots in their colors.
        val shown = library.entries.filter { it.isVisible }.map { it.collection }
        val marks =
            shown.flatMapTo(ArrayList()) { list ->
                val shape = if (list.id == Library.MY_PLACES_ID) MapMark.Shape.HEART else MapMark.Shape.DOT
                list.bookmarks.map { MapMark(it.lat, it.lon, it.color, it.name, shape) }
            }
        renderer.setTracks(shown.flatMap { list -> list.tracks.map { it.parts to it.color } })
        val place = selection
        if (place != null && model.pin == null && !place.hasMark) {
            marks.add(MapMark(place.lat, place.lon, SELECTION_COLOR, "", MapMark.Shape.HALO))
        }
        // The route's points as the phone's: the stops lettered in their order, a chosen start "A", a finish waiting
        // for a start "B".
        navigator.shownStops.forEachIndexed { index, stop ->
            marks.add(routeMark(stop, STOP_COLOR, navigator.letterOfStop(index, navigator.shownStart)))
        }
        navigator.shownStart?.let { marks.add(routeMark(it, START_COLOR, START_LETTER)) }
        navigator.waitingDestination?.let { marks.add(routeMark(it, FINISH_COLOR, FINISH_LETTER)) }
        // Its flag before its route is built.
        navigator.plannedFinish?.let {
            marks.add(MapMark(it.lat, it.lon, FINISH_COLOR, "", MapMark.Shape.FINISH, isRoutePoint = true))
        }
        draft.shown?.marks?.forEach { marks.add(routeMark(it, STOP_COLOR)) }
        renderer.setMarks(marks)
    }

    /** The points of a route by points or what its card tells. */
    fun draftChanged() {
        val pin = draft.shown?.pin
        // Not the one of a place.
        if (pin != null || model.pin?.letter?.isNotEmpty() == true) {
            model.pin = pin?.let { MapPin(it.lat, it.lon, it.letter) }
        }
        if (isPlaceDialOpen) openPlaceDial(true)
        updateMarks()
    }

    private fun select(place: SelectedPlace?) {
        selection = place
        isPlaceDialOpen = false
        selectionInfo = null
        selectionElevation = null
        if (place == null) model.pin = null
        // Clear of its card and buttons, which come with it (C3).
        val isFar = place?.isDirection == true && renderer.direction.marks?.target == null
        model.setFocus(place?.let { it.lat to it.lon }, isFar)
        updateMarks()
        if (place == null) return
        if (place.isObject) {
            renderer.pickedInfo { info ->
                if (selection?.id == place.id) selectionInfo = info
            }
        }
        renderer.elevation(place.lat, place.lon) { meters ->
            if (selection?.id == place.id) selectionElevation = selectionInfo?.elevation ?: meters
        }
    }

    // What is under a point of the screen: its coordinates and the nearest icon or label (MapModel.tap on watchOS).
    private fun tap(x: Float, y: Float, onResult: (Double, Double, MapPlace?) -> Unit) {
        val (lat, lon) = model.coordinateAt(x, y) ?: return
        renderer.pick(lat, lon, fingertipPx, model.zoom) { place -> onResult(lat, lon, place) }
    }

    private fun routeMark(point: Navigator.Point, color: Int, letter: String) =
        MapMark(point.lat, point.lon, color, letter, MapMark.Shape.DOT, isRoutePoint = true)

    private fun routeMark(point: DraftState.Mark, color: Int) =
        MapMark(point.lat, point.lon, color, point.letter, MapMark.Shape.DOT, isRoutePoint = true, point.isChosen)

    private fun MapPlace.selected(isLongTapped: Boolean = false) =
        SelectedPlace(name.ifEmpty { null }, lat, lon, isObject, isLongTapped = isLongTapped)

    internal companion object {
        private const val PLACE_ABOVE_SHARE = 0.18f

        // On the icon, not within the fingertip a long tap allows (the watchOS app's choice: about the icon's half).
        const val ON_OBJECT_SHARE = 0.35

        // The core tells a picked stop's own place.
        const val ON_STOP_M = 1.0
        const val COUNTRY_MAPS_ZOOM = 10.0

        // The phone's selection red.
        const val SELECTION_COLOR = 0xFFE53935.toInt()

        // MapModel.setStops on watchOS: the phone's colors of the stops, the start and the finish.
        const val STOP_COLOR = 0xFFFF9800.toInt()
        const val START_COLOR = 0xFF1E96F0.toInt()
        const val FINISH_COLOR = 0xFF4CAF50.toInt()
        const val START_LETTER = "A"
        const val FINISH_LETTER = "B"
    }
}

/** What a point without a name is called. */
internal fun coordinatesText(lat: Double, lon: Double): String = String.format(Locale.US, "%.5f, %.5f", lat, lon)

private val COORDINATES = Regex("""-?\d+\.\d{5}, -?\d+\.\d{5}""")

/** As [coordinatesText] writes them. */
internal fun isCoordinatesText(name: String): Boolean = COORDINATES.matches(name)

/** The screen dimmed with the wrist down; each minute it is told anew. */
internal data class Ambient(
    /** Still pixels wear this screen out: what is shown moves a little each minute. */
    val movesPixels: Boolean,
    val minute: Int = 0,
) {
    fun next() = copy(minute = minute + 1)
}
