package app.organicmaps.wear

import android.Manifest
import android.content.ComponentCallbacks2
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.util.Log
import android.view.KeyEvent
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.wear.ambient.AmbientLifecycleObserver
import app.organicmaps.wear.protocol.WearNavigationData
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
    private var hasAnsweredNotifications = false

    // The app's settings were opened for the location access.
    private var isInLocationSettings = false

    private val locationAccess =
        registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
            // Asked by the system: as on watchOS, a refusal is not asked about again by the app's note.
            prefs().edit().putBoolean(KEY_LOCATION_ANSWERED, true).apply()
            updateLocationAccess()
            // Refused: what asked for it does not wait for a later grant in the settings.
            if (!hasLocationAccess()) session.state.locationAnswered(false)
        }

    private val sensorsAccess =
        registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
            prefs().edit().putBoolean(KEY_SENSORS_ANSWERED, true).apply()
            session.didAllowSensors()
            askNotifications()
        }

    // Granted or not, the navigation goes on; without it the watch face does not lead back to it.
    private val notificationAccess = registerForActivityResult(ActivityResultContracts.RequestPermission()) {}

    private val ambient =
        object : AmbientLifecycleObserver.AmbientLifecycleCallback {
            override fun onEnterAmbient(ambientDetails: AmbientLifecycleObserver.AmbientDetails) {
                session.state.ambient = Ambient(movesPixels = ambientDetails.burnInProtectionRequired)
                session.model.setScreen(visible = false, alwaysOn = true)
            }

            override fun onUpdateAmbient() {
                session.state.ambient = session.state.ambient?.next()
            }

            override fun onExitAmbient() {
                session.state.ambient = null
                session.model.setScreen(visible = true, alwaysOn = false)
            }
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val isNew = AppSession.current == null
        session = AppSession.get(this, intent.getBooleanExtra(EXTRA_PLATFORM_GPS, false))
        session.askLocation = ::askLocation
        session.onNavigationStarted = ::workoutStarted
        session.state.askSensors = ::askSensors
        session.state.onSensorsAnswer = { allow ->
            hasAnsweredSensors = true
            if (allow) sensorsAccess.launch(session.sensors.missingAccess.toTypedArray()) else askNotifications()
        }
        session.state.needsNotificationsNote = ::needsNotificationsNote
        session.state.onNotificationsAnswer = { allow ->
            hasAnsweredNotifications = true
            if (allow) askNotifications()
        }
        session.downloads.observe(this)
        lifecycle.addObserver(AmbientLifecycleObserver(this, ambient))
        if (isNew) restoreCamera()

        if (hasLocationAccess()) {
            session.model.setLocationAccess(true)
        } else if (!prefs().getBoolean(KEY_LOCATION_ANSWERED, false)) {
            session.state.isAskingLocation = true
        }
        setContent { WearApp(session.state) }
        // Opened while the phone navigates, the app shows its route, as the phone's navigation screen came first.
        if (savedInstanceState == null) {
            session.state.showPhoneRouteWhenNavigating(
                isAsked = intent.getBooleanExtra(PhoneNavigationNotice.EXTRA_PHONE_ROUTE, false),
            )
        }
    }

    // The notification of the phone's navigation, with the app behind the watch face.
    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        if (intent.getBooleanExtra(PhoneNavigationNotice.EXTRA_PHONE_ROUTE, false)) {
            session.state.showPhoneRouteWhenNavigating(isAsked = true)
        }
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
            KeyEvent.KEYCODE_STEM_1 -> if (isPress) session.state.mainActions.perform()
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
    }

    override fun onPause() {
        // Dimmed, the app may be paused too and is still looked at.
        session.model.setScreen(visible = false, alwaysOn = session.state.ambient != null)
        saveCamera()
        super.onPause()
    }

    override fun onStart() {
        super.onStart()
        PhoneNavigationNotice.inFront = session.state::phoneNavigationStarted
        // Seen here: the phone's route is shown in the app.
        PhoneNavigationNotice.cancel(this)
        session.phoneRoute.resume()
    }

    override fun onStop() {
        PhoneNavigationNotice.inFront = null
        session.phoneRoute.pause()
        session.model.setScreen(visible = false, alwaysOn = false)
        super.onStop()
    }

    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        if (level >= ComponentCallbacks2.TRIM_MEMORY_UI_HIDDEN) session.renderer.trimMemory()
    }

    override fun onDestroy() {
        session.state.ambient = null
        AppSession.releaseIfIdle()
        super.onDestroy()
    }

    // Refused for good, the system does not ask any more: the access is given in the app's settings, as the sensors'.
    private fun askLocation() {
        if (isLocationRefused()) {
            isInLocationSettings = true
            startActivity(
                Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", packageName, null)),
            )
        } else {
            locationAccess.launch(LOCATION_ACCESS)
        }
    }

    private fun isLocationRefused() = !hasLocationAccess() &&
        prefs().getBoolean(KEY_LOCATION_ANSWERED, false) &&
        LOCATION_ACCESS.none(::shouldShowRequestPermissionRationale)

    // The map's positions, the note's wording and what waited for the access.
    private fun updateLocationAccess() {
        val granted = hasLocationAccess()
        session.state.isLocationRefused = isLocationRefused()
        // Back from the settings without the access: what asked for it does not start by itself hours later.
        if (isInLocationSettings && !granted) session.state.locationAnswered(false)
        isInLocationSettings = false
        if (granted == session.model.hasLocationAccess) return
        session.model.setLocationAccess(granted)
        session.state.locationAnswered(granted)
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

    // The phone's route shown on the watch for the first time: the app's note first, as for the sensors; after "Later"
    // not again until the app starts anew.
    private fun needsNotificationsNote(): Boolean = !hasAnsweredNotifications &&
        Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU &&
        checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED &&
        !prefs().getBoolean(KEY_NOTIFICATIONS_ANSWERED, false)

    // Once, as the first navigation starts or after the note: then it is seen what for.
    private fun askNotifications() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) return
        val access = Manifest.permission.POST_NOTIFICATIONS
        if (checkSelfPermission(access) == PackageManager.PERMISSION_GRANTED) return
        if (prefs().getBoolean(KEY_NOTIFICATIONS_ANSWERED, false)) return
        prefs().edit().putBoolean(KEY_NOTIFICATIONS_ANSWERED, true).apply()
        notificationAccess.launch(access)
    }

    private fun hasLocationAccess() = NavigationService.hasLocationAccess(this)

    private fun prefs() = getSharedPreferences(PREFS, MODE_PRIVATE)

    private fun restoreCamera() {
        val prefs = prefs()
        if (!prefs.contains(KEY_ZOOM)) return
        session.model.restore(
            prefs.getFloat(KEY_LAT, 0f).toDouble(),
            prefs.getFloat(KEY_LON, 0f).toDouble(),
            prefs.getFloat(KEY_ZOOM, 0f).toDouble(),
        )
    }

    // Not the default spot before any position: kept, it would stop the map going to the first one (F11), as when the
    // location's system dialog pauses the first start.
    private fun saveCamera() {
        if (session.renderer.tileSizePx == 0 || !session.model.isCameraPlaced) return
        val camera = session.model.camera()
        prefs()
            .edit()
            .putFloat(KEY_LAT, camera.lat.toFloat())
            .putFloat(KEY_LON, camera.lon.toFloat())
            .putFloat(KEY_ZOOM, camera.zoom.toFloat())
            .apply()
    }

    private companion object {
        const val TAG = "MapActivity"
        const val PREFS = "map"
        const val KEY_LAT = "lat"
        const val KEY_LON = "lon"
        const val KEY_ZOOM = "zoom"
        const val KEY_LOCATION_ANSWERED = "locationAnswered"
        val LOCATION_ACCESS =
            arrayOf(Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION)
        const val KEY_NOTIFICATIONS_ANSWERED = "notificationsAnswered"
        const val KEY_SENSORS_ANSWERED = "sensorsAnswered"
        const val EXTRA_PLATFORM_GPS = "platformGps"
    }
}
