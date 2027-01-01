package app.organicmaps.wear

import android.Manifest
import android.content.BroadcastReceiver
import android.content.ComponentCallbacks2
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.location.LocationManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.util.Log
import android.view.KeyEvent
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.content.edit
import androidx.core.view.doOnPreDraw
import androidx.lifecycle.Lifecycle
import androidx.wear.ambient.AmbientLifecycleObserver
import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.route.LocationLack
import app.organicmaps.wear.route.NavigationService
import app.organicmaps.wear.ui.Ambient
import app.organicmaps.wear.ui.WearApp

/**
 * The watch's own map, drawn by the watch's core from the maps on the watch, with the user's position, its menu, layers
 * and settings, as on watchOS. When the phone navigates as the app opens, its navigation screen comes first, as before
 * the map existed.
 */
class MapActivity : ComponentActivity() {
    private lateinit var session: AppSession
    private var hasAnsweredSensors = false

    // The settings were opened for the location.
    private var isInLocationSettings = false

    private val locationSwitch =
        object : BroadcastReceiver() {
            override fun onReceive(context: Context, intent: Intent) = updateLocationAccess()
        }

    private val locationAccess =
        registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
            // Asked by the system: as on watchOS, a refusal is not asked about again by the app's note.
            prefs().edit().putBoolean(KEY_LOCATION_ANSWERED, true).apply()
            updateLocationAccess()
            // Refused: what asked for it does not wait for a later grant in the settings.
            if (!hasLocationAccess()) session.state.locationAnswered(false)
            // Given, but switched off for the whole watch: still no positions.
            if (session.state.locationLack == LocationLack.SWITCHED_OFF) session.state.isAskingLocation = true
        }

    private val sensorsAccess =
        registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
            prefs().edit().putBoolean(KEY_SENSORS_ANSWERED, true).apply()
            session.didAllowSensors()
            if (!askNotifications()) session.accessAnswered()
        }

    // Granted or not, the navigation goes on; without it the watch face does not lead back to it.
    private val notificationAccess =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) {
            session.accessAnswered()
            session.updatePhoneTask()
        }

    private val ambient =
        object : AmbientLifecycleObserver.AmbientLifecycleCallback {
            override fun onEnterAmbient(ambientDetails: AmbientLifecycleObserver.AmbientDetails) {
                session.state.ambient = Ambient(movesPixels = ambientDetails.burnInProtectionRequired)
                session.phoneRoute.isDimmed = true
                session.model.setScreen(visible = false, alwaysOn = true)
            }

            override fun onUpdateAmbient() {
                session.state.ambient = session.state.ambient?.next()
            }

            override fun onExitAmbient() {
                session.state.ambient = null
                session.phoneRoute.isDimmed = false
                session.model.setScreen(visible = true, alwaysOn = false)
            }
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val isNew = AppSession.current == null
        session = AppSession.get(this, intent.getBooleanExtra(EXTRA_PLATFORM_GPS, false))
        session.askLocation = ::askLocation
        session.onNavigationStarted = ::workoutStarted
        session.onPhoneTask = ::phoneTaskShown
        session.state.askSensors = ::askSensors
        session.state.onSensorsAnswer = { allow ->
            hasAnsweredSensors = true
            if (allow) {
                sensorsAccess.launch(session.sensors.missingAccess.toTypedArray())
            } else if (!askNotifications()) {
                session.accessAnswered()
            }
        }
        session.downloads.observe(this)
        lifecycle.addObserver(AmbientLifecycleObserver(this, ambient))
        val hasCamera = isNew && restoreCamera()

        if (hasLocationAccess()) {
            session.model.setLocationAccess(true)
        } else if (!prefs().getBoolean(KEY_LOCATION_ANSWERED, false)) {
            session.state.isAskingLocation = true
        }
        // Laying out the first screen takes as long as the tiles of its map. Not under a question over the whole of it.
        if (hasCamera && !session.state.isAskingLocation && session.navigator.recovery.asked == null) {
            val screen = windowManager.currentWindowMetrics.bounds
            session.model.setScreenSize(screen.width(), screen.height())
            session.renderer.drawAhead(screen.width(), screen.height())
        }
        setContent { WearApp(session.state) }
        // Opened while the phone navigates, the app shows its route, as the phone's navigation screen came first.
        // Also brought back by the system after it killed the process.
        if (isNew || savedInstanceState == null) session.state.showPhoneRouteWhenNavigating()
        if (savedInstanceState == null) open(intent)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        open(intent)
    }

    // Once the screen is there: the countdown is seen from its first number.
    private fun open(intent: Intent) {
        val entry = Entry.of(intent) ?: return
        window.decorView.doOnPreDraw { session.open(entry) }
        window.decorView.invalidate()
    }

    // The watch's extra buttons, where it has them, while the app is in front (the watchOS app's Double Tap and Action
    // button): the first does the screen's main action, held it records the way or marks the place, as the second does.
    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        if (keyCode != KeyEvent.KEYCODE_STEM_1 && keyCode != KeyEvent.KEYCODE_STEM_2) {
            return super.onKeyDown(keyCode, event)
        }
        event.startTracking()
        return true
    }

    override fun onKeyLongPress(keyCode: Int, event: KeyEvent): Boolean {
        if (keyCode != KeyEvent.KEYCODE_STEM_1) return super.onKeyLongPress(keyCode, event)
        session.recordOrMark()
        return true
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean {
        val isPress = event.isTracking && !event.isCanceled
        when (keyCode) {
            KeyEvent.KEYCODE_STEM_1 -> if (isPress) session.mainAction()
            KeyEvent.KEYCODE_STEM_2 -> if (isPress) session.recordOrMark()
            else -> return super.onKeyUp(keyCode, event)
        }
        return true
    }

    override fun onResume() {
        super.onResume()
        // Given or taken in the settings meanwhile.
        updateLocationAccess()
        if (session.state.lacksSensors && session.sensors.missingAccess.isEmpty()) session.didAllowSensors()
        session.model.setScreen(visible = true, alwaysOn = false)
        if (session.isPhoneTaskDue) phoneTaskShown()
    }

    override fun onPause() {
        // Dimmed, the app may be paused too and is still looked at.
        session.model.setScreen(visible = false, alwaysOn = session.state.ambient != null)
        saveCamera()
        super.onPause()
    }

    override fun onStart() {
        super.onStart()
        registerReceiver(locationSwitch, IntentFilter(LocationManager.MODE_CHANGED_ACTION))
        session.phoneRoute.resume()
    }

    override fun onStop() {
        unregisterReceiver(locationSwitch)
        if (AppSession.isOf(this)) {
            session.phoneRoute.pause()
            session.model.setScreen(visible = false, alwaysOn = false)
            // Opened for one action at once: back later, the map is looked at first.
            session.state.openPlaceDial(false)
            session.state.openZoomDial(false)
        }
        super.onStop()
    }

    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        if (level >= ComponentCallbacks2.TRIM_MEMORY_UI_HIDDEN) session.renderer.trimMemory()
    }

    override fun onDestroy() {
        if (AppSession.isOf(this)) {
            session.state.ambient = null
            session.phoneRoute.isDimmed = false
        }
        AppSession.releaseIfIdle(this)
        super.onDestroy()
    }

    // Refused for good, the system does not ask any more: the access is given in the app's settings, as the sensors'.
    private fun askLocation() {
        val settings =
            when (locationLack()) {
                LocationLack.REFUSED ->
                    Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", packageName, null))

                LocationLack.SWITCHED_OFF -> Intent(Settings.ACTION_LOCATION_SOURCE_SETTINGS)

                else -> return locationAccess.launch(LOCATION_ACCESS)
            }
        isInLocationSettings = true
        startActivity(settings)
    }

    private fun locationLack(): LocationLack? {
        val isRefused = prefs().getBoolean(KEY_LOCATION_ANSWERED, false) &&
            LOCATION_ACCESS.none(::shouldShowRequestPermissionRationale)
        return LocationLack.of(hasLocationAccess(), isRefused, LocationLack.isSwitchedOn(this))
    }

    // The map's positions, the note's wording and what waited for the access.
    private fun updateLocationAccess() {
        val lack = locationLack()
        val hadLack = session.state.locationLack
        session.state.locationLack = lack
        if (lack != hadLack) session.state.draft.locationChanged()
        // Back from the settings without the access: what asked for it does not start by itself hours later.
        if (isInLocationSettings && lack != null) session.state.locationAnswered(false)
        isInLocationSettings = false
        val hasAccess = hasLocationAccess()
        if (hasAccess != session.model.hasLocationAccess) session.model.setLocationAccess(hasAccess)
        if (lack == null && hadLack != null) session.state.locationAnswered(true)
    }

    // The app's note first, as on watchOS; after "Later" not again until the app starts anew.
    private fun workoutStarted() {
        val isAsked = hasAnsweredSensors || prefs().getBoolean(KEY_SENSORS_ANSWERED, false)
        if (isAsked || !session.navigator.workout.type.isMeasured || session.sensors.missingAccess.isEmpty()) {
            askNotifications()
        } else {
            session.state.isAskingSensors = true
        }
    }

    // Refused twice, the system does not ask any more: the access is given in the app's settings.
    private fun askSensors() {
        val isRefused = prefs().getBoolean(KEY_SENSORS_ANSWERED, false) &&
            session.sensors.missingAccess.none(::shouldShowRequestPermissionRationale)
        if (isRefused) {
            startActivity(
                Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", packageName, null)),
            )
        } else {
            session.state.isAskingSensors = true
        }
    }

    // Not over another question: then as the app comes to the front after it.
    private fun phoneTaskShown() {
        val state = session.state
        val isAsking = state.isAskingLocation || state.isAskingSensors || session.navigator.recovery.asked != null
        if (lifecycle.currentState == Lifecycle.State.RESUMED && state.ambient == null && !isAsking) askNotifications()
    }

    // Once, as the first navigation starts, the watch's or the phone's: then it is seen what for.
    // True when asked: its answer ends the start's questions (run report W7).
    private fun askNotifications(): Boolean {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) return false
        val access = Manifest.permission.POST_NOTIFICATIONS
        if (checkSelfPermission(access) == PackageManager.PERMISSION_GRANTED) return false
        if (prefs().getBoolean(KEY_NOTIFICATIONS_ANSWERED, false)) return false
        prefs().edit().putBoolean(KEY_NOTIFICATIONS_ANSWERED, true).apply()
        notificationAccess.launch(access)
        return true
    }

    private fun hasLocationAccess() = NavigationService.hasLocationAccess(this)

    private fun prefs() = getSharedPreferences(PREFS, MODE_PRIVATE)

    private fun restoreCamera(): Boolean {
        val prefs = prefs()
        if (!prefs.contains(KEY_ZOOM)) return false
        session.model.restore(
            prefs.getFloat(KEY_LAT, 0f).toDouble(),
            prefs.getFloat(KEY_LON, 0f).toDouble(),
            prefs.getFloat(KEY_ZOOM, 0f).toDouble(),
            if (!prefs.contains(KEY_PLACE_LAT)) {
                null
            } else {
                prefs.getFloat(KEY_PLACE_LAT, 0f).toDouble() to prefs.getFloat(KEY_PLACE_LON, 0f).toDouble()
            },
        )
        return true
    }

    // Not the default spot before any position: kept, it would stop the map going to the first one (F11), as when the
    // location's system dialog pauses the first start.
    private fun saveCamera() {
        if (session.renderer.tileSizePx == 0 || !session.model.isCameraPlaced) return
        val camera = session.model.camera()
        prefs().edit {
            putFloat(KEY_LAT, camera.lat.toFloat())
            putFloat(KEY_LON, camera.lon.toFloat())
            putFloat(KEY_ZOOM, camera.zoom.toFloat())
            // Where the sun is asked of at the next start, until a position comes.
            session.model.myPosition()?.let { (lat, lon) ->
                putFloat(KEY_PLACE_LAT, lat.toFloat())
                putFloat(KEY_PLACE_LON, lon.toFloat())
            }
        }
    }

    private companion object {
        const val TAG = "MapActivity"
        const val PREFS = "map"
        const val KEY_LAT = "lat"
        const val KEY_LON = "lon"
        const val KEY_ZOOM = "zoom"
        const val KEY_PLACE_LAT = "placeLat"
        const val KEY_PLACE_LON = "placeLon"
        const val KEY_LOCATION_ANSWERED = "locationAnswered"
        val LOCATION_ACCESS =
            arrayOf(Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION)
        const val KEY_NOTIFICATIONS_ANSWERED = "notificationsAnswered"
        const val KEY_SENSORS_ANSWERED = "sensorsAnswered"
        const val EXTRA_PLATFORM_GPS = "platformGps"
    }
}
