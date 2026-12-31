package app.organicmaps.wear.map

import android.content.Context
import android.graphics.RectF
import android.location.Location
import android.os.PowerManager
import android.os.SystemClock
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.geometry.Offset
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.Navigator
import kotlin.math.abs
import kotlin.math.log2
import kotlin.math.max
import kotlin.math.roundToInt

/**
 * The map's state on the UI thread, as MapModel.swift is on watchOS: the camera, the position and how the map
 * follows it, the compass, the gliding of the position and the turns ("Smooth movement" and "Compass button and map
 * orientation" in docs/WEARABLES_FEATURES.md), the sensors by the core's power plan. Each change goes to the
 * [MapRenderer] as a [MapScene].
 */
@Suppress("TooManyFunctions")
internal class MapModel(
    private val context: Context,
    private val renderer: MapRenderer,
    private val positions: PositionSource,
) {
    /** Tells the position button what its compass shows and whether the map follows the position. */
    var onButtonChanged: (() -> Unit)? = null

    /** The map is drawn anew: the camera may have moved, or only the arrow turned. */
    var onCameraDrawn: (() -> Unit)? = null

    /** A position came, for the guidance. */
    val locationListeners = ArrayList<(Location) -> Unit>()

    /** The positions that came together with a newer one, for the recording: told before that one. */
    var onEarlierLocations: (List<Location>) -> Unit = {}

    var lat = 0.0
        private set
    var lon = 0.0
        private set
    private val zooming = MapZooming()
    var zoom by zooming::zoom
        private set

    var isFollowing = false
        private set(value) {
            field = value
            if (!value) {
                turning.endHeadingUp()
                returning = null
                leftView = FollowedView.NORTH_UP
            }
            onButtonChanged?.invoke()
        }

    private val turning = MapTurning()

    /** The map turns along the compass or the way while following the position. */
    val isMapTurned: Boolean get() = turning.isTurned

    /** The compass turns the mark at the position and, when asked, the map (the Compass setting). */
    var usesCompass = true
        private set

    /** For the compass on the position button and the arrows of the guidance. */
    val north = NorthOnScreen()

    // Guided, the map turns with the user and comes back to the position by itself; on an outing it is shown close
    // (wearable::screen::GetGuidedZoom), a level farther by bicycle.
    private var outing = MapOuting()
    private var isBicycle = false
    private val isRoundScreen = context.resources.configuration.isScreenRound

    // Where the guidance moved the last position onto the route, as offsets, and the route's course there.
    private var routeSnap: NavigationState.Snap? = null

    private var widthPx = 0
    private var heightPx = 0

    val otherWays = OtherWaysOnMap(renderer)

    /** The room the controls leave, with the zoom button among them. */
    internal val fit =
        MapFit(
            object : MapFit.Host {
                override val tileSizePx get() = renderer.tileSizePx
                override val widthPx get() = this@MapModel.widthPx
                override val heightPx get() = this@MapModel.heightPx
                override val tiltRule get() = this@MapModel.tiltRule

                override fun camera() = this@MapModel.camera()

                override fun cameraToBe(): MapCamera {
                    val (lat, lon) = slide?.to ?: return camera()
                    return camera().centered().copy(lat = lat, lon = lon)
                }

                override fun place(lat: Double, lon: Double, zoom: Double) {
                    centerOn(lat to lon)
                    this@MapModel.zoom = zoom
                    publish()
                }

                override fun slideTo(lat: Double, lon: Double) = this@MapModel.slideTo(lat, lon)

                override fun zoomDialMoved() {
                    onButtonChanged?.invoke()
                }

                override fun controlsChanged(controls: FloatArray, screen: FloatArray) =
                    otherWays.controlsChanged(controls, screen)
            },
        )
    private val askedZoom = AskedZoom(zooming, fit.host, isRoundScreen)
    private var hasSavedCenter = false
    private var isDragging = false
    private var isPlaceOpen = false

    // A state: the distances on the screens go with it.
    private var myLocation by mutableStateOf<Location?>(null)

    /** A position or a saved camera placed the map: before, its default spot is not worth keeping (F11). */
    val isCameraPlaced: Boolean get() = hasSavedCenter || myLocation != null

    /** The user's last position. */
    val lastLocation: Location? get() = myLocation

    // A recovered workout's last journaled position, shown until the first fix.
    private var resumedAt: Pair<Double, Double>? = null

    // The compass's look and the course of the way, smoothed by the core as on watchOS.
    private val positionHeading = PositionHeading()

    // Where the watch looks, degrees clockwise from the north; null without a compass.
    private val heading: Double? get() = positionHeading.look

    private val tilt = TiltGlide()
    private val tiltRule get() = TiltRule(outing.isOuting, isBicycle, settings.tiltDegrees.toDouble())
    private val shownPosition = ShownPosition()
    private val positionMarker = PositionMarker()
    private var returning: Returning? = null
    private val glide = Glide(shownPosition, turning, positionMarker, positionHeading, ::glideScreen)
    private val frames = FrameSteps(::step, ::stepped) { from, to -> glide.pass(from, to, shownCoordinate()) }

    private var power = PowerState()
    private var plan = PowerPlan()

    /** The GPS's distance filter of the power plan now: the workout's stop waits longer for rarer positions. */
    val distanceFilterMeters: Double get() = plan.distanceFilterMeters

    /** On a rest only coarse positions are asked for, and none is passed on: no position is no lost GPS. */
    val isGpsResting: Boolean get() = plan.location == LocationAccuracy.COARSE

    /** The power plan changed. */
    var onPlanChanged: (() -> Unit)? = null

    /** The motion sensor tells still or moving, null once it stops (wearable::WorkoutSession::OnMotion). */
    var onMotion: ((isStill: Boolean?) -> Unit)? = null
    private val rest =
        RestDetector(context, onMotion = { isStill ->
            markTracker.setMotion(isStill)
            onMotion?.invoke(isStill)
        }) { updatePower() }
    var hasLocationAccess = false
        private set

    private val compass = Compass(context, { myLocation }, ::didUpdateCompass)

    private val settle = Runnable { publish() }
    private val returnToPosition = Runnable { if (outing.isGuided && !isFollowing) showMyPosition() }

    private val markTracker = MarkTracker(onMovingChanged = { movingChanged() }, onCheck = { moveShown() })
    private val handler = android.os.Handler(android.os.Looper.getMainLooper())

    private var slide: Slide? = null

    /** A point is told right under the mark, for the wrist. */
    var onPicked: (() -> Unit)? = null

    /** A point of the map being chosen: the map moves under the mark. */
    val picking =
        PointPicking(
            object : PointPicking.Host {
                override val now get() = SystemClock.uptimeMillis()
                override val stepMs by lazy { (WearMapNative.nativePickStepSeconds() * MS_PER_S).toLong() }
                override val isMapMoving get() = isDragging || slide != null || zooming.isAnimating

                override fun post(action: Runnable, delayMs: Long) {
                    handler.postDelayed(action, delayMs)
                }

                override fun cancel(action: Runnable) = handler.removeCallbacks(action)

                override fun ask(stops: List<Navigator.Point>, onPicked: (PickedPoint?) -> Unit) =
                    renderer.pickPoint(lat, lon, zoom, shownCoordinate(), stops, onPicked)

                override fun isUnderMark(point: PickedPoint): Boolean {
                    val (x, y) = camera().toScreen(point.lat, point.lon, widthPx, heightPx, renderer.tileSizePx)
                    return (Offset(x, y) - restPlace).getDistance() < 1
                }

                override fun slideUnderMark(point: PickedPoint) {
                    onPicked?.invoke()
                    slideTo(point.lat, point.lon)
                }

                override fun pickedChanged() = publish()
            },
        )

    /** The pin a tap dropped; it moves with the map. */
    var pin: MapPin? = null
        set(value) {
            field = value
            publish()
        }

    /** By the appearance setting or the sun: the whole interface follows. */
    var view = View.LIGHT
        private set

    private var settings = MapSettings()
    private val currentView = CurrentView(::applyStyle)

    /** The saved camera, if any: the first position then does not move the map to it. */
    fun restore(lat: Double, lon: Double, zoom: Double, lastPlace: Pair<Double, Double>?) {
        currentView.lastPlace = lastPlace
        centerOn(lat to lon)
        this.zoom = zoom
        hasSavedCenter = true
        applyStyle()
        publish()
    }

    /** The layers and the settings, as the watchOS app's MapModel applies them. */
    fun applySettings(newSettings: MapSettings) {
        settings = newSettings
        if (usesCompass != newSettings.compass) {
            usesCompass = newSettings.compass
            turning.dropWithoutDirection(outing, usesCompass)
            updatePower()
            if (!usesCompass) {
                turning.forgetCompass()
                updateMapHeading(force = true)
                moveShown()
            }
        }
        if (power.gpsMode != newSettings.gpsMode) {
            power = power.copy(gpsMode = newSettings.gpsMode)
            updatePower()
        }
        applyStyle()
        onButtonChanged?.invoke()
    }

    // The light or dark style by the setting; automatic, dark while the sun is down at the user's place.
    private fun applyStyle() {
        val oldView = view
        view = currentView.at(settings.appearance, myPosition(), (lat to lon).takeIf { hasSavedCenter })
        renderer.setLook(settings.look(view))
        if (oldView != view) onButtonChanged?.invoke()
    }

    /** Where the maps are, when nothing was saved and no position came yet. */
    fun showMaps(camera: MapCamera) {
        if (hasSavedCenter || myLocation != null) return
        centerOn(camera.lat to camera.lon)
        zoom = camera.zoom
        publish()
    }

    fun setScreenSize(width: Int, height: Int) {
        widthPx = width
        heightPx = height
        fit.layoutChanged(isSizeChanged = true)
        publish()
    }

    /** The finger moved from a point of the screen to another, in pixels: what was under it stays under it. */
    fun drag(fromX: Float, fromY: Float, toX: Float, toY: Float) {
        val tileSize = renderer.tileSizePx
        if (tileSize == 0) return
        isDragging = true
        // A point comes under the mark while the finger moves the map on.
        if (slide?.to != null) slide = null
        fit.dropAll()
        stopFollowing()
        if (slide == null) centerInMiddle()
        val under = coordinateAt(fromX, fromY) ?: return
        val moved = camera().showing(under, toX, toY, widthPx, heightPx, tileSize)
        centerOn(moved.lat to moved.lon)
        publish()
    }

    // How the map the user took from the position is shown: turned as it was then, as the phone's, until it follows
    // again or an area is shown; north up otherwise.
    private var leftView = FollowedView.NORTH_UP

    // The user takes the map: nothing on the screen changes by that itself.
    private fun stopFollowing() {
        if (!isFollowing) return
        val view = navigationView()
        isFollowing = false
        leftView = view
    }

    private val middle: Offset get() = Offset(widthPx / 2f, heightPx / 2f)

    // Where the center of the map the user took is, x and y in pixels: in the screen's middle, or under the mark while
    // a point is chosen, so that the crown zooms around it.
    private val restPlace: Offset
        get() = if (picking.isActive) PickMark.place(widthPx, heightPx, isRoundScreen, panelWidth) else middle

    // The map's center is in its place again (restPlace), what is there staying there.
    private fun centerInMiddle() {
        val rest = restPlace
        if (leftView.isAt(rest - middle)) return
        coordinateAt(rest.x, rest.y)?.let(::centerOn)
        leftView = leftView.toward(rest - middle, 1.0)
    }

    /**
     * The map stays as it is, under the mark; a chosen point, its latitude and longitude, glides under it, also while
     * the finger moves the map on. As MapModel.startPicking on watchOS.
     */
    fun startPicking(at: Pair<Double, Double>? = null) {
        val tileSize = renderer.tileSizePx
        if (tileSize == 0 || widthPx == 0 || picking.isActive) return
        slide = null
        handler.removeCallbacks(returnToPosition)
        fit.dropAll()
        picking.start(returnsToPosition = isFollowing)
        stopFollowing()
        renderer.resetPick()
        renderer.onFrame = picking::refresh
        if (at == null) {
            centerInMiddle()
        } else {
            val (x, y) = camera().toScreen(at.first, at.second, widthPx, heightPx, tileSize)
            leftView = leftView.toward(Offset(x, y) - middle, 1.0)
            slide = Slide(at, leftView, to = null, flights.start)
            centerOn(at)
            frames.start()
        }
        publish()
    }

    /** The choice is over without a point: the map goes back to the position it followed. */
    fun cancelPicking() {
        if (!picking.isActive) return
        finishPicking()
        if (picking.returnsToPosition) showMyPosition()
    }

    /** The point is chosen: the map stays there, navigating until it comes back by itself. */
    fun finishPicking() {
        endPicking()
        returnLater()
        publish()
    }

    // Also when something else moves the map: it is shown as that asks.
    private fun endPicking() {
        if (!picking.isActive) return
        picking.end()
        renderer.onFrame = null
        slide = null
    }

    private fun centerOn(point: Pair<Double, Double>) {
        lat = point.first
        lon = point.second
    }

    // Before the followed position's place on the screen changes, as an outing or its panel ends: it glides there.
    private fun glideInPlace() {
        if (!isFollowing || !fliesCamera() || widthPx == 0) return
        returning = Returning.turning(camera())
        frames.start()
    }

    fun endDrag() {
        isDragging = false
        publish()
        picking.moved()
        returnLater()
    }

    /** While navigating the map comes back, as the phone's after 20 s; sooner on a watch, glanced at. */
    fun returnLater() {
        handler.removeCallbacks(returnToPosition)
        if (outing.isGuided && !picking.isActive) handler.postDelayed(returnToPosition, RETURN_DELAY_MS)
    }

    /** The crown turns: the map follows it smoothly, with reduced motion at once, as after the Digital Crown. */
    fun zoomBy(delta: Double) {
        fit.dropAll()
        zooming.turn(delta, fliesCamera())
        if (zooming.isAnimating) frames.start()
        publish()
        settleLater()
    }

    // Once the zoom stops, the frame is composed for the one it ended at: nothing else may be drawn after it.
    private fun settleLater() {
        handler.removeCallbacks(settle)
        handler.postDelayed(settle, MapZooming.SETTLE_MS)
    }

    /** The zoom the map goes to: where the animation or the crown's glide ends while one runs. */
    val zoomTarget: Double get() = zooming.target

    /** An area (a route, a track) is shown whole, the map not moved since. */
    val isAreaShown: Boolean get() = fit.isShowing

    /** Smoothly to the zoom, around the middle; what was shown stays as it is now. */
    fun zoomTo(target: Double) {
        fit.dropAll()
        zoomedByHand()
        animateZoom(target, isByHand = true)
    }

    /** The user zoomed, by whatever means: the auto zoom waits, the ring of scale is shown. */
    fun zoomedByHand() = zooming.byHand()

    /** The position button: back to the position, then the map with the user and back north up. */
    fun tapPositionButton() {
        if (!isFollowing || !outing.mayTurnMap(usesCompass)) return showMyPosition()
        turning.toggle(outing)
        updateMapHeading(force = true)
        if (flights.areAtOnce) turning.jump()
        moveShown()
        onButtonChanged?.invoke()
    }

    /** The guidance starts or ends: the precise positions, the map along the way and the position low while it goes. */
    fun setNavigating(navigating: Boolean, isBicycle: Boolean = false) {
        setBicycle(isBicycle)
        changeOuting(outing.copy(isNavigating = navigating))
    }

    /** The phone navigates along its route shown here: the map is as along the watch's own. */
    fun setPhoneGuiding(guiding: Boolean, isBicycle: Boolean) {
        if (outing.isPhoneGuiding == guiding) return
        if (guiding && !outing.isNavigating) setBicycle(isBicycle)
        changeOuting(outing.copy(isPhoneGuiding = guiding))
    }

    /** A workout runs: its way needs the precise positions with the wrist down too. */
    fun setTracking(tracking: Boolean) = changeOuting(outing.copy(isTracking = tracking))

    private fun setBicycle(isBicycle: Boolean) {
        markTracker.setBicycle(isBicycle)
        this.isBicycle = isBicycle
    }

    private fun changeOuting(new: MapOuting) {
        val old = outing
        if (new == old) return
        glideInPlace()
        outing = new
        positionHeading.setOuting(new.isOuting)
        turning.dropWithoutDirection(new, usesCompass)
        aimMark()
        power = power.copy(isActive = new.isActive)
        updatePower()
        if (new.isNavigating == old.isNavigating && new.isGuided == old.isGuided) {
            // The map of an outing tells less, and turns along the way.
            updateMapHeading()
            publish()
            return
        }
        turning.startNavigating()
        handler.removeCallbacks(returnToPosition)
        updateMapHeading(force = true)
        if (new.isGuided) showMyPosition() else moveShown()
    }

    /** The last position on the route's line, as the guidance matched it; null off the route. */
    fun setRouteSnap(snap: NavigationState.Snap?) {
        routeSnap = myLocation?.let { snap?.copy(lat = snap.lat - it.latitude, lon = snap.lon - it.longitude) }
        updateMapHeading()
        moveShown()
    }

    /**
     * The guidance waits, another route is built, and the user goes on: along the own course, not the route's where it
     * was matched last, whose line the arrow stays on only until the way turns.
     */
    fun holdRouteSnap() {
        routeSnap = positionHeading.hold(routeSnap)
        updateMapHeading()
    }

    fun setLocationAccess(granted: Boolean) {
        hasLocationAccess = granted
        updatePower()
    }

    /** The screen is bright, dimmed with the wrist down (Always On), or the app is in the background. */
    fun setScreen(visible: Boolean, alwaysOn: Boolean) {
        if (power.isVisible == visible && power.isAlwaysOn == alwaysOn) return
        // The sun rose or set while the watch slept: before anything is drawn.
        if (visible) applyStyle()
        power = power.copy(isVisible = visible, isAlwaysOn = alwaysOn)
        // A check missed while the watch slept is made now.
        markTracker.update()
        // Gliding only on a bright screen: dimmed, the latest at once.
        moveShown()
        updatePower()
        if (!visible) cancelPicking()
    }

    /** The map is on the screen, not a list over it. */
    val isMapShown: Boolean get() = power.isMapShown

    /** The map is on the screen, not a list over it: the compass and the frames wait otherwise. */
    fun setMapShown(isShown: Boolean) {
        if (power.isMapShown == isShown) return
        power = power.copy(isMapShown = isShown)
        updatePower()
        if (!isShown) cancelPicking()
    }

    /** A dialog is over the whole of the screen (MapCover): the map rests behind it. */
    fun setMapCovered(isCovered: Boolean) {
        power = power.copy(isMapCovered = isCovered)
        updatePower()
    }

    /** The user's latitude and longitude, null without a position. */
    fun myPosition(): Pair<Double, Double>? = myLocation?.let { it.latitude to it.longitude }

    /**
     * A recovered workout goes on: the map follows the position at once, at the last position of its journal until the
     * first fix comes, not at a spot saved earlier (C0-4), as MapModel.follow(from:) on watchOS.
     */
    fun followFrom(lat: Double, lon: Double) {
        if (myLocation != null) return showMyPosition()
        resumedAt = lat to lon
        returning = null
        jumpTo(lat, lon, follows = true)
    }

    /** A found place in the middle, zoomed in to the position's zoom at least, as MapModel.show on watchOS. */
    fun show(lat: Double, lon: Double) {
        fit.dropFit()
        jumpTo(lat, lon, follows = false)
        returnLater()
    }

    internal fun jumpTo(lat: Double, lon: Double, follows: Boolean, to: Double = max(zoom, MY_POSITION_ZOOM)) {
        endPicking()
        slide = null
        centerOn(lat to lon)
        zoom = to
        isFollowing = follows
        publish()
    }

    /**
     * Bookmarks, a track or a trail on the screen, as MapModel.show(latLons) on watchOS: all of it clear of the
     * controls (review 6 P1-8). `latLons` are latitude and longitude pairs.
     */
    fun showArea(latLons: FloatArray, marks: DoubleArray = DoubleArray(0)) {
        if (latLons.size < 2) return
        endPicking()
        isFollowing = false
        slide = null
        fit.show(latLons, marks)
    }

    /**
     * The frames of what lies over the map, as Compose lays them out: fours of left, top, right, bottom in pixels. What
     * must stay seen keeps clear of them (MapFit).
     */
    fun setControls(frames: FloatArray, pxPerDp: Float, isRound: Boolean) = fit.setControls(frames, pxPerDp, isRound)

    /**
     * The selected place or the pin, until the user moves the map: clear of the controls that come with it. The map
     * does not go to one that [isFar], and only as far as it must to one that [movesLeast].
     */
    fun setFocus(point: Pair<Double, Double>?, isFar: Boolean = false, movesLeast: Boolean = false) {
        isPlaceOpen = point != null && !movesLeast
        fit.setFocus(point.takeUnless { isFar }, movesLeast)
        publish()
    }

    /** The map moves to the point, as MapModel.slide on watchOS: the selected place in the middle. */
    fun slideTo(lat: Double, lon: Double) {
        fit.dropFit()
        stopFollowing()
        slide = Slide(this.lat to this.lon, leftView, lat to lon, flights.start)
        frames.start()
    }

    fun camera(): MapCamera = navigationView().camera(lat, lon, zoom, tilt.on(heightPx))

    /** Back to the position, the map following it: gliding there on a bright screen, as the phone's camera. */
    fun showMyPosition() {
        endPicking()
        fit.dropAll()
        val from = camera()
        isFollowing = true
        returning = null
        slide = null
        val target = shownPosition.place ?: myPosition() ?: return
        val minZoom =
            if (outing.isOuting) WearMapNative.nativeGuidedZoom(isBicycle, positionHeading.speed) else MY_POSITION_ZOOM
        // Zoomed out for a stop asked about, it stays, the wrist down and up again too.
        if (zoom < minZoom && !askedZoom.isOut) animateZoom(minZoom)
        val tileSize = renderer.tileSizePx
        if (fliesCamera() && widthPx > 0 && tileSize > 0) {
            returning = Returning.of(from, target, widthPx, heightPx, tileSize)
            if (returning != null) return frames.start()
        }
        centerOn(target)
        publish()
    }

    // The latitude and longitude of the arrow: the position, moved onto the route as the guidance last did until it
    // matches the next one, not to jump between them.
    internal fun shownCoordinate(): Pair<Double, Double>? =
        myLocation?.let { (it.latitude + (routeSnap?.lat ?: 0.0)) to (it.longitude + (routeSnap?.lon ?: 0.0)) }

    // While following, the map turns with the user or is north up.
    private fun navigationView(): FollowedView {
        val followed = followedView()
        val back = returning ?: return followed
        return followed.reached(back.from, turn(back.from.heading, followed.heading, back.share).first, back.share)
    }

    // The core's place of the position: beside the panel, on an outing low while the map is turned.
    private fun followedView(): FollowedView {
        if (!isFollowing) return leftView
        if (widthPx == 0) return FollowedView.NORTH_UP
        val isOverCard = cardOnTheWay != null
        val isLow = WearMapNative.nativeIsPositionLow(outing.isOuting, isFollowing, isMapTurned)
        val anchor = WearMapNative.nativeFollowedAnchor(widthPx, heightPx, isRoundScreen, panelWidth, isLow, isOverCard)
        return FollowedView.at(turning.shown, anchor, widthPx, heightPx)
    }

    /**
     * The share of the screen's width a panel at its left edge takes: the followed position is in the middle of the
     * rest, and what was in the middle of a map left there goes aside with a panel that comes. None yet.
     */
    var panelWidth = 0.0
        set(value) {
            if (field == value) return
            glideInPlace()
            if (!isFollowing && !picking.isActive && slide == null) fit.makeWay(value - field)
            field = value
            // The mark is in the middle of the rest.
            if (picking.isActive && slide == null) centerInMiddle()
            publish()
        }

    /**
     * While it is there the followed position is over it, and for a stop asked about the map is zoomed out once for the
     * stop to be seen: both go back as they were after it.
     */
    var cardOnTheWay: CardOnTheWay? = null
        set(value) {
            // Once for a card.
            if ((value == null) == (field == null)) return
            glideInPlace()
            field = value
            val position = shownCoordinate().takeIf { isFollowing }
            askedZoom.change(value?.stop, position, followedView().heading, panelWidth)?.let(::zoomByItself)
            publish()
        }

    private fun zoomByItself(target: Double) {
        if (smoothsMovement()) animateZoom(target) else zoom = target
    }

    /** The minimal panel's mark over the map, in pixels: no names under it. */
    var panelMark: RectF? = null
        set(value) {
            if (field == value) return
            field = value
            publish()
        }

    private fun smoothsMovement(): Boolean = power.isVisible

    val flights = Flights()

    private fun fliesCamera(): Boolean = smoothsMovement() && !flights.areAtOnce

    // The drawn position, heading and mark go to the latest ones: at once, or gliding on a bright screen. Behind a
    // dialog at once too, but a way back to the position begun by its answer waits for the map.
    private fun moveShown() {
        positionHeading.update()
        val target = shownCoordinate()
        val isAtOnce = !smoothsMovement() || (plan.mapRests && returning == null)
        if (isAtOnce || target == null || shownPosition.isFarFrom(target)) {
            // Without a position the zoom goes on.
            if (!smoothsMovement()) stopAnimating()
            returning = null
            target?.let(shownPosition::jumpTo)
            turning.jump()
            if (isFollowing && target != null) centerOn(target)
            publish()
            return
        }
        frames.start()
    }

    private fun stopAnimating() {
        if (frames.isRunning) zooming.end()
        frames.stop()
    }

    // A step of the glides, the return and the zoom; true while any goes on.
    private fun step(now: Long, seconds: Double): Boolean {
        // The core's look and course glide between the compass's and the GPS's steps themselves: the map's turn follows
        // them by its steps of 5°.
        updateMapHeading()
        val glided = glide.step(shownCoordinate(), seconds, ::aimMark)
        // All stepped every frame: the zoom, the slide and the tilt go on together.
        val zoomedAndSlid = zooming.step(now, seconds) and stepSlide(now) and tilt.step(seconds)
        val returned = (returning?.share ?: 1.0) >= 1.0
        val shown = shownPosition.place
        if (isFollowing && shown != null) centerOn(returning?.center(shown.first, shown.second) ?: shown)
        if (returned) returning = null
        return !(glided && returned && zoomedAndSlid)
    }

    // The last picture is the exact one, and what the user does by hand goes at the full rate. The seconds without a
    // step after it.
    private fun stepped(): Double {
        val isPlain = frames.isRunning && !(isDragging || returning != null || slide != null || zooming.isBusy)
        if (!isPlain || glide.isSeen(glidePicture())) publish() else updateNorth()
        if (!frames.isRunning && zooming.isSettling) settleLater()
        if (!isPlain || tilt.isGliding) return 0.0
        val aim = turning.aim(outing, isFollowing, positionHeading.routeCourse(routeSnap), view)
        return glide.pause(glidePicture(), aim)
    }

    // Ease out over the pan's time; true once the map is there.
    private fun stepSlide(now: Long): Boolean {
        val current = slide ?: return true
        val share = current.share(now)
        current.center(share)?.let(::centerOn)
        leftView = current.view.toward(restPlace - middle, share)
        if (share < 1) return false
        slide = null
        return true
    }

    private fun animateZoom(target: Double, isByHand: Boolean = false) {
        zooming.animate(target, flights.start, isByHand)
        frames.start()
    }

    private fun updateMapHeading(force: Boolean = false) {
        positionHeading.update()
        val wasTurned = isMapTurned
        turning.update(outing, bearing(), heading ?: -1.0, force) {
            // The position goes low with the turn, or back to the middle.
            if (outing.isOuting) glideInPlace()
        }
        if (isMapTurned != wasTurned) onButtonChanged?.invoke()
    }

    // Where the user goes: the last trusted course, held while standing; on the route, along it, as the phone's arrow.
    // Negative before the first course.
    private fun bearing(): Double = positionHeading.wayCourse(routeSnap)

    private fun didUpdate(location: Location, earlier: List<Location>) {
        rest.onPosition(location)
        // On a rest the positions only tell when the user leaves: drifting, they would move the guidance off the way.
        // So all of a batch, also of the one that ends the rest: a single one is not recorded there either.
        if (isResting) return
        frames.endPause()
        val isFirst = myLocation == null
        markTracker.onFix(location)
        myLocation = location
        positionMarker.setAccuracy(location)
        markTracker.update()
        // After the moving it is trusted by.
        positionHeading.setMoving(markTracker.isMoving)
        positionHeading.onFix(location)
        updateMapHeading()
        onEarlierLocations(earlier)
        locationListeners.forEach { it(location) }
        if (currentView.isOutdated(location.latitude, location.longitude)) applyStyle()
        if (isFollowing || followsFirst(isFirst)) {
            if (!isFollowing) isFollowing = true
            // Not while a card shows where a stop is, or that a way back is built.
            if (outing.isOuting && settings.autoZoom && cardOnTheWay == null) {
                zooming.auto(isBicycle, positionHeading.speed)?.let(::zoomByItself)
            }
        }
        moveShown()
        picking.refresh()
    }

    // The first position on a fresh install follows, unless an overview waits for its fit (review 7).
    private fun followsFirst(isFirst: Boolean) = isFirst && !hasSavedCenter && !fit.isShowing && !picking.isActive

    // The session's moving decides whether the course is trusted (review 8 P0-1).
    private fun movingChanged() {
        positionHeading.setMoving(markTracker.isMoving)
        updateMapHeading()
    }

    private fun didUpdateCompass(degrees: Double) {
        // The sensor tells some 20 readings a second also of a watch lying still: most change nothing.
        if (!positionHeading.onCompass(degrees)) return
        frames.endPause()
        updateMapHeading()
        moveShown()
    }

    // The sensors follow what the user sees and does: no positions or compass with the wrist down unless guiding
    // or recording, no compass off the map, no map in Always On.
    private fun updatePower() {
        rest.setRunning(power.isActive && power.gpsMode != GpsMode.MAXIMUM)
        power = power.copy(isStationary = isResting)
        val old = plan
        plan = PowerPlan.of(power, context.getSystemService(PowerManager::class.java))
        positionHeading.setCompassFilter(plan.headingFilterDegrees)
        positionHeading.setDistanceFilter(if (isGpsResting) 0.0 else plan.distanceFilterMeters)
        updateLocation()
        updateCompass()
        // Behind a dialog what glides stops where it is; once it is gone all goes on, or ends at once by its time.
        frames.isWaiting = plan.mapRests
        if (old.mapRests && !plan.mapRests) moveShown()
        publish()
        if (plan != old) {
            markTracker.setPlan(plan.distanceFilterMeters, isGpsResting)
            onPlanChanged?.invoke()
        }
    }

    // Not with the map looked at: raising the wrist after a rest, the user wants to see the first steps.
    private val isResting: Boolean get() = rest.isResting && !power.isVisible

    // A navigation waits for a recent position to start (review 9 P1-5).
    private var isPositionAwaited = false

    /** The next position at once, standing too: without the filter of a map looked at, while [isAwaited]. */
    fun awaitPosition(isAwaited: Boolean) {
        isPositionAwaited = isAwaited
        updateLocation()
    }

    private fun updateLocation() {
        val request = LocationSource.Request.of(plan, isResting, isPositionAwaited)
        positions.update(plan.takeIf { hasLocationAccess }, request, ::didUpdate) {
            // The mark stays at the filter's last position: standing, the fixes around it would move it to and fro.
            if (myLocation != null && positionMarker.setAccuracy(it)) publish()
        }
    }

    private fun updateCompass() {
        // An old look would point wrong.
        if (compass.run(plan.compass && usesCompass, keepsLook = plan.mapRests)) positionHeading.stopCompass()
    }

    private fun glidePicture() = camera().let { GlidePicture(it, positionMark(it), shownCoordinate()) }

    private fun glideScreen() =
        GlideScreen(widthPx, heightPx, isRoundScreen, context.resources.displayMetrics.density, renderer.tileSizePx)

    // The arrows of the guidance and the compass button have their own steps: with the map and the arrow at rest too.
    private fun updateNorth() {
        if (north.update(-(heading ?: camera().heading), isFollowing && isMapTurned)) onButtonChanged?.invoke()
    }

    // The scene of the camera now: the position over the map and the north, as updateLayer.
    private fun publish() {
        // Something else is drawn: with what the glide has come to.
        frames.endPause()
        if (tilt.aim(tiltRule, zoomTarget, fliesCamera())) frames.start()
        if (!aimMark()) frames.start()
        // The tiles' size comes with the renderer: an area asked for before it is shown now.
        fit.layoutChanged(isSizeChanged = false)
        // The zoom button stays where it was while the map is moved.
        if (isFollowing) fit.ownPlace = followedView().place(widthPx, heightPx).takeIf { panelWidth > 0 }
        picking.setCamera(lat, lon, zoom)
        val camera = camera()
        updateNorth()
        val moving = isDragging || frames.isRunning || zooming.isSettling
        val mark = positionMark(camera)
        glide.onDrawn(GlidePicture(camera, mark, shownCoordinate()))
        val scene = MapScene(camera, mark, moving, plan.drawsMap, plan.minFrameIntervalSeconds, pin)
        val isMapSeen = plan.drawsMap && power.isVisible && power.isMapShown
        if (!isMapSeen || isPlaceOpen) zooming.hideRing()
        renderer.setScene(
            scene.copy(
                isOuting = outing.isOuting,
                freeWidthPx = (widthPx * (1 - panelWidth)).toFloat(),
                isRoundScreen = isRoundScreen,
                cameraEnd = camera.goingTo(slide?.to, zoomTarget, tilt.endOn(heightPx)),
                isDragging = isDragging,
                zoomedByHandAt = zooming.ringAt,
                followedPx = if (isFollowing) followedView().place(widthPx, heightPx) else null,
                isOverCard = cardOnTheWay != null,
                controls = fit.allControls,
                panelMark = panelMark,
                pickMark = picking.mark(restPlace),
            ),
        )
        onCameraDrawn?.invoke()
    }

    // The dot or the arrow at the drawn position (wearable::PositionMarker); before the first fix of a recovered
    // workout at its last journaled one, dimmed, as on watchOS (S11).
    private fun positionMark(camera: MapCamera): PositionMark? {
        val location = myLocation
        val place = if (location == null) resumedAt else shownPosition.place ?: shownCoordinate()
        val isDimmed = location == null || markTracker.isPositionLost
        return place?.let { positionMarker.at(it, view, camera.heading, isDimmed) }
    }

    // True once the latest mark is shown.
    private fun aimMark(): Boolean {
        positionMarker.aim(outing.isOuting, bearing(), positionHeading, isFollowing && isMapTurned)
        return if (smoothsMovement()) positionMarker.isSettled else positionMarker.jump()
    }

    /** The running workout's moving and lost, null once it ends; its way of travel for the tracker too. */
    fun setWorkoutMark(mark: WorkoutMark?) {
        // The workout ended before a fix: its last journaled position is no longer the user's.
        if (mark == null) resumedAt = null else isBicycle = mark.isBicycle
        markTracker.setWorkoutMark(mark)
        moveShown()
    }
}

