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

    /** The compass turns the position's arrow and, when asked, the map (the Compass setting). */
    var usesCompass = true
        private set

    /** Where the north is from the watch, degrees clockwise, for the needle of the position button. */
    var northOnScreen = 0.0
        private set

    // Navigation comes with step W3; until then the map is north up unless turned along the compass.
    private val isNavigating = false
    private val isNorthUpNavigating = false

    private var widthPx = 0
    private var heightPx = 0
    private var hasSavedCenter = false
    private var isDragging = false
    private var lastZoomChange = 0L

    private var myLocation: Location? = null
    private var heading: Double? = null
    private var headingAccuracy = 0.0
    private var derivedCourse: Double? = null
    private var derivedSpeed = -1.0
    private var derivedTime = 0L
    private var motionAnchor: Location? = null

    private var mapHeading = 0.0
    private var shownLat: Double? = null
    private var shownLon = 0.0
    private var shownMapHeading = 0.0
    private var shownBearing = -1.0
    private var returning: Returning? = null
    private var isAnimating = false
    private var lastStep = 0L
    private var zoomAnimation: ZoomAnimation? = null

    private var isVisible = false
    private var isAlwaysOn = false
    private var plan = PowerPlan()
    private var isLocationRunning = false
    private var isCompassRunning = false
    private var hasLocationAccess = false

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

    private data class PowerPlan(
        val location: Int = LOCATION_OFF,
        val distanceFilterMeters: Double = 0.0,
        val compass: Boolean = false,
        val headingFilterDegrees: Double = 0.0,
        val drawsMap: Boolean = true,
        val minFrameIntervalSeconds: Double = 0.0,
    )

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
        publish()
    }

    fun drag(dx: Float, dy: Float) {
        val tileSize = renderer.tileSizePx
        if (tileSize == 0) return
        isDragging = true
        slide = null
        isFollowing = false
        val moved = camera().dragged(dx, dy, tileSize)
        lat = moved.lat
        lon = moved.lon
        publish()
    }

    fun endDrag() {
        isDragging = false
        publish()
    }

    /** The crown sets the zoom at once, as the Digital Crown does. */
    fun zoomBy(delta: Double) {
        zoomAnimation = null
        zoom = (zoom + delta).coerceIn(MapCamera.MIN_ZOOM, MapCamera.MAX_ZOOM)
        lastZoomChange = SystemClock.uptimeMillis()
        publish()
        // When the crown stops, the frame is composed for the zoom it ended at.
        handler.removeCallbacks(settle)
        handler.postDelayed(settle, ZOOM_SETTLE_MS)
    }

    /** A double tap or the plus button: one level in, smoothly, as the phone's buttons zoom. */
    fun zoomIn() {
        val from = zoomAnimation?.to ?: zoom
        animateZoom(min(from.roundToInt() + 1.0, MapCamera.MAX_ZOOM))
    }

    /** The minus button: one level out, smoothly. */
    fun zoomOut() {
        val from = zoomAnimation?.to ?: zoom
        animateZoom(max(from.roundToInt() - 1.0, MapCamera.MIN_ZOOM))
    }

    /** The position button: back to the position, then the map along the compass and back north up. */
    fun tapPositionButton() {
        if (!isFollowing || !usesCompass) {
            showMyPosition()
            return
        }
        isHeadingUp = !isHeadingUp
        updateMapHeading(force = true)
        moveShown()
        onButtonChanged?.invoke()
    }

    fun setLocationAccess(granted: Boolean) {
        hasLocationAccess = granted
        updatePower()
    }

    /** The screen is bright, dimmed with the wrist down (Always On), or the app is in the background. */
    fun setScreen(visible: Boolean, alwaysOn: Boolean) {
        if (isVisible == visible && isAlwaysOn == alwaysOn) return
        isVisible = visible
        isAlwaysOn = alwaysOn
        // Gliding only on a bright screen: dimmed, the latest at once.
        moveShown()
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

    /** A found place in the middle, zoomed in to the position's zoom at least, as MapModel.show on watchOS. */
    fun show(lat: Double, lon: Double) {
        isFollowing = false
        slide = null
        this.lat = lat
        this.lon = lon
        zoom = max(zoom, MY_POSITION_ZOOM)
        publish()
    }

    /**
     * The whole line on the screen, as MapModel.show(latLons) on watchOS: its middle in the middle and zoomed to fit
     * the square inside the round screen. `latLons` are latitude and longitude pairs.
     */
    fun showAll(latLons: FloatArray) {
        val tileSize = renderer.tileSizePx
        if (latLons.size < 2 || tileSize == 0 || widthPx == 0) return
        var minLat = Double.MAX_VALUE
        var maxLat = -Double.MAX_VALUE
        var minLon = Double.MAX_VALUE
        var maxLon = -Double.MAX_VALUE
        for (i in latLons.indices step 2) {
            minLat = min(minLat, latLons[i].toDouble())
            maxLat = max(maxLat, latLons[i].toDouble())
            minLon = min(minLon, latLons[i + 1].toDouble())
            maxLon = max(maxLon, latLons[i + 1].toDouble())
        }
        isFollowing = false
        slide = null
        lat = MapCamera.yToLat((MapCamera.latToY(minLat) + MapCamera.latToY(maxLat)) / 2)
        lon = (minLon + maxLon) / 2
        val side = min(widthPx, heightPx) * FIT_SHARE
        val pxPerUnit =
            min(
                side / max(maxLon - minLon, FIT_MIN_SPAN),
                side / max(MapCamera.latToY(maxLat) - MapCamera.latToY(minLat), FIT_MIN_SPAN),
            )
        zoom = log2(pxPerUnit / MapCamera.pxPerUnit(tileSize, 0.0)).coerceIn(MapCamera.MIN_ZOOM, MY_POSITION_ZOOM)
        // Above the bar under it.
        val shift = heightPx * FIT_SHIFT_SHARE / MapCamera.pxPerUnit(tileSize, zoom)
        lat = MapCamera.yToLat(MapCamera.latToY(lat) - shift)
        publish()
    }

    /** The map moves to the point, as MapModel.slide on watchOS: the selected place in the middle. */
    fun slideTo(lat: Double, lon: Double) {
        isFollowing = false
        slide = Slide(this.lat, this.lon, lat, lon, SystemClock.uptimeMillis())
        startAnimating()
    }

    fun camera(): MapCamera {
        val view = navigationView()
        return MapCamera(lat, lon, zoom, view.first, view.second)
    }

    /** Back to the position, the map following it: gliding there on a bright screen, as the phone's camera. */
    fun showMyPosition() {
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

    // The latitude and longitude of the arrow; until W3 the position itself, not moved onto a route.
    private fun shownCoordinate(): Pair<Double, Double>? = myLocation?.let { it.latitude to it.longitude }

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

    private fun smoothsMovement(): Boolean = isVisible && !isAlwaysOn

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

    // Where the arrow points, as on the phone: the course when moving, the compass otherwise; negative if neither.
    private fun bearing(): Double = movingCourse() ?: heading ?: -1.0

    private fun movingCourse(): Double? {
        val location = myLocation ?: return null
        if (location.hasBearing() && location.hasSpeed() && location.speed >= MIN_COURSE_SPEED) {
            return location.bearing.toDouble()
        }
        val course = derivedCourse ?: return null
        return if (location.elapsedRealtimeMillis() - derivedTime < DERIVED_MOTION_LIFETIME_MS) course else null
    }

    private fun speed(): Double {
        val location = myLocation ?: return -1.0
        if (location.hasSpeed()) return location.speed.toDouble()
        val fresh = location.elapsedRealtimeMillis() - derivedTime < DERIVED_MOTION_LIFETIME_MS
        return if (derivedCourse != null && fresh) derivedSpeed else -1.0
    }

    // The course and speed from the last positions when the watch gives none: the arrow points the way walked.
    private fun updateDerivedMotion(location: Location) {
        if (location.hasBearing() && location.hasSpeed()) {
            derivedCourse = null
            motionAnchor = location
            return
        }
        val anchor = motionAnchor
        if (anchor == null) {
            motionAnchor = location
            return
        }
        val meters = location.distanceTo(anchor).toDouble()
        val seconds = (location.elapsedRealtimeMillis() - anchor.elapsedRealtimeMillis()) / MS_PER_S
        // Beyond the positions' noise (our choice: their accuracy, at least ten meters).
        if (meters < max(MIN_DERIVED_METERS, location.accuracy.toDouble()) || seconds <= 0) {
            if (seconds * MS_PER_S > DERIVED_MOTION_LIFETIME_MS) motionAnchor = location
            return
        }
        val speed = meters / seconds
        if (speed >= MIN_COURSE_SPEED) {
            derivedCourse = anchor.bearingTo(location).toDouble().mod(FULL_TURN)
            derivedSpeed = speed
            derivedTime = location.elapsedRealtimeMillis()
        } else {
            derivedCourse = null
        }
        motionAnchor = location
    }

    private fun didUpdate(location: Location) {
        val isFirst = myLocation == null
        updateDerivedMotion(location)
        myLocation = location
        updateMapHeading()
        val now = SystemClock.uptimeMillis()
        if (settings.appearance == Appearance.AUTO && (isFirst || now - lastAppearanceCheck > APPEARANCE_CHECK_MS)) {
            lastAppearanceCheck = now
            val wasDark = isDarkMap
            applyStyle()
            if (wasDark != isDarkMap) onButtonChanged?.invoke()
        }
        if (isFollowing || (isFirst && !hasSavedCenter)) {
            if (!isFollowing) isFollowing = true
            if (isNavigating && speed() >= 0) {
                val target = AUTO_ZOOM_MAX - log2(max(speed(), AUTO_ZOOM_BASE_SPEED) / AUTO_ZOOM_BASE_SPEED)
                val clamped = target.coerceIn(AUTO_ZOOM_MIN, AUTO_ZOOM_MAX)
                // Steps of a quarter level, not to redraw the tiles at every speed change.
                if (abs(clamped - zoom) >=
                    AUTO_ZOOM_STEP
                ) {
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
        // The rotation vector's estimated accuracy in radians, when the sensor gives it.
        val accuracy = event.values.getOrNull(ROTATION_ACCURACY_INDEX)?.toDouble() ?: -1.0
        headingAccuracy = if (accuracy >= 0) Math.toDegrees(accuracy) else BEAM_MAX_HALF_WIDTH
        updateMapHeading()
        moveShown()
    }

    // The sensors follow what the user sees and does: no positions or compass with the wrist down unless guiding
    // or recording, no compass off the map, no map in Always On.
    private fun updatePower() {
        val power = context.getSystemService(PowerManager::class.java)
        val values =
            WearMapNative.nativePowerPlan(
                isVisible = isVisible,
                isAlwaysOn = isAlwaysOn,
                isMapShown = true,
                isActive = false,
                isStationary = false,
                isLowPower = power?.isPowerSaveMode == true,
                thermal = thermal(power),
                gpsMode = 0,
            )
        plan =
            PowerPlan(
                location = values[0].toInt(),
                distanceFilterMeters = values[1],
                compass = values[3] != 0.0,
                headingFilterDegrees = values[4],
                drawsMap = values[5] != 0.0,
                minFrameIntervalSeconds = values[6],
            )
        updateLocation()
        updateCompass()
        publish()
    }

    private fun updateLocation() {
        if (plan.location == LOCATION_OFF || !hasLocationAccess) {
            if (isLocationRunning) locationSource.stop()
            isLocationRunning = false
            return
        }
        // Ten meters for a map looked at, the best for guidance; hundreds of meters to tell a rest is over.
        locationSource.start(plan.location != LOCATION_COARSE, plan.distanceFilterMeters.toFloat(), ::didUpdate)
        isLocationRunning = true
    }

    private fun updateCompass() {
        val wants = plan.compass && usesCompass && rotationSensor != null
        if (wants && !isCompassRunning) {
            sensors?.registerListener(compassListener, rotationSensor, SensorManager.SENSOR_DELAY_UI)
            isCompassRunning = true
        } else if (!wants && isCompassRunning) {
            sensors?.unregisterListener(compassListener)
            isCompassRunning = false
            // An old direction would point wrong: the arrow follows the course, or becomes a dot.
            heading = null
        }
    }

    private fun thermal(power: PowerManager?): Int = when (
        power?.currentThermalStatus
            ?: PowerManager.THERMAL_STATUS_NONE
    ) {
        PowerManager.THERMAL_STATUS_NONE, PowerManager.THERMAL_STATUS_LIGHT -> THERMAL_NOMINAL
        PowerManager.THERMAL_STATUS_MODERATE -> THERMAL_FAIR
        PowerManager.THERMAL_STATUS_SEVERE -> THERMAL_SERIOUS
        else -> THERMAL_CRITICAL
    }

    // The scene of the camera now: the position over the map and the needle's north, as updateLayer.
    private fun publish() {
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

    // Outside navigation with the compass, as Google Maps shows it: a dot with the beam where the watch looks, also
    // walking (the user's choice: the watch is held toward the way, so the beam shows it without a second
    // direction). Navigating, or without the compass, the arrow of the way, with the beam under it when navigating.
    private fun positionMark(camera: MapCamera): PositionMark? {
        val location = myLocation ?: return null
        val shown = shownLat?.let { it to shownLon } ?: shownCoordinate() ?: return null
        val compass = heading.takeIf { isCompassRunning }
        val dot = (compass != null && !isNavigating) || shownBearing < 0
        return PositionMark(
            lat = shown.first,
            lon = shown.second,
            accuracyMeters = location.accuracy.toDouble(),
            arrowAngle = if (dot) null else (shownBearing - camera.heading).toFloat(),
            beamAngle = compass?.let { (it - camera.heading).toFloat() },
            beamHalfWidth = headingAccuracy.coerceIn(BEAM_MIN_HALF_WIDTH, BEAM_MAX_HALF_WIDTH).toFloat(),
        )
    }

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
        const val MIN_COURSE_SPEED = 0.7f
        const val MIN_DERIVED_METERS = 10.0
        const val DERIVED_MOTION_LIFETIME_MS = 20_000L
        const val POSITION_SMOOTHING_S = 0.3
        const val TURN_SMOOTHING_S = 0.12
        const val SMOOTHING_MAX_JUMP_M = 300.0
        const val GLIDE_DONE_M = 0.3
        const val GLIDE_DONE_DEGREES = 0.5
        const val BEAM_MIN_HALF_WIDTH = 20.0
        const val BEAM_MAX_HALF_WIDTH = 50.0
        const val RETURN_SCREENS_PER_S = 7.0
        const val RETURN_MIN_S = 0.35
        const val RETURN_MAX_S = 1.5
        const val MIN_HEADING_CHANGE = 5.0
        const val ZOOM_ANIMATION_MS = 300.0
        const val SLIDE_MS = 350.0

        // The square inside the round screen, a little inside it; a line shorter than about 10 m is not zoomed past
        // the position's zoom.
        const val FIT_SHARE = 0.52
        const val FIT_SHIFT_SHARE = 0.08
        const val FIT_MIN_SPAN = 1e-4
        const val EASE_POWER = 3.0

        // Frames composed while dragging come at most every 1/15 s; the zoom settles after two of them.
        const val ZOOM_SETTLE_MS = 2 * 1000L / 15
        const val MS_PER_S = 1000.0
        const val FULL_TURN = 360.0

        // How often the automatic appearance checks the sun.
        const val APPEARANCE_CHECK_MS = 60_000L

        // wearable::LocationAccuracy and wearable::Thermal.
        const val LOCATION_OFF = 0
        const val LOCATION_COARSE = 1
        const val THERMAL_NOMINAL = 0
        const val THERMAL_FAIR = 1
        const val THERMAL_SERIOUS = 2
        const val THERMAL_CRITICAL = 3

        const val MATRIX_SIZE = 9
        const val ORIENTATION_SIZE = 3
        const val ROTATION_ACCURACY_INDEX = 4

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

private fun Location.elapsedRealtimeMillis(): Long = elapsedRealtimeNanos / 1_000_000L
