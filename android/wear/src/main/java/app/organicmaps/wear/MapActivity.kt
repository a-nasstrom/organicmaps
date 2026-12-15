package app.organicmaps.wear

import android.Manifest
import android.content.ComponentCallbacks2
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Bundle
import android.util.Log
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.wear.ambient.AmbientLifecycleObserver
import app.organicmaps.wear.core.WearCore
import app.organicmaps.wear.map.LocationSource
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.map.MapSettings
import app.organicmaps.wear.map.MyPlaces
import app.organicmaps.wear.maps.MapDownloads
import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.gms.WearNavigationDataMapCodec
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.TurnTaps
import app.organicmaps.wear.ui.AppState
import app.organicmaps.wear.ui.MapsState
import app.organicmaps.wear.ui.WearApp
import com.google.android.gms.wearable.CapabilityClient
import com.google.android.gms.wearable.DataClient
import com.google.android.gms.wearable.DataMapItem
import com.google.android.gms.wearable.PutDataRequest
import com.google.android.gms.wearable.Wearable
import java.io.File
import java.util.Locale

/**
 * The watch's own map, drawn by the watch's core from the maps on the watch, with the user's position, its menu, layers
 * and settings, as on watchOS. When the phone navigates as the app opens, its navigation screen comes first, as before
 * the map existed.
 */
class MapActivity : ComponentActivity() {
    private lateinit var renderer: MapRenderer
    private lateinit var model: MapModel
    private lateinit var state: AppState
    private lateinit var navigator: Navigator

