package app.organicmaps.wear.map

import android.content.Context
import android.hardware.GeomagneticField
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.location.Location
import android.os.PowerManager
import android.os.SystemClock
import android.view.Choreographer
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.core.motionCode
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
    private var controls = FloatArray(0)
    private var freeArea = FloatArray(FREE_AREA_SIZE)
    private var pxPerDp = 1f
    private var isRoundScreen = true

    // The area last shown whole (south, west, north, east) until the map is moved or zoomed: shown again when the
    // controls change right after, never later.
    private var fitted: DoubleArray? = null
    private var fittedEnds = DoubleArray(0)
    private var fittedAt = 0L
    private var isFitPending = false
    private var hasControls = false
    private var focus: Pair<Double, Double>? = null
    private var focusAt = 0L
    private var hasSavedCenter = false
    private var isDragging = false
    private var lastZoomChange = 0L

    private var myLocation: Location? = null

    /** A position or a saved camera placed the map: before, its default spot is not worth keeping (F11). */
    val isCameraPlaced: Boolean get() = hasSavedCenter || myLocation != null

    /** The user's last position. */
    val lastLocation: Location? get() = myLocation
    private var heading: Double? = null
    private val motion = Motion()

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
            WearMapNative.nativeTrackerMotion(tracker, motionCode(isStill))
            updateTracker()
            onMotion?.invoke(isStill)
        }) { updatePower() }
    private var isCompassRunning = false
    var hasLocationAccess = false
        private set

    private val choreographer = Choreographer.getInstance()
    private val sensors = context.getSystemService(SensorManager::class.java)
    private val rotationSensor: Sensor? = sensors?.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR)
    private val rotationMatrix = FloatArray(MATRIX_SIZE)
    private val orientation = FloatArray(ORIENTATION_SIZE)

    private val compassListener =
        object : SensorEventListener {
            override fun onSensorChanged(event: SensorEvent) = didUpdateCompass(event)

            override fun onAccuracyChanged(sensor: Sensor, accuracy: Int) = Unit
        }

    private val animationStep = Choreographer.FrameCallback { step() }
    private val settle = Runnable { publish() }
    private val returnToPosition = Runnable { if (isNavigating && !isFollowing) showMyPosition() }

    // Moving and lost for the position's mark, by the workout's own stop (wearable::PositionTracker): before a workout
    // runs; while it does, its session's (review 2 R3-9).
    private val tracker = WearMapNative.nativeTrackerCreate()
    private var workoutMark: WorkoutMark? = null
    private var isPositionLost = false
    private val trackerCheck =
        Runnable {
            updateTracker()
            moveShown()
        }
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
        val location = myLocation
        isDarkMap =
            when (settings.appearance) {
                Appearance.LIGHT -> false

                Appearance.DARK -> true

                Appearance.AUTO ->
                    location != null &&
                        WearMapNative.nativeIsNight(location.latitude, location.longitude)
            }
        renderer.setLook(
            MapRenderer.Look(
                outdoors = settings.outdoors,
                dark = isDarkMap,
                hikingTrails = settings.hikingTrails,
                cyclingTrails = settings.cyclingTrails,
                subway = settings.subway,
                terrain = settings.terrain,
                largeFont = settings.largeFont,
                buildings3d = settings.buildings3d,
                transliteration = settings.transliteration,
                imperialUnits = settings.imperialUnits,
                namePlacement = settings.namePlacement.ordinal,
            ),
        )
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
        updateFreeArea()
        if (isFitPending) fit()
        publish()
    }

    fun drag(dx: Float, dy: Float) {
        val tileSize = renderer.tileSizePx
        if (tileSize == 0) return
        isDragging = true
        slide = null
        fitted = null
        isFitPending = false
        focus = null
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

    // While navigating the map comes back, as the phone's after 20 s; sooner on a watch, glanced at.
    private fun returnLater() {
        handler.removeCallbacks(returnToPosition)
        if (isNavigating) handler.postDelayed(returnToPosition, RETURN_DELAY_MS)
    }

    /** The crown sets the zoom at once, as the Digital Crown does. */
    fun zoomBy(delta: Double) {
        zoomAnimation = null
        fitted = null
        isFitPending = false
        focus = null
        zoom = (zoom + delta).coerceIn(MapCamera.MIN_ZOOM, MapCamera.MAX_ZOOM)
        lastZoomChange = SystemClock.uptimeMillis()
        publish()
        // When the crown stops, the frame is composed for the zoom it ended at.
        handler.removeCallbacks(settle)
        handler.postDelayed(settle, ZOOM_SETTLE_MS)
    }

    /** A double tap or the plus button: one level in, smoothly, as the phone's buttons zoom. */
    fun zoomIn() {
        fitted = null
        isFitPending = false
        focus = null
        val from = zoomAnimation?.to ?: zoom
        animateZoom(min(from.roundToInt() + 1.0, MapCamera.MAX_ZOOM))
    }

    /** The minus button: one level out, smoothly. */
    fun zoomOut() {
        fitted = null
        isFitPending = false
        focus = null
        val from = zoomAnimation?.to ?: zoom
        animateZoom(max(from.roundToInt() - 1.0, MapCamera.MIN_ZOOM))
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
        WearMapNative.nativeTrackerBicycle(tracker, isBicycle)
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
        updateTracker()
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
        fitted = null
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
        var south = Double.MAX_VALUE
        var north = -Double.MAX_VALUE
        var west = Double.MAX_VALUE
        var east = -Double.MAX_VALUE
        for (i in latLons.indices step 2) {
            south = min(south, latLons[i].toDouble())
            north = max(north, latLons[i].toDouble())
            west = min(west, latLons[i + 1].toDouble())
            east = max(east, latLons[i + 1].toDouble())
        }
        isFollowing = false
        slide = null
        fitted = doubleArrayOf(south, west, north, east)
        fittedAt = SystemClock.uptimeMillis()
        focus = null
        fittedEnds = ends
        isFitPending = true
        fit()
    }

    /**
     * Before the map has its size and tiles and the controls have been laid out, the fit waits and is made once they
     * are (review 6 P1-9); the second within which the controls fit it again starts then.
     */
    private fun fit() {
        val area = fitted ?: return
        val tileSize = renderer.tileSizePx
        if (tileSize == 0 || widthPx == 0 || !hasControls) return
        if (isFitPending) {
            isFitPending = false
            fittedAt = SystemClock.uptimeMillis()
        }
        val camera =
            WearMapNative.nativeFitOnScreen(
                area[0],
                area[1],
                area[2],
                area[3],
                fittedEnds,
                controls,
                freeArea,
                widthPx,
                heightPx,
                isRoundScreen,
                pxPerDp,
                tileSize,
            )
        lat = camera[0]
        lon = camera[1]
        zoom = camera[2].coerceIn(MapCamera.MIN_ZOOM, MapCamera.MAX_ZOOM)
        publish()
    }

    /**
     * The frames of what lies over the map, as Compose lays them out: fours of left, top, right, bottom in pixels. What
     * must stay seen keeps clear of them (wearable::screen::Screen).
     */
    fun setControls(frames: FloatArray, pxPerDp: Float, isRound: Boolean) {
        val isFirst = !hasControls
        hasControls = true
        if (!isFirst && frames.contentEquals(controls) && pxPerDp == this.pxPerDp && isRound == isRoundScreen) return
        controls = frames
        this.pxPerDp = pxPerDp
        isRoundScreen = isRound
        updateFreeArea()
        // Only right after the view was shown (wearable::screen::FollowsControls): later the map stays where it is. A
        // layout still going on gets its time: the second starts again.
        if (fitted != null && isFitPending) {
            fit()
        } else if (fitted != null && followsControls(fittedAt)) {
            fittedAt = SystemClock.uptimeMillis()
            fit()
        } else if (focus != null && followsControls(focusAt)) {
            keepFocusClear()
        }
    }

    /** The selected place or the pin, until the user moves the map: clear of the controls that come with it. */
    fun setFocus(point: Pair<Double, Double>?) {
        focus = point
        focusAt = SystemClock.uptimeMillis()
        if (point != null) fitted = null
        keepFocusClear()
    }

    // The search of the free area is long: done when the controls or the screen change, not at each fit.
    private fun updateFreeArea() {
        if (widthPx > 0) freeArea = WearMapNative.nativeFreeArea(controls, widthPx, heightPx, isRoundScreen, pxPerDp)
    }

    private fun followsControls(shownAt: Long) =
        WearMapNative.nativeFollowsControls((SystemClock.uptimeMillis() - shownAt) / MS_PER_S)

    // The focus comes into the free area when it is not there, the map sliding to it.
    private fun keepFocusClear() {
        val (focusLat, focusLon) = focus ?: return
        val tileSize = renderer.tileSizePx
        if (tileSize == 0 || widthPx == 0 || slide != null || isDragging) return
        val camera = camera()
        val point = camera.toScreen(focusLat, focusLon, widthPx, heightPx, tileSize)
        val move =
            WearMapNative.nativeMoveClear(
                point[0],
                point[1],
                controls,
                freeArea,
                widthPx,
                heightPx,
                isRoundScreen,
                pxPerDp,
            )
        if (move[0] == 0f && move[1] == 0f) return
        val center = camera.fromScreen(widthPx / 2f - move[0], heightPx / 2f - move[1], widthPx, heightPx, tileSize)
        slideTo(center[0], center[1])
    }

    /** The map moves to the point, as MapModel.slide on watchOS: the selected place in the middle. */
    fun slideTo(lat: Double, lon: Double) {
        fitted = null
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
        fitted = null
        isFitPending = false
        focus = null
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
        // The compass tells turns of a few degrees: the triangle glides between them, following the wrist.
        val look = heading
        val currentLook = shownLook
        if (look != null && currentLook != null) {
            val (lookNow, lookDone) = turn(currentLook, look, turnShare)
            shownLook = lookNow
            done = done && lookDone
        } else {
            shownLook = look
        }
        return done && headingDone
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
        // The card that came meanwhile may cover where it ended: only right after the selection.
        if (focus != null && followsControls(focusAt)) keepFocusClear()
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
        // North up, as asked or outside navigation: the map turns there and is not redrawn by the wrist's turns.
        if (if (isNavigating) isNorthUpNavigating else !isHeadingUp) {
            mapHeading = 0.0
            return
        }
        // Along the compass, as asked; navigating, the way the user goes.
        val target = if (isHeadingUp && !isNavigating) heading ?: bearing() else bearing()
        if (target < 0) return
        if (force || abs(MapCamera.angleDifference(mapHeading, target)) >= MIN_HEADING_CHANGE) mapHeading = target
    }

    // Where the map turns along the way: the way while moving, the compass otherwise; negative if neither. On the
    // route, along it, as the phone's arrow.
    private fun bearing(): Double {
        val moving = motion.course(myLocation) ?: return heading ?: -1.0
        return WearMapNative.nativeWayCourse(moving, routeSnap?.course ?: -1.0)
    }

    private fun didUpdate(location: Location) {
        rest.onPosition(location)
        // On a rest the positions only tell when the user leaves: drifting, they would move the guidance off the way.
        if (isResting) return
        val isFirst = myLocation == null
        motion.update(location)
        WearMapNative.nativeTrackerFix(
            tracker,
            location.latitude,
            location.longitude,
            location.elapsedRealtimeNanos / NS_PER_S,
            if (location.hasAccuracy()) location.accuracy.toDouble() else Double.NaN,
            if (location.hasSpeed()) location.speed.toDouble() else Double.NaN,
            if (location.hasSpeedAccuracy()) location.speedAccuracyMetersPerSecond.toDouble() else Double.NaN,
        )
        myLocation = location
        updateTracker()
        updateMapHeading()
        onLocation?.invoke(location)
        val now = SystemClock.uptimeMillis()
        if (settings.appearance == Appearance.AUTO && (isFirst || now - lastAppearanceCheck > APPEARANCE_CHECK_MS)) {
            lastAppearanceCheck = now
            val wasDark = isDarkMap
            applyStyle()
            if (wasDark != isDarkMap) onButtonChanged?.invoke()
        }
        if (isFollowing || (isFirst && !hasSavedCenter)) {
            if (!isFollowing) isFollowing = true
            val speed = motion.speed(location)
            if (isNavigating && settings.autoZoom && speed >= 0) {
                val target = AUTO_ZOOM_MAX - log2(max(speed, AUTO_ZOOM_BASE_SPEED) / AUTO_ZOOM_BASE_SPEED)
                val clamped = target.coerceIn(AUTO_ZOOM_MIN, AUTO_ZOOM_MAX)
                // Steps of a quarter level, not to redraw the tiles at every speed change.
                if (abs(clamped - zoom) >= AUTO_ZOOM_STEP) {
                    zoom = (clamped / AUTO_ZOOM_STEP).roundToInt() * AUTO_ZOOM_STEP
                }
            }
        }
        moveShown()
    }

    private fun didUpdateCompass(event: SensorEvent) {
        if (!isCompassRunning) return
        SensorManager.getRotationMatrixFromVector(rotationMatrix, event.values)
        SensorManager.getOrientation(rotationMatrix, orientation)
        var degrees = Math.toDegrees(orientation[0].toDouble())
        // True north, as the watchOS app takes trueHeading.
        myLocation?.let {
            val field = GeomagneticField(it.latitude.toFloat(), it.longitude.toFloat(), it.altitude.toFloat(), it.time)
            degrees += field.declination
        }
        degrees = degrees.mod(FULL_TURN)
        val previous = heading
        if (previous != null && abs(MapCamera.angleDifference(previous, degrees)) < plan.headingFilterDegrees) return
        heading = degrees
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
        updateLocation()
        updateCompass()
        publish()
        if (plan != old) {
            WearMapNative.nativeTrackerPlan(tracker, plan.distanceFilterMeters, isGpsResting, trackerNow())
            updateTracker()
            onPlanChanged?.invoke()
        }
    }

    // Not with the map looked at: raising the wrist after a rest, the user wants to see the first steps.
    private val isResting: Boolean get() = rest.isResting && !power.isVisible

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
                distanceMeters = plan.distanceFilterMeters.toFloat(),
                intervalMs = if (isResting) REST_INTERVAL_MS else INTERVAL_MS,
            ),
            ::didUpdate,
        )
    }

    private fun updateCompass() {
        val wants = plan.compass && usesCompass && rotationSensor != null
        if (wants && !isCompassRunning) {
            sensors?.registerListener(compassListener, rotationSensor, SensorManager.SENSOR_DELAY_UI)
            isCompassRunning = true
        } else if (!wants && isCompassRunning) {
            sensors?.unregisterListener(compassListener)
            isCompassRunning = false
            // An old direction would point wrong: the triangle goes, the dot stays.
            heading = null
        }
    }

    // The scene of the camera now: the position over the map and the needle's north, as updateLayer.
    private fun publish() {
        // The tiles' size comes with the renderer: an area asked for before it is shown now.
        if (isFitPending) fit()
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
        val location = myLocation ?: return null
        val shown = shownLat?.let { it to shownLon } ?: shownCoordinate() ?: return null
        val look = shownLook.takeIf { isCompassRunning } ?: -1.0
        val mark =
            WearMapNative.nativePositionMark(motion.course(location) != null, isNavigating, shownBearing, look)
        val angle = mark[1]
        return PositionMark(
            lat = shown.first,
            lon = shown.second,
            accuracyMeters = location.accuracy.toDouble(),
            isWayArrow = mark[0] != 0.0,
            angle = if (angle >= 0) (angle - camera.heading).toFloat() else null,
            isDimmed = isPositionLost,
        )
    }

    /** The running workout's moving and lost, null once it ends; its way of travel for the tracker too. */
    fun setWorkoutMark(mark: WorkoutMark?) {
        workoutMark = mark
        mark?.let { WearMapNative.nativeTrackerBicycle(tracker, it.isBicycle) }
        updateTracker()
        moveShown()
    }

    // Moving and lost now, by the core; checked again when they change without a position. Times of the clock that
    // counts in sleep, as the positions'.
    private fun updateTracker() {
        val state = WearMapNative.nativeTrackerState(tracker, trackerNow())
        val wasMoving = motion.isMoving
        val mark = workoutMark
        motion.isMoving = mark?.isMoving ?: (state[0] != 0.0)
        isPositionLost = mark?.isLost ?: (state[1] != 0.0)
        if (motion.isMoving != wasMoving) updateMapHeading()
        handler.removeCallbacks(trackerCheck)
        val next = state[2]
        if (!next.isNaN()) {
            handler.postDelayed(trackerCheck, ((next - trackerNow()).coerceAtLeast(0.0) * MS_PER_S).toLong() + 50)
        }
    }

    private fun trackerNow(): Double = SystemClock.elapsedRealtimeNanos() / NS_PER_S

    private companion object {
        // MapModel.swift, Constants.
        const val DEFAULT_ZOOM = 15.0
        const val MY_POSITION_ZOOM = 16.0
        const val NAVIGATION_ZOOM = 17.0
        const val NAVIGATION_OFFSET_SHARE = 0.15f
        const val AUTO_ZOOM_MAX = 17.0
        const val AUTO_ZOOM_MIN = 14.0
        const val AUTO_ZOOM_BASE_SPEED = 2.5
        const val AUTO_ZOOM_STEP = 0.25
        const val POSITION_SMOOTHING_S = 0.3
        const val TURN_SMOOTHING_S = 0.12
        const val SMOOTHING_MAX_JUMP_M = 300.0
        const val GLIDE_DONE_M = 0.3
        const val GLIDE_DONE_DEGREES = 0.5
        const val RETURN_SCREENS_PER_S = 7.0
        const val RETURN_MIN_S = 0.35
        const val RETURN_MAX_S = 1.5
        const val MIN_HEADING_CHANGE = 5.0
        const val RETURN_DELAY_MS = 10_000L
        const val ZOOM_ANIMATION_MS = 300.0
        const val SLIDE_MS = 350.0
        const val FREE_AREA_SIZE = 4
        const val EASE_POWER = 3.0

        // Frames composed while dragging come at most every 1/15 s; the zoom settles after two of them.
        const val ZOOM_SETTLE_MS = 2 * 1000L / 15
        const val MS_PER_S = 1000.0
        const val NS_PER_S = 1e9
        const val FULL_TURN = 360.0

        // How often the automatic appearance checks the sun.
        const val APPEARANCE_CHECK_MS = 60_000L

        // Between positions; on a rest seldom (our choice: the user is back on the guidance some steps after it).
        const val INTERVAL_MS = 1000L
        const val REST_INTERVAL_MS = 15_000L

        const val MATRIX_SIZE = 9
        const val ORIENTATION_SIZE = 3

        /** An angle turned by a share of the shortest way toward another; whether it is there. */
        fun turn(angle: Double, target: Double, share: Double): Pair<Double, Boolean> {
            val difference = MapCamera.angleDifference(angle, target)
            if (abs(difference) <= GLIDE_DONE_DEGREES) return target to true
            return (angle + difference * share).mod(FULL_TURN) to false
        }

        fun metersBetween(lat1: Double, lon1: Double, lat2: Double, lon2: Double): Double {
            val result = FloatArray(1)
            Location.distanceBetween(lat1, lon1, lat2, lon2, result)
            return result[0].toDouble()
        }
    }
}

/** Moving and lost by a running workout's session (wearable::WorkoutSession::Snapshot), and its way of travel. */
internal data class WorkoutMark(val isMoving: Boolean, val isLost: Boolean, val isBicycle: Boolean)
