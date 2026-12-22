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
import kotlin.math.hypot
import kotlin.math.log2
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow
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
            }
            onButtonChanged?.invoke()
        }

    /** Outside navigation the map turns along the compass around the user, by the button's second tap. */
    var isHeadingUp = false
        private set

    /** The map turns along the compass or the way while following the position: the position button shows north. */
    var isMapTurned = false
        private set

    /** The compass turns the triangle at the position and, when asked, the map (the Compass setting). */
    var usesCompass = true
        private set

    /** Where the north is from the watch, degrees clockwise, for the needle of the position button. */
    var northOnScreen = 0.0
        private set

    // While navigating the map turns with the user and comes back to the position by itself.
    private var isNavigating = false
    private var isTracking = false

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
                override val isMoving get() = slide != null || isDragging

                override fun camera() = this@MapModel.camera()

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

    // A double tap or a +/- button zoomed: the auto zoom waits.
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
    private var shownLat: Double? = null
    private var shownLon = 0.0
    private var shownMapHeading = 0.0
    private var shownBearing = -1.0

    // Where the triangle at the dot points, by the compass; null without it.
    private var shownLook: Double? = null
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
    private val returnToPosition = Runnable { if (isNavigating && !isFollowing) showMyPosition() }

    private val markTracker = MarkTracker(onMovingChanged = { movingChanged() }, onCheck = { moveShown() })
    private val handler = android.os.Handler(android.os.Looper.getMainLooper())

    private data class Returning(val from: MapCamera, val start: Long, val millis: Long)

    private data class ZoomAnimation(val from: Double, val to: Double, val start: Long)

    private data class Slide(
        val fromLat: Double,
        val fromLon: Double,
        val toLat: Double,
        val toLon: Double,
        val start: Long,
    )

    private var slide: Slide? = null

    /** The pin a tap dropped, latitude and longitude; it moves with the map. */
    var pin: Pair<Double, Double>? = null
        set(value) {
            field = value
            publish()
        }

    /** The map is dark now, by the appearance setting or the sun: the buttons over it follow. */
    var isDarkMap = false
        private set

    private var settings = MapSettings()
    private var lastAppearanceCheck = 0L

    /** The saved camera, if any: the first position then does not move the map to it. */
    fun restore(lat: Double, lon: Double, zoom: Double) {
        this.lat = lat
        this.lon = lon
        this.zoom = zoom
        hasSavedCenter = true
        publish()
    }

    /** The layers and the settings, as the watchOS app's MapModel applies them. */
    fun applySettings(newSettings: MapSettings) {
        settings = newSettings
        if (usesCompass != newSettings.compass) {
            usesCompass = newSettings.compass
            // Without the compass the map is not turned along it.
            if (!usesCompass) isHeadingUp = false
            updatePower()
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
        isDarkMap = settings.isDark(myLocation)
        renderer.setLook(settings.look(isDarkMap))
    }

    /** Where the maps are, when nothing was saved and no position came yet. */
    fun showMaps(camera: MapCamera) {
        if (hasSavedCenter || myLocation != null) return
        lat = camera.lat
        lon = camera.lon
        zoom = camera.zoom
        publish()
    }

    fun setScreenSize(width: Int, height: Int) {
        widthPx = width
        heightPx = height
        fit.layoutChanged(isSizeChanged = true)
        publish()
    }

    fun drag(dx: Float, dy: Float) {
        val tileSize = renderer.tileSizePx
        if (tileSize == 0) return
        isDragging = true
        slide = null
        fit.dropAll()
        isFollowing = false
        val moved = camera().dragged(dx, dy, tileSize)
        lat = moved.lat
        lon = moved.lon
        publish()
    }

    fun endDrag() {
        isDragging = false
        publish()
        returnLater()
    }

    /** While navigating the map comes back, as the phone's after 20 s; sooner on a watch, glanced at. */
    fun returnLater() {
        handler.removeCallbacks(returnToPosition)
        if (isNavigating) handler.postDelayed(returnToPosition, RETURN_DELAY_MS)
    }

    /** The crown sets the zoom at once, as the Digital Crown does. */
    fun zoomBy(delta: Double) {
        zoomAnimation = null
        fit.dropAll()
        zoom = (zoom + delta).coerceIn(MapCamera.MIN_ZOOM, MapCamera.MAX_ZOOM)
        lastZoomChange = SystemClock.uptimeMillis()
        publish()
        // When the crown stops, the frame is composed for the zoom it ended at.
        handler.removeCallbacks(settle)
        handler.postDelayed(settle, ZOOM_SETTLE_MS)
    }

    /** The +/- buttons: one level in or out, smoothly, as the phone's buttons zoom. */
    fun zoomIn() = zoomStep(1.0)

    fun zoomOut() = zoomStep(-1.0)

    private fun zoomStep(step: Double) =
        zoomTo((zoomTarget.roundToInt() + step).coerceIn(MapCamera.MIN_ZOOM, MapCamera.MAX_ZOOM))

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

    /** The position button: back to the position, then the map along the compass and back north up. */
    fun tapPositionButton() {
        if (!isFollowing || !usesCompass) {
            showMyPosition()
            return
        }
        if (isNavigating) isNorthUpNavigating = !isNorthUpNavigating else isHeadingUp = !isHeadingUp
        updateMapHeading(force = true)
        moveShown()
        onButtonChanged?.invoke()
    }

    /** The guidance starts or ends: the precise positions, the map along the way and the position low while it goes. */
    fun setNavigating(navigating: Boolean, isBicycle: Boolean = false) {
        markTracker.setBicycle(isBicycle)
        if (isNavigating == navigating) return
        isNavigating = navigating
        power = power.copy(isActive = navigating || isTracking)
        isNorthUpNavigating = false
        handler.removeCallbacks(returnToPosition)
        updatePower()
        updateMapHeading(force = true)
        if (navigating) showMyPosition() else moveShown()
    }

    /** A workout runs: its way needs the precise positions with the wrist down too. */
    fun setTracking(tracking: Boolean) {
        isTracking = tracking
        power = power.copy(isActive = isNavigating || tracking)
        updatePower()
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
        if (myLocation != null) {
            showMyPosition()
            return
        }
        resumedAt = lat to lon
        returning = null
        slide = null
        this.lat = lat
        this.lon = lon
        zoom = max(zoom, MY_POSITION_ZOOM)
        isFollowing = true
        publish()
    }

    /** A found place in the middle, zoomed in to the position's zoom at least, as MapModel.show on watchOS. */
    fun show(lat: Double, lon: Double) {
        fit.dropFit()
        isFollowing = false
        slide = null
        this.lat = lat
        this.lon = lon
        zoom = max(zoom, MY_POSITION_ZOOM)
        publish()
        returnLater()
    }

    /**
     * A route on the screen, as MapModel.showRoute on watchOS: whole, its start and finish (the first and the last
     * point) clear of the controls over the map, also when they change right after (a route's buttons come with its
     * overview). `latLons` are latitude and longitude pairs.
     */
    fun showAll(latLons: FloatArray) {
        if (latLons.size < 2) return
        val ends =
            doubleArrayOf(
                latLons[0].toDouble(),
                latLons[1].toDouble(),
                latLons[latLons.size - 2].toDouble(),
                latLons[latLons.size - 1].toDouble(),
            )
        showBounds(latLons, ends)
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
        isFollowing = false
        slide = Slide(this.lat, this.lon, lat, lon, SystemClock.uptimeMillis())
        startAnimating()
    }

    /** As [slideTo], the point a share of the screen's height above the middle: over a card at the bottom. */
    fun slideAbove(lat: Double, lon: Double, share: Float) {
        val tileSize = renderer.tileSizePx
        if (tileSize == 0 || heightPx == 0) return slideTo(lat, lon)
        val center = MapCamera(lat, lon, zoom).fromScreen(0f, heightPx * share, 0, 0, tileSize)
        slideTo(center[0], center[1])
    }

    fun camera(): MapCamera {
        val view = navigationView()
        return MapCamera(lat, lon, zoom, view.first, view.second)
    }

    /** Back to the position, the map following it: gliding there on a bright screen, as the phone's camera. */
    fun showMyPosition() {
        fit.dropAll()
        val from = camera()
        isFollowing = true
        returning = null
        slide = null
        val target = shownLat?.let { it to shownLon } ?: myLocation?.let { it.latitude to it.longitude } ?: return
        val minZoom = if (isNavigating) NAVIGATION_ZOOM else MY_POSITION_ZOOM
        if (zoom < minZoom) animateZoom(minZoom)
        val tileSize = renderer.tileSizePx
        if (smoothsMovement() && widthPx > 0 && tileSize > 0) {
            val point = from.toScreen(target.first, target.second, widthPx, heightPx, tileSize)
            val screens =
                hypot(point[0] - widthPx / 2.0, point[1] - heightPx / 2.0 - from.centerOffsetPx) /
                    min(widthPx, heightPx)
            val seconds = max(RETURN_MIN_S, screens / RETURN_SCREENS_PER_S)
            if (seconds <= RETURN_MAX_S) {
                returning = Returning(from, SystemClock.uptimeMillis(), (seconds * MS_PER_S).toLong())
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

    // While navigating and following, the map turns with the user and the position sits low; north up otherwise.
    private fun navigationView(): Pair<Double, Float> {
        val followed = followedView()
        val back = returning ?: return followed
        val progress = returnProgress() ?: return followed
        return turn(back.from.heading, followed.first, progress).first to
            (back.from.centerOffsetPx + (followed.second - back.from.centerOffsetPx) * progress.toFloat())
    }

    private fun followedView(): Pair<Double, Float> {
        if (!isFollowing) return 0.0 to 0f
        val offsetShare = if (isNavigating) NAVIGATION_OFFSET_SHARE else 0f
        return shownMapHeading to heightPx * offsetShare
    }

    private fun returnProgress(): Double? {
        val back = returning ?: return null
        val time = min((SystemClock.uptimeMillis() - back.start).toDouble() / back.millis, 1.0)
        // Ease out, as the zoom and the panning.
        return 1 - (1 - time).pow(EASE_POWER)
    }

    private fun smoothsMovement(): Boolean = power.isVisible

    // The drawn position, heading and arrow go to the latest ones: at once, or gliding on a bright screen.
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
            shownBearing = bearing()
            shownLook = heading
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
        val glided = stepShown((now - lastStep) / MS_PER_S)
        lastStep = now
        // Both stepped every frame: the zoom and the slide go on together.
        val zoomedAndSlid = stepZoom(now) and stepSlide(now)
        val returned = (returnProgress() ?: 1.0) >= 1.0
        val shown = shownLat
        if (isFollowing && shown != null) {
            val center = followedCenter(shown, shownLon)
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

    private fun followedCenter(lat: Double, lon: Double): Pair<Double, Double> {
        val back = returning ?: return lat to lon
        val progress = returnProgress() ?: return lat to lon
        val from = back.from
        return (from.lat + (lat - from.lat) * progress) to (from.lon + (lon - from.lon) * progress)
    }

    // One step of the glide; true once the drawn values are at the latest ones.
    private fun stepShown(seconds: Double): Boolean {
        // The core's look and course glide between the compass's and the GPS's steps themselves: the map's turn follows
        // them by its steps of 5°, the triangle as they are.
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
        val bearing = bearing()
        if (bearing < 0 || shownBearing < 0) {
            shownBearing = bearing
        } else {
            val (arrow, arrowDone) = turn(shownBearing, bearing, turnShare)
            shownBearing = arrow
            done = done && arrowDone
        }
        shownLook = heading
        return done && headingDone && positionHeading.isSettled
    }

    // Ease out over the pan's time; true once the map is there.
    private fun stepSlide(now: Long): Boolean {
        val current = slide ?: return true
        val time = min((now - current.start) / SLIDE_MS, 1.0)
        val share = 1 - (1 - time).pow(EASE_POWER)
        lat = current.fromLat + (current.toLat - current.fromLat) * share
        lon = current.fromLon + (current.toLon - current.fromLon) * share
        if (time < 1) return false
        slide = null
        fit.slideEnded()
        return true
    }

    private fun animateZoom(target: Double) {
        zoomAnimation = ZoomAnimation(zoom, target, SystemClock.uptimeMillis())
        startAnimating()
    }

    // True once the zoom is there.
    private fun stepZoom(now: Long): Boolean {
        val animation = zoomAnimation ?: return true
        val progress = min((now - animation.start) / ZOOM_ANIMATION_MS, 1.0)
        zoom = animation.from + (animation.to - animation.from) * (1 - (1 - progress).pow(EASE_POWER))
        lastZoomChange = now
        if (progress < 1) return false
        zoomAnimation = null
        return true
    }

    private fun updateMapHeading(force: Boolean = false) {
        positionHeading.update()
        // North up, as asked or outside navigation; along the compass, as asked; navigating, the way the user goes,
        // held while standing (wearable::TurnMap).
        val turn =
            when {
                isNavigating -> if (isNorthUpNavigating) TURN_NORTH_UP else TURN_ALONG_WAY
                isHeadingUp -> TURN_ALONG_COMPASS
                else -> TURN_NORTH_UP
            }
        mapHeading = WearMapNative.nativeTurnMap(turn, mapHeading, bearing(), heading ?: -1.0, force)
        val isTurned = turn != TURN_NORTH_UP
        if (isTurned != isMapTurned) {
            isMapTurned = isTurned
            onButtonChanged?.invoke()
        }
    }

    // Where the user goes: the last trusted course, held while standing; on the route, along it, as the phone's arrow.
    // Negative before the first course.
    private fun bearing(): Double {
        val course = positionHeading.course ?: return -1.0
        return WearMapNative.nativeWayCourse(course, routeSnap?.course ?: -1.0)
    }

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
            val wasDark = isDarkMap
            applyStyle()
            if (wasDark != isDarkMap) onButtonChanged?.invoke()
        }
        if (isFollowing || followsFirst(isFirst)) {
            if (!isFollowing) isFollowing = true
            val speed = positionHeading.speed
            val autoZooms = settings.autoZoom && WearMapNative.nativeMayAutoZoom((now - zoomedAt) / MS_PER_S)
            if (isNavigating && autoZooms && speed >= 0) autoZoom(speed, zoom)?.let { zoom = it }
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
        if (plan.location == LocationAccuracy.OFF || !hasLocationAccess) {
            locationSource.stop()
            return
        }
        // Ten meters for a map looked at, the best for guidance. On a rest the core asks for coarse ones; here the GPS
        // looks now and then instead, not to miss the user leaving.
        locationSource.start(
            LocationSource.Request(
                isFine = isResting || plan.location != LocationAccuracy.COARSE,
                distanceMeters = if (isPositionAwaited) 0f else plan.distanceFilterMeters.toFloat(),
                intervalMs = if (isResting) REST_INTERVAL_MS else INTERVAL_MS,
            ),
            ::didUpdate,
        )
    }

    private fun updateCompass() {
        // Stopped, an old direction would point wrong: the triangle goes, the dot stays.
        if (compass.run(plan.compass && usesCompass && compass.isAvailable)) positionHeading.stopCompass()
    }

    // The scene of the camera now: the position over the map and the needle's north, as updateLayer.
    private fun publish() {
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
        renderer.setScene(
            MapScene(camera, positionMark(camera), moving, plan.drawsMap, plan.minFrameIntervalSeconds, pin),
        )
        onCameraMoved?.invoke()
    }

    // Off navigation, a route only planned, navigating and stopped: the dot and the triangle at its rim where the watch
    // looks by the compass; navigating while moving the arrow where the user goes, in place of the dot, without the
    // compass too (wearable::GetPositionMark, plan step 19).
    private fun positionMark(camera: MapCamera): PositionMark? {
        // Before the first fix of a recovered workout, its last journaled position, dimmed, as on watchOS (S11).
        val location =
            myLocation ?: return resumedAt?.let { (lat, lon) ->
                PositionMark(lat, lon, accuracyMeters = 0.0, isWayArrow = false, angle = null, isDimmed = true)
            }
        val shown = shownLat?.let { it to shownLon } ?: shownCoordinate() ?: return null
        val look = shownLook.takeIf { compass.isRunning } ?: -1.0
        val mark =
            WearMapNative.nativePositionMark(
                markTracker.isMoving && positionHeading.course != null,
                isNavigating,
                shownBearing,
                look,
            )
        val angle = mark[1]
        return PositionMark(
            lat = shown.first,
            lon = shown.second,
            accuracyMeters = location.accuracy.toDouble(),
            isWayArrow = mark[0] != 0.0,
            angle = if (angle >= 0) (angle - camera.heading).toFloat() else null,
            isDimmed = markTracker.isPositionLost,
        )
    }

    /** The running workout's moving and lost, null once it ends; its way of travel for the tracker too. */
    fun setWorkoutMark(mark: WorkoutMark?) {
        // The workout ended before a fix: its last journaled position is no longer the user's.
        if (mark == null) resumedAt = null
        markTracker.setWorkoutMark(mark)
        moveShown()
    }
}

// MapModel.swift, Constants.
private const val DEFAULT_ZOOM = 15.0
private const val MY_POSITION_ZOOM = 16.0
private const val NAVIGATION_ZOOM = 17.0
private const val NAVIGATION_OFFSET_SHARE = 0.15f
private const val AUTO_ZOOM_MAX = 17.0
private const val AUTO_ZOOM_MIN = 14.0
private const val AUTO_ZOOM_BASE_SPEED = 2.5
private const val AUTO_ZOOM_STEP = 0.25
private const val POSITION_SMOOTHING_S = 0.3
private const val TURN_SMOOTHING_S = 0.12
private const val SMOOTHING_MAX_JUMP_M = 300.0
private const val GLIDE_DONE_M = 0.3
private const val GLIDE_DONE_DEGREES = 0.5
private const val RETURN_SCREENS_PER_S = 7.0
private const val RETURN_MIN_S = 0.35
private const val RETURN_MAX_S = 1.5
private const val RETURN_DELAY_MS = 10_000L
private const val ZOOM_ANIMATION_MS = 300.0
private const val SLIDE_MS = 350.0
private const val EASE_POWER = 3.0

// Frames composed while dragging come at most every 1/15 s; the zoom settles after two of them.
private const val ZOOM_SETTLE_MS = 2 * 1000L / 15
private const val MS_PER_S = 1000.0
private const val FULL_TURN = 360.0

// How often the automatic appearance checks the sun.
private const val APPEARANCE_CHECK_MS = 60_000L

// Between positions; on a rest seldom (our choice: the user is back on the guidance some steps after it).
private const val INTERVAL_MS = 1000L
private const val REST_INTERVAL_MS = 15_000L

// wearable::MapTurn.
private const val TURN_NORTH_UP = 0
private const val TURN_ALONG_COMPASS = 1
private const val TURN_ALONG_WAY = 2

/** An angle turned by a share of the shortest way toward another; whether it is there. */
private fun turn(angle: Double, target: Double, share: Double): Pair<Double, Boolean> {
    val difference = MapCamera.angleDifference(angle, target)
    if (abs(difference) <= GLIDE_DONE_DEGREES) return target to true
    return (angle + difference * share).mod(FULL_TURN) to false
}

private fun metersBetween(lat1: Double, lon1: Double, lat2: Double, lon2: Double): Double {
    val result = FloatArray(1)
    Location.distanceBetween(lat1, lon1, lat2, lon2, result)
    return result[0].toDouble()
}

/** Moving and lost by a running workout's session (wearable::WorkoutSession::Snapshot), and its way of travel. */
internal data class WorkoutMark(val isMoving: Boolean, val isLost: Boolean, val isBicycle: Boolean)

// The light or dark style by the setting; automatic, dark while the sun is down at the user's place.
private fun MapSettings.isDark(location: Location?): Boolean = when (appearance) {
    Appearance.LIGHT -> false

    Appearance.DARK -> true

    Appearance.AUTO ->
        location != null &&
            WearMapNative.nativeIsNight(location.latitude, location.longitude)
}

private fun MapSettings.look(isDark: Boolean) = MapRenderer.Look(
    outdoors = outdoors,
    dark = isDark,
    hikingTrails = hikingTrails,
    cyclingTrails = cyclingTrails,
    terrain = terrain,
    largeFont = largeFont,
    imperialUnits = imperialUnits,
    namePlacement = namePlacement.ordinal,
)

// Navigating, the zoom by the speed: null while the current one is within a step of it, as the tiles are not redrawn
// at every speed change.
private fun autoZoom(speed: Double, zoom: Double): Double? {
    val target = AUTO_ZOOM_MAX - log2(max(speed, AUTO_ZOOM_BASE_SPEED) / AUTO_ZOOM_BASE_SPEED)
    val clamped = target.coerceIn(AUTO_ZOOM_MIN, AUTO_ZOOM_MAX)
    return if (abs(clamped - zoom) >= AUTO_ZOOM_STEP) (clamped / AUTO_ZOOM_STEP).roundToInt() * AUTO_ZOOM_STEP else null
}