/**
 * A route on the screen, as MapModel.showRoute on watchOS: whole, its ends (the first and the last point) and its
 * [points], the chosen start and the stops, clear of the controls over the map, also when they change right after (a
 * route's buttons come with its overview). `latLons` are latitude and longitude pairs.
 */
internal fun MapModel.showAll(latLons: FloatArray, points: List<Pair<Double, Double>> = emptyList()) =
    showArea(latLons, ends(latLons) + points.flatMap { listOf(it.first, it.second) })

/** How far a place is from the user as drawn, null without a position. */
internal fun MapModel.distanceText(lat: Double, lon: Double): String? =
    shownCoordinate()?.let { WearMapNative.nativeDistanceBetween(it.first, it.second, lat, lon) }

// MapModel.swift, Constants.
private const val MY_POSITION_ZOOM = 16.0
private const val GLIDE_DONE_DEGREES = 0.5
private const val RETURN_DELAY_MS = 10_000L
private const val MS_PER_S = 1000.0
private const val FULL_TURN = 360.0

/** An angle turned by a share of the shortest way toward another; whether it is there. */
internal fun turn(angle: Double, target: Double, share: Double): Pair<Double, Boolean> {
    val difference = MapCamera.angleDifference(angle, target)
    if (abs(difference) <= GLIDE_DONE_DEGREES) return target to true
    return (angle + difference * share).mod(FULL_TURN) to false
}