    private val locationAccess =
        registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
            // Asked by the system: as on watchOS, a refusal is not asked about again by the app's note.
            getSharedPreferences(PREFS, MODE_PRIVATE).edit().putBoolean(KEY_LOCATION_ANSWERED, true).apply()
            model.setLocationAccess(hasLocationAccess())
        }

    private val ambient =
        object : AmbientLifecycleObserver.AmbientLifecycleCallback {
            override fun onEnterAmbient(ambientDetails: AmbientLifecycleObserver.AmbientDetails) = setAmbient(true)

            override fun onExitAmbient() = setAmbient(false)
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val density = resources.displayMetrics.density
        val pin = checkNotNull(getDrawable(R.drawable.ic_dropped_pin))
        renderer = MapRenderer(density, Locale.getDefault().language, pin)
        val platformGps = intent.getBooleanExtra(EXTRA_PLATFORM_GPS, false)
        model = MapModel(this, renderer, LocationSource.create(this, platformGps))
        lifecycle.addObserver(AmbientLifecycleObserver(this, ambient))

        val settings = MapSettings.load(this)
        state = createState(settings, density)
        model.onButtonChanged = state::refresh
        navigator.onPointsChanged = state::updateMarks
        model.onCameraMoved = state::cameraMoved
        model.applySettings(settings)

        val prefs = getSharedPreferences(PREFS, MODE_PRIVATE)
        if (prefs.contains(KEY_ZOOM)) {
            model.restore(
                prefs.getFloat(KEY_LAT, 0f).toDouble(),
                prefs.getFloat(KEY_LON, 0f).toDouble(),
                prefs.getFloat(KEY_ZOOM, 0f).toDouble(),
            )
        }
        renderer.start(this, paths()) { shown ->
            runOnUiThread {
                state.hasMaps = shown != null
                shown?.let(model::showMaps)
                state.cameraMoved()
            }
        }
        state.updateMarks()
        state.maps.refresh()

        if (hasLocationAccess()) {
            model.setLocationAccess(true)
        } else if (!prefs.getBoolean(KEY_LOCATION_ANSWERED, false)) {
            state.isAskingLocation = true
        }
        setContent { WearApp(state) }
        if (savedInstanceState == null) showPhoneNavigationIfActive()
    }

    // The screens' state with the maps on the watch and their downloads.
    private fun createState(settings: MapSettings, density: Float): AppState {
        val downloads = MapDownloads(this).apply { observe(this@MapActivity) }
        navigator = Navigator(this, renderer, model, TurnTaps(this) { state.settings.turnTaps })
        val maps =
            MapsState(
                context = this,
                renderer = renderer,
                downloads = downloads,
                allowsMobileData = { state.settings.mobileData },
                onChanged = { hasMaps -> state.mapsChanged(hasMaps) },
            )
        return AppState(
            model = model,
            renderer = renderer,
            maps = maps,
            navigator = navigator,
            myPlaces = MyPlaces(File(filesDir, BOOKMARKS_DIR)),
            initialSettings = settings,
            version = packageManager.getPackageInfo(packageName, 0).versionName.orEmpty(),
            // MapModel.tap on watchOS: a fingertip of 22 points around the point, as lines are thin on a watch.
            fingertipPx = FINGERTIP_DP * density,
            onSettingsChanged = { changed ->
                MapSettings.save(this, changed)
                model.applySettings(changed)
            },
            onLocationAnswer = { allow -> if (allow) askLocation() },
        )
    }

    override fun onResume() {
        super.onResume()
        model.setScreen(visible = true, alwaysOn = false)
    }

    override fun onPause() {
        model.setScreen(visible = false, alwaysOn = false)
        saveCamera()
        super.onPause()
    }

    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        if (level >= ComponentCallbacks2.TRIM_MEMORY_UI_HIDDEN) renderer.trimMemory()
    }

    override fun onDestroy() {
        // The router reads the map's data: it goes first.
        navigator.release()
        renderer.release()
        super.onDestroy()
    }

    // With the wrist down the map is not drawn, as on watchOS: the buttons go too.
    private fun setAmbient(isAmbient: Boolean) {
        state.isAmbient = isAmbient
        model.setScreen(visible = true, alwaysOn = isAmbient)
    }

    private fun askLocation() {
        locationAccess.launch(
            arrayOf(Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION),
        )
    }

    private fun hasLocationAccess() = checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) ==
        PackageManager.PERMISSION_GRANTED ||
        checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED

    private fun saveCamera() {
        if (renderer.tileSizePx == 0) return
        val camera = model.camera()
        getSharedPreferences(PREFS, MODE_PRIVATE)
            .edit()
            .putFloat(KEY_LAT, camera.lat.toFloat())
            .putFloat(KEY_LON, camera.lon.toFloat())
            .putFloat(KEY_ZOOM, camera.zoom.toFloat())
            .apply()
    }

    private fun paths(): MapRenderer.Paths = MapRenderer.Paths(
        maps = WearCore.mapsDir(this).absolutePath + File.separator,
        terrain = WearCore.terrainDir(this).absolutePath + File.separator,
    )

    private fun showPhoneNavigationIfActive() {
        Wearable
            .getCapabilityClient(this)
            .getCapability(WearNavigationData.CAPABILITY_PHONE_APP, CapabilityClient.FILTER_REACHABLE)
            .addOnSuccessListener { capability ->
                val phone = NavigationStateSource.selectCompanion(capability.nodes) ?: return@addOnSuccessListener
                val uri =
                    Uri
                        .Builder()
                        .scheme(PutDataRequest.WEAR_URI_SCHEME)
                        .authority(phone.id)
                        .path(WearNavigationData.PATH_NAVIGATION_STATE)
                        .build()
                Wearable
                    .getDataClient(this)
                    .getDataItems(uri, DataClient.FILTER_LITERAL)
                    .addOnSuccessListener { items ->
                        val mode =
                            try {
                                if (items.count == 1) {
                                    WearNavigationDataMapCodec.decode(DataMapItem.fromDataItem(items[0]).dataMap)
                                } else {
                                    null
                                }
                            } catch (e: IllegalStateException) {
                                Log.w(TAG, "Cannot read the phone's navigation", e)
                                null
                            } finally {
                                items.release()
                            }
                        if (mode != null && mode != WearNavigationMode.NORMAL && !isFinishing) {
                            startActivity(Intent(this, MainActivity::class.java))
                        }
                    }
            }.addOnFailureListener { e -> Log.i(TAG, "No phone to ask about navigation", e) }
    }

    private companion object {
        const val TAG = "MapActivity"
        const val BOOKMARKS_DIR = "bookmarks"
        const val FINGERTIP_DP = 22f
        const val PREFS = "map"
        const val KEY_LAT = "lat"
        const val KEY_LON = "lon"
        const val KEY_ZOOM = "zoom"
        const val KEY_LOCATION_ANSWERED = "locationAnswered"
        const val EXTRA_PLATFORM_GPS = "platformGps"
    }
}
