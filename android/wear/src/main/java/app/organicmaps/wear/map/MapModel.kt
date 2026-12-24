package app.organicmaps.wear.map

import android.content.Context
import android.location.Location
import android.os.PowerManager
import android.os.SystemClock
import android.view.Choreographer
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.NavigationState
import kotlin.math.abs
import kotlin.math.exp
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
    private val locationSource: LocationSource,
) {
    /** Tells the position button where the north is and whether the map follows the position. */
    var onButtonChanged: (() -> Unit)? = null

    /** The camera moved, by the finger, the crown or the position. */
    var onCameraMoved: (() -> Unit)? = null

    /** A position came, for the guidance. */
    var onLocation: ((Location) -> Unit)? = null

    var lat = 0.0
        private set
    var lon = 0.0
        private set
    var zoom = DEFAULT_ZOOM
        private set

    var isFollowing = false
        private set(value) {
            field = value
            if (!value) {
                isHeadingUp = false
                returning = null
                leftView = FollowedView.NORTH_UP
            }
            onButtonChanged?.invoke()
        }

    /**
     * Outside navigation the map turns with the user, by the button's second tap: along the compass, on a recording
     * along the way.
     */
    var isHeadingUp = false
        private set

    /** The map turns along the compass or the way while following the position: the position button shows north. */
    var isMapTurned = false
        private set

    /** The compass turns the mark at the position and, when asked, the map (the Compass setting). */
    var usesCompass = true
        private set

    /** Where the north is from the watch, degrees clockwise, for the needle of the position button. */
    var northOnScreen = 0.0
        private set

    // Guided, the map turns with the user and comes back to the position by itself; on an outing it is shown close
    // (wearable::screen::GetGuidedZoom), a level farther by bicycle.
    private var outing = MapOuting()
    private var isBicycle = false
    private val isRoundScreen = context.resources.configuration.isScreenRound

    // Navigating with the map north up, as asked by the position button; until the next navigation.
    private var isNorthUpNavigating = false

    // Where the guidance moved the last position onto the route, as offsets, and the route's course there.
    private var routeSnap: NavigationState.Snap? = null

    private var widthPx = 0
    private var heightPx = 0
    private val fit =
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
                    this@MapModel.lat = lat
                    this@MapModel.lon = lon
                    this@MapModel.zoom = zoom
                    publish()
                }

                override fun slideTo(lat: Double, lon: Double) = this@MapModel.slideTo(lat, lon)

                override fun zoomButtonsMoved() {
                    onButtonChanged?.invoke()
                }
            },
        )
    private var hasSavedCenter = false
    private var isDragging = false
    private var lastZoomChange = 0L

    // When the user zoomed last, by whatever means: the auto zoom waits (wearable::screen::GetAutoZoom).
    private var zoomedAt = 0L

    private var myLocation: Location? = null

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

    private var mapHeading = 0.0
    private val tilt = TiltGlide()
    private val tiltRule get() = TiltRule(outing.isOuting, isBicycle, settings.tiltDegrees.toDouble())
    private var shownLat: Double? = null
    private var shownLon = 0.0
    private var shownMapHeading = 0.0
    private val positionMarker = PositionMarker()
    private var returning: Returning? = null
    private var isAnimating = false
    private var lastStep = 0L
    private var zoomAnimation: ZoomAnimation? = null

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

    private val choreographer = Choreographer.getInstance()
    private val compass = Compass(context, { myLocation }, ::didUpdateCompass)

    private val animationStep = Choreographer.FrameCallback { step() }
    private val settle = Runnable { publish() }
    private val returnToPosition = Runnable { if (outing.isGuided && !isFollowing) showMyPosition() }

    private val markTracker = MarkTracker(onMovingChanged = { movingChanged() }, onCheck = { moveShown() })
    private val handler = android.os.Handler(android.os.Looper.getMainLooper())

    private var slide: Slide? = null

    /** The pin a tap dropped, latitude and longitude; it moves with the map. */
    var pin: Pair<Double, Double>? = null
        set(value) {
            field = value
            publish()
        }

    /** By the appearance setting or the sun: the whole interface follows. */
    var view = View.LIGHT
        private set

    private var settings = MapSettings()
    private var lastAppearanceCheck = 0L

    /** The saved camera, if any: the first position then does not move the map to it. */
    fun restore(lat: Double, lon: Double, zoom: Double) {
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
            isHeadingUp = isHeadingUp && outing.mayTurnMap(usesCompass)
            updatePower()
            if (!usesCompass) {
                // Where the compass turned the map it does not stay: along the way, or north up until the first course.
                mapHeading = 0.0
                isMapTurned = false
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

    // The light or dark style by the setting; automatic, dark while the sun is down at the user's place, before the
    // first position over the map's last one: no light map in the night until it comes.
    private fun applyStyle() {
        view = settings.view(myPosition() ?: (lat to lon).takeIf { hasSavedCenter })
        renderer.setLook(settings.look(view))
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
        slide = null
        fit.dropAll()
        stopFollowing()
        centerInMiddle()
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

    // The map's center is in the screen's middle again, what is there staying there.
    private fun centerInMiddle() {
        if (leftView.isCentered) return
        coordinateAt(widthPx / 2f, heightPx / 2f)?.let(::centerOn)
        leftView = leftView.centered(1.0)
    }

    private fun centerOn(point: Pair<Double, Double>) {
        lat = point.first
        lon = point.second
    }

    // Before the followed position's place on the screen changes, as an outing or its panel ends: it glides there.
    private fun glideInPlace() {
        if (!isFollowing || !smoothsMovement() || widthPx == 0) return
        returning = Returning.turning(camera())
        startAnimating()
    }

    fun endDrag() {
        isDragging = false
        publish()
        returnLater()
    }

    /** While navigating the map comes back, as the phone's after 20 s; sooner on a watch, glanced at. */
    fun returnLater() {
        handler.removeCallbacks(returnToPosition)
        if (outing.isGuided) handler.postDelayed(returnToPosition, RETURN_DELAY_MS)
    }

    /** The crown sets the zoom at once, as the Digital Crown does. */
    fun zoomBy(delta: Double) {
        zoomAnimation = null
        fit.dropAll()
        zoom = (zoom + delta).coerceIn(MapCamera.MIN_ZOOM, MapCamera.MAX_ZOOM)
        lastZoomChange = SystemClock.uptimeMillis()
        zoomedAt = lastZoomChange
        publish()
        // When the crown stops, the frame is composed for the zoom it ended at.
        handler.removeCallbacks(settle)
        handler.postDelayed(settle, ZOOM_SETTLE_MS)
    }

    /** The zoom the map goes to: the animation's end while one runs. */
    val zoomTarget: Double get() = zoomAnimation?.to ?: zoom

    /** An area (a route, a track) is shown whole, the map not moved since. */
    val isAreaShown: Boolean get() = fit.isShowing

    /** Smoothly to the zoom, around the middle; what was shown stays as it is now. */
    fun zoomTo(target: Double) {
        fit.dropAll()
        zoomedAt = SystemClock.uptimeMillis()
        animateZoom(target)
    }

    /** The position button: back to the position, then the map with the user and back north up. */
    fun tapPositionButton() {
        if (!isFollowing || !outing.mayTurnMap(usesCompass)) return showMyPosition()
        if (outing.isGuided) isNorthUpNavigating = !isNorthUpNavigating else isHeadingUp = !isHeadingUp
        updateMapHeading(force = true)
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
        // No more asked to turn where nothing turns the map: the compass off, without an outing.
        isHeadingUp = isHeadingUp && new.mayTurnMap(usesCompass)
        aimMark()
        power = power.copy(isActive = new.isActive)
        updatePower()
        if (new.isNavigating == old.isNavigating && new.isGuided == old.isGuided) {
            // The map of an outing tells less, and turns along the way.
            updateMapHeading()
            publish()
            return
        }
        isNorthUpNavigating = false
        handler.removeCallbacks(returnToPosition)
        updateMapHeading(force = true)
        if (new.isGuided) showMyPosition() else moveShown()
    }

    /** The last position on the route's line, as the guidance matched it; null off the route. */
    fun setRouteSnap(snap: NavigationState.Snap?) {
        val location = myLocation
        routeSnap =
            if (snap == null || location == null) {
                null
            } else {
                snap.copy(lat = snap.lat - location.latitude, lon = snap.lon - location.longitude)
            }
        updateMapHeading()
        moveShown()
    }

    fun setLocationAccess(granted: Boolean) {
        hasLocationAccess = granted
        updatePower()
    }

    /** The screen is bright, dimmed with the wrist down (Always On), or the app is in the background. */
    fun setScreen(visible: Boolean, alwaysOn: Boolean) {
        if (power.isVisible == visible && power.isAlwaysOn == alwaysOn) return
        power = power.copy(isVisible = visible, isAlwaysOn = alwaysOn)
        // A check missed while the watch slept is made now.
        markTracker.update()
        // Gliding only on a bright screen: dimmed, the latest at once.
        moveShown()
        updatePower()
    }

    /** The map is on the screen, not a list over it. */
    val isMapShown: Boolean get() = power.isMapShown

    /** The map is on the screen, not a list over it: the compass and the frames wait otherwise. */
    fun setMapShown(isShown: Boolean) {
        if (power.isMapShown == isShown) return
        power = power.copy(isMapShown = isShown)
        updatePower()
    }

    /** The point of the map under a point of the screen, in pixels; null before the map is shown. */
    fun coordinateAt(x: Float, y: Float): Pair<Double, Double>? {
        val tileSize = renderer.tileSizePx
        if (tileSize == 0 || widthPx == 0) return null
        val point = camera().fromScreen(x, y, widthPx, heightPx, tileSize)
        return point[0] to point[1]
    }

    /** The user's latitude and longitude, null without a position. */
    fun myPosition(): Pair<Double, Double>? = myLocation?.let { it.latitude to it.longitude }

    /** Meters from the user, null without a position. */
    fun distanceTo(lat: Double, lon: Double): Double? =
        myLocation?.let { metersBetween(it.latitude, it.longitude, lat, lon) }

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

    private fun jumpTo(lat: Double, lon: Double, follows: Boolean) {
        slide = null
        centerOn(lat to lon)
        zoom = max(zoom, MY_POSITION_ZOOM)
        isFollowing = follows
        publish()
    }

    /**
     * A route on the screen, as MapModel.showRoute on watchOS: whole, its start and finish (the first and the last
     * point) clear of the controls over the map, also when they change right after (a route's buttons come with its
     * overview). `latLons` are latitude and longitude pairs.
     */
    fun showAll(latLons: FloatArray) {
        if (latLons.size >= 2) showBounds(latLons, ends(latLons))
    }

    /**
     * Bookmarks, a track or a trail on the screen, as MapModel.show(latLons) on watchOS: all of it clear of the
     * controls (review 6 P1-8). `latLons` are latitude and longitude pairs.
     */
    fun showArea(latLons: FloatArray) {
        if (latLons.size >= 2) showBounds(latLons, DoubleArray(0))
    }

    private fun showBounds(latLons: FloatArray, ends: DoubleArray) {
        isFollowing = false
        slide = null
        fit.show(latLons, ends)
    }

    /**
     * The frames of what lies over the map, as Compose lays them out: fours of left, top, right, bottom in pixels. What
     * must stay seen keeps clear of them (MapFit).
     */
    fun setControls(frames: FloatArray, pxPerDp: Float, isRound: Boolean) = fit.setControls(frames, pxPerDp, isRound)

    /** The +/- buttons on, the pair's width and height in pixels, or off (null): placed among the controls. */
    fun setZoomButtons(pairPx: Pair<Float, Float>?) = fit.setZoomButtons(pairPx)

    /** Where the +/- buttons go: left, top, right, bottom in pixels; all zero while off or with no room for them. */
    val zoomButtons: FloatArray get() = fit.zoomButtons

    /** The selected place or the pin, until the user moves the map: clear of the controls that come with it. */
    fun setFocus(point: Pair<Double, Double>?) = fit.setFocus(point)

    /** The map moves to the point, as MapModel.slide on watchOS: the selected place in the middle. */
    fun slideTo(lat: Double, lon: Double) {
        fit.dropFit()
        stopFollowing()
        slide = Slide(this.lat to this.lon, leftView, lat to lon, SystemClock.uptimeMillis())
        startAnimating()
    }

    /** As [slideTo], the point a share of the screen's height above the middle: over a card at the bottom. */
    fun slideAbove(lat: Double, lon: Double, share: Float) {
        val tileSize = renderer.tileSizePx
        if (tileSize == 0 || heightPx == 0) return slideTo(lat, lon)
        val y = heightPx * (1f / 2 - share)
        val there = camera().centered().showing(lat to lon, widthPx / 2f, y, widthPx, heightPx, tileSize)
        slideTo(there.lat, there.lon)
    }

    fun camera(): MapCamera = navigationView().camera(lat, lon, zoom, tilt.on(heightPx))

    /** Back to the position, the map following it: gliding there on a bright screen, as the phone's camera. */
    fun showMyPosition() {
        fit.dropAll()
        val from = camera()
        isFollowing = true
        returning = null
        slide = null
        val target = shownLat?.let { it to shownLon } ?: myLocation?.let { it.latitude to it.longitude } ?: return
        val minZoom =
            if (outing.isOuting) WearMapNative.nativeGuidedZoom(isBicycle, positionHeading.speed) else MY_POSITION_ZOOM
        if (zoom < minZoom) animateZoom(minZoom)
        val tileSize = renderer.tileSizePx
        if (smoothsMovement() && widthPx > 0 && tileSize > 0) {
            returning = Returning.of(from, target, widthPx, heightPx, tileSize)
            if (returning != null) {
                startAnimating()
                return
            }
        }
        lat = target.first
        lon = target.second
        publish()
    }

    // The latitude and longitude of the arrow: the position, moved onto the route as the guidance last did until it
    // matches the next one, not to jump between them.
    private fun shownCoordinate(): Pair<Double, Double>? = myLocation?.let {
        (it.latitude + (routeSnap?.lat ?: 0.0)) to (it.longitude + (routeSnap?.lon ?: 0.0))
    }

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
        val isLow = WearMapNative.nativeIsPositionLow(outing.isOuting, isFollowing, isMapTurned)
        val anchor = WearMapNative.nativeFollowedAnchor(widthPx, heightPx, isRoundScreen, panelWidth, isLow)
        return FollowedView.at(shownMapHeading, anchor, widthPx, heightPx)
    }

    /**
     * The share of the screen's width a panel at its left edge takes: the followed position is in the middle of the
     * rest. None yet.
     */
    var panelWidth = 0.0
        set(value) {
            if (field == value) return
            glideInPlace()
            field = value
            publish()
        }

    private fun smoothsMovement(): Boolean = power.isVisible

    // The drawn position, heading and mark go to the latest ones: at once, or gliding on a bright screen.
    private fun moveShown() {
        positionHeading.update()
        val target = shownCoordinate()
        val current = shownLat
        val jumps =
            target == null ||
                current == null ||
                metersBetween(current, shownLon, target.first, target.second) > SMOOTHING_MAX_JUMP_M
        if (!smoothsMovement() || jumps) {
            stopAnimating()
            returning = null
            target?.let {
                shownLat = it.first
                shownLon = it.second
            }
            shownMapHeading = mapHeading
            if (isFollowing && target != null) {
                lat = target.first
                lon = target.second
            }
            publish()
            return
        }
        startAnimating()
    }

    private fun startAnimating() {
        if (isAnimating) return
        isAnimating = true
        lastStep = SystemClock.uptimeMillis()
        choreographer.postFrameCallback(animationStep)
    }

    private fun stopAnimating() {
        if (!isAnimating) return
        isAnimating = false
        choreographer.removeFrameCallback(animationStep)
    }

    // A step of the glides, the return and the zoom at the screen's rate while any goes on.
    private fun step() {
        val now = SystemClock.uptimeMillis()
        val seconds = (now - lastStep) / MS_PER_S
        val glided = stepShown(seconds)
        lastStep = now
        // All stepped every frame: the zoom, the slide and the tilt go on together.
        val zoomedAndSlid = stepZoom(now) and stepSlide(now) and tilt.step(seconds)
        val returned = (returning?.share ?: 1.0) >= 1.0
        val shown = shownLat
        if (isFollowing && shown != null) {
            val center = returning?.center(shown, shownLon) ?: (shown to shownLon)
            lat = center.first
            lon = center.second
        }
        if (returned) returning = null
        if (glided && returned && zoomedAndSlid) {
            isAnimating = false
        } else {
            choreographer.postFrameCallback(animationStep)
        }
        publish()
    }

    // One step of the glide; true once the drawn values are at the latest ones.
    private fun stepShown(seconds: Double): Boolean {
        // The core's look and course glide between the compass's and the GPS's steps themselves: the map's turn follows
        // them by its steps of 5°.
        updateMapHeading()
        val position = 1 - exp(-seconds / POSITION_SMOOTHING_S)
        val turnShare = 1 - exp(-seconds / TURN_SMOOTHING_S)
        var done = true
        val target = shownCoordinate()
        val current = shownLat
        if (target != null && current != null) {
            val nextLat = current + (target.first - current) * position
            val nextLon = shownLon + (target.second - shownLon) * position
            val left = metersBetween(nextLat, nextLon, target.first, target.second)
            if (left < GLIDE_DONE_M) {
                shownLat = target.first
                shownLon = target.second
            } else {
                shownLat = nextLat
                shownLon = nextLon
                done = false
            }
        } else if (target != null) {
            shownLat = target.first
            shownLon = target.second
        }
        val (headingNow, headingDone) = turn(shownMapHeading, mapHeading, turnShare)
        shownMapHeading = headingNow
        aimMark()
        return positionMarker.step(seconds) && done && headingDone && positionHeading.isSettled
    }

    // Ease out over the pan's time; true once the map is there.
    private fun stepSlide(now: Long): Boolean {
        val current = slide ?: return true
        val share = current.share(now)
        centerOn(current.center(share))
        leftView = current.view.centered(share)
        if (share < 1) return false
        slide = null
        return true
    }

    private fun animateZoom(target: Double) {
        zoomAnimation = ZoomAnimation(zoom, target, SystemClock.uptimeMillis())
        startAnimating()
    }

    // True once the zoom is there.
    private fun stepZoom(now: Long): Boolean {
        val animation = zoomAnimation ?: return true
        val (reached, isThere) = animation.at(now)
        zoom = reached
        lastZoomChange = now
        if (!isThere) return false
        zoomAnimation = null
        return true
    }

    private fun updateMapHeading(force: Boolean = false) {
        positionHeading.update()
        // North up or with the user, a navigation unless asked otherwise, else as asked: on an outing the way the user
        // goes, held while standing, without one along the compass (wearable::GetMapTurn, wearable::TurnMap).
        val turnsWithUser = if (outing.isGuided) !isNorthUpNavigating else isHeadingUp
        val turn = WearMapNative.nativeMapTurn(outing.isOuting, turnsWithUser)
        mapHeading = WearMapNative.nativeTurnMap(turn, mapHeading, bearing(), heading ?: -1.0, force)
        val isTurned = WearMapNative.nativeIsMapTurned(turn, isMapTurned, bearing(), heading ?: -1.0)
        if (isTurned != isMapTurned) {
            // The position goes low with the turn, or back to the middle.
            if (outing.isOuting) glideInPlace()
            isMapTurned = isTurned
            onButtonChanged?.invoke()
        }
    }

    // Where the user goes: the last trusted course, held while standing; on the route, along it, as the phone's arrow.
    // Negative before the first course.
    private fun bearing(): Double = positionHeading.wayCourse(routeSnap?.course)

    private fun didUpdate(location: Location) {
        rest.onPosition(location)
        // On a rest the positions only tell when the user leaves: drifting, they would move the guidance off the way.
        if (isResting) return
        val isFirst = myLocation == null
        markTracker.onFix(location)
        myLocation = location
        markTracker.update()
        // After the moving it is trusted by.
        positionHeading.setMoving(markTracker.isMoving)
        positionHeading.onFix(location)
        updateMapHeading()
        onLocation?.invoke(location)
        val now = SystemClock.uptimeMillis()
        if (settings.appearance == Appearance.AUTO && (isFirst || now - lastAppearanceCheck > APPEARANCE_CHECK_MS)) {
            lastAppearanceCheck = now
            val oldView = view
            applyStyle()
            if (oldView != view) onButtonChanged?.invoke()
        }
        if (isFollowing || followsFirst(isFirst)) {
            if (!isFollowing) isFollowing = true
            val speed = positionHeading.speed
            if (outing.isOuting && settings.autoZoom) {
                val from = zoomTarget
                val target = WearMapNative.nativeAutoZoom(from, isBicycle, speed, (now - zoomedAt) / MS_PER_S)
                if (target != from) if (smoothsMovement()) animateZoom(target) else zoom = target
            }
        }
        moveShown()
    }

    // The first position on a fresh install follows, unless an overview waits for its fit (review 7).
    private fun followsFirst(isFirst: Boolean) = isFirst && !hasSavedCenter && !fit.isShowing

    // The session's moving decides whether the course is trusted (review 8 P0-1).
    private fun movingChanged() {
        positionHeading.setMoving(markTracker.isMoving)
        updateMapHeading()
    }

    private fun didUpdateCompass(degrees: Double) {
        positionHeading.onCompass(degrees)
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
        updateLocation()
        updateCompass()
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
        val isOff = plan.location == LocationAccuracy.OFF || !hasLocationAccess
        if (isOff) return locationSource.stop()
        locationSource.start(LocationSource.Request.of(plan, isResting, isPositionAwaited), ::didUpdate)
    }

    private fun updateCompass() {
        // Stopped, an old look would point wrong.
        if (compass.run(plan.compass && usesCompass && compass.isAvailable)) positionHeading.stopCompass()
    }

    // The scene of the camera now: the position over the map and the needle's north, as updateLayer.
    private fun publish() {
        if (tilt.aim(tiltRule, zoomTarget, smoothsMovement())) startAnimating()
        if (!aimMark()) startAnimating()
        // The tiles' size comes with the renderer: an area asked for before it is shown now.
        fit.layoutChanged(isSizeChanged = false)
        val camera = camera()
        val north = -(heading ?: camera.heading)
        // A degree is not seen on the needle: the button is not redrawn for less.
        if (abs(MapCamera.angleDifference(northOnScreen, north)) >= 1) {
            northOnScreen = north
            onButtonChanged?.invoke()
        }
        val moving = isDragging || isAnimating || SystemClock.uptimeMillis() - lastZoomChange < ZOOM_SETTLE_MS
        val scene = MapScene(camera, positionMark(camera), moving, plan.drawsMap, plan.minFrameIntervalSeconds, pin)
        val freeWidthPx = (widthPx * (1 - panelWidth)).toFloat()
        renderer.setScene(
            scene.copy(
                isOuting = outing.isOuting,
                freeWidthPx = freeWidthPx,
                isRoundScreen = isRoundScreen,
                zoomTarget = zoomTarget,
                isDragging = isDragging,
            ),
        )
        onCameraMoved?.invoke()
    }

    // The dot or the arrow at the drawn position (wearable::PositionMarker); before the first fix of a recovered
    // workout at its last journaled one, dimmed, as on watchOS (S11).
    private fun positionMark(camera: MapCamera): PositionMark? {
        val location = myLocation
        val place =
            if (location == null) resumedAt else shownLat?.let { it to shownLon } ?: shownCoordinate()
        val accuracy = location?.accuracy?.toDouble() ?: 0.0
        val isDimmed = location == null || markTracker.isPositionLost
        return place?.let { positionMarker.at(it, view, camera.heading, accuracy, isDimmed) }
    }

    // True once the latest mark is shown.
    private fun aimMark(): Boolean {
        positionMarker.aim(outing.isOuting, bearing(), heading, isFollowing && isMapTurned)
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

// MapModel.swift, Constants.
private const val DEFAULT_ZOOM = 15.0
private const val MY_POSITION_ZOOM = 16.0
private const val POSITION_SMOOTHING_S = 0.3
private const val TURN_SMOOTHING_S = 0.12
private const val SMOOTHING_MAX_JUMP_M = 300.0
private const val GLIDE_DONE_M = 0.3
private const val GLIDE_DONE_DEGREES = 0.5
private const val RETURN_DELAY_MS = 10_000L

// Frames composed while dragging come at most every 1/15 s; the zoom settles after two of them.
private const val ZOOM_SETTLE_MS = 2 * 1000L / 15
private const val MS_PER_S = 1000.0
private const val FULL_TURN = 360.0

// How often the automatic appearance checks the sun.
private const val APPEARANCE_CHECK_MS = 60_000L

/** An angle turned by a share of the shortest way toward another; whether it is there. */
private fun turn(angle: Double, target: Double, share: Double): Pair<Double, Boolean> {
    val difference = MapCamera.angleDifference(angle, target)
    if (abs(difference) <= GLIDE_DONE_DEGREES) return target to true
    return (angle + difference * share).mod(FULL_TURN) to false
}

// The first and the last point.
private fun ends(latLons: FloatArray): DoubleArray =
    (latLons.take(2) + latLons.takeLast(2)).map(Float::toDouble).toDoubleArray()

private fun metersBetween(lat1: Double, lon1: Double, lat2: Double, lon2: Double): Double {
    val result = FloatArray(1)
    Location.distanceBetween(lat1, lon1, lat2, lon2, result)
    return result[0].toDouble()
}

/** Moving and lost by a running workout's session (wearable::WorkoutSession::Snapshot), and its way of travel. */
internal data class WorkoutMark(val isMoving: Boolean, val isLost: Boolean, val isBicycle: Boolean)

private fun MapSettings.view(place: Pair<Double, Double>?): View = when (appearance) {
    Appearance.LIGHT -> View.LIGHT

    Appearance.DARK -> View.DARK

    Appearance.NEON_BLUE -> View.NEON_BLUE

    Appearance.ROADSTER -> View.ROADSTER

    Appearance.AUTO ->
        if (place != null && WearMapNative.nativeIsNight(place.first, place.second)) View.DARK else View.LIGHT
}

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