// The first and the last point.
private fun ends(latLons: FloatArray): DoubleArray =
    (latLons.take(2) + latLons.takeLast(2)).map(Float::toDouble).toDoubleArray()

/** Moving and lost by a running workout's session (wearable::WorkoutSession::Snapshot), and its way of travel. */
internal data class WorkoutMark(val isMoving: Boolean, val isLost: Boolean, val isBicycle: Boolean)

private fun MapSettings.look(view: View) = MapRenderer.Look(
    outdoors = outdoors,
    view = view,
    hikingTrails = hikingTrails,
    cyclingTrails = cyclingTrails,
    terrain = terrain,
    largeFont = largeFont,
    imperialUnits = imperialUnits,
    namePlacement = namePlacement.ordinal,
)

/** The map as it was left. */
internal fun MapModel.restore(view: MapCamera) {
    fit.dropAll()
    jumpTo(view.lat, view.lon, follows = false, view.zoom)
}

/** The point of the map under a point of the screen, in pixels; null before the map is shown. */
internal fun MapModel.coordinateAt(x: Float, y: Float): Pair<Double, Double>? {
    val map = fit.host
    if (map.tileSizePx == 0 || map.widthPx == 0) return null
    return camera().fromScreen(x, y, map.widthPx, map.heightPx, map.tileSizePx).let { (lat, lon) -> lat to lon }
}

/** As [MapModel.slideTo], the point a share of the screen's height above the middle: over a card at the bottom. */
internal fun MapModel.slideAbove(lat: Double, lon: Double, share: Float) {
    val map = fit.host
    if (map.tileSizePx == 0 || map.heightPx == 0) return slideTo(lat, lon)
    val y = map.heightPx * (1f / 2 - share)
    val middle = camera().centered()
    val there = middle.showing(lat to lon, map.widthPx / 2f, y, map.widthPx, map.heightPx, map.tileSizePx)
    slideTo(there.lat, there.lon)
}
