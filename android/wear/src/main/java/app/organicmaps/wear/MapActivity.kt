package app.organicmaps.wear

import android.Manifest
import android.content.ComponentCallbacks2
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Bundle
import android.util.Log
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.widget.FrameLayout
import android.widget.TextClock
import androidx.activity.ComponentActivity
import androidx.wear.ambient.AmbientLifecycleObserver
import app.organicmaps.wear.map.LocationSource
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.map.MapSurfaceView
import app.organicmaps.wear.map.PositionButton
import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.gms.WearNavigationDataMapCodec
import com.google.android.gms.wearable.CapabilityClient
import com.google.android.gms.wearable.DataClient
import com.google.android.gms.wearable.DataMapItem
import com.google.android.gms.wearable.PutDataRequest
import com.google.android.gms.wearable.Wearable
import java.io.File
import java.util.Locale

/**
 * The watch's own map, drawn by the watch's core from the maps on the watch, with the user's position, as on
 * watchOS. When the phone navigates as the app opens, its navigation screen comes first, as before the map existed.
 */
class MapActivity : ComponentActivity() {
    private lateinit var renderer: MapRenderer
    private lateinit var model: MapModel
    private lateinit var button: PositionButton
    private lateinit var overlay: List<View>
    private var note: View? = null

    private val ambient =
        object : AmbientLifecycleObserver.AmbientLifecycleCallback {
            override fun onEnterAmbient(ambientDetails: AmbientLifecycleObserver.AmbientDetails) = setAmbient(true)

            override fun onExitAmbient() = setAmbient(false)
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val density = resources.displayMetrics.density
        renderer = MapRenderer(density, Locale.getDefault().language)
        val platformGps = intent.getBooleanExtra(EXTRA_PLATFORM_GPS, false)
        model = MapModel(this, renderer, LocationSource.create(this, platformGps))
        lifecycle.addObserver(AmbientLifecycleObserver(this, ambient))
        setContentView(layout())

        val prefs = getSharedPreferences(PREFS, MODE_PRIVATE)
        if (prefs.contains(KEY_ZOOM)) {
            model.restore(
                prefs.getFloat(KEY_LAT, 0f).toDouble(),
                prefs.getFloat(KEY_LON, 0f).toDouble(),
                prefs.getFloat(KEY_ZOOM, 0f).toDouble(),
                prefs.getBoolean(KEY_COMPASS, true),
            )
        }
        renderer.start(paths()) { shown -> shown?.let { runOnUiThread { model.showMaps(it) } } }
        model.onButtonChanged = ::updateButton

        if (hasLocationAccess()) {
            model.setLocationAccess(true)
        } else if (!prefs.getBoolean(KEY_LOCATION_ANSWERED, false)) {
            showLocationNote()
        }
        if (savedInstanceState == null) showPhoneNavigationIfActive()
    }

    override fun onResume() {
        super.onResume()
        model.setScreen(visible = true, alwaysOn = false)
    }

    override fun onPause() {
        model.setScreen(visible = false, alwaysOn = false)
        saveState()
        super.onPause()
    }

    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        if (level >= ComponentCallbacks2.TRIM_MEMORY_UI_HIDDEN) renderer.trimMemory()
    }

    override fun onDestroy() {
        renderer.release()
        super.onDestroy()
    }

    @Deprecated("Deprecated in Java")
    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode != LOCATION_REQUEST) return
        // Asked by the system: as on watchOS, a refusal is not asked about again by the app's note.
        getSharedPreferences(PREFS, MODE_PRIVATE).edit().putBoolean(KEY_LOCATION_ANSWERED, true).apply()
        model.setLocationAccess(hasLocationAccess())
    }

    private fun layout(): View {
        val root = FrameLayout(this)
        val map = MapSurfaceView(this, renderer, model)
        root.addView(map)
        map.requestFocus()

        // A shade under the clock and the button, as the watch's own map apps have: the time reads over a light map.
        val shade =
            View(this).apply {
                background =
                    GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, intArrayOf(SHADE, Color.TRANSPARENT))
            }
        root.addView(shade, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, dp(SHADE_HEIGHT_DP)))
        val clock =
            TextClock(this).apply {
                setTextColor(Color.WHITE)
                setTextSize(TypedValue.COMPLEX_UNIT_SP, CLOCK_SP)
            }
        root.addView(
            clock,
            FrameLayout
                .LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT)
                .apply {
                    gravity = Gravity.TOP or Gravity.CENTER_HORIZONTAL
                    topMargin = dp(CLOCK_TOP_DP)
                },
        )

        button = PositionButton(this).apply { setOnClickListener { model.tapPositionButton() } }
        // Top right inside the round screen: its center at 45 degrees, its small circle clear of the rim.
        val size = dp(BUTTON_DP)
        val screen = resources.displayMetrics.widthPixels
        val offset = ((screen / 2f - dp(BUTTON_VISUAL_DP) / 2f - dp(RIM_DP)) * BUTTON_DIAGONAL).toInt()
        root.addView(
            button,
            FrameLayout.LayoutParams(size, size).apply {
                gravity = Gravity.TOP or Gravity.START
                leftMargin = screen / 2 + offset - size / 2
                topMargin = screen / 2 - offset - size / 2
            },
        )
        overlay = listOf(shade, button)
        updateButton()
        return root
    }

    private fun updateButton() {
        button.north = model.northOnScreen.toFloat()
        button.showsCompass = model.usesCompass
        button.isFollowing = model.isFollowing
        button.contentDescription =
            getString(if (model.usesCompass) R.string.watch_compass else R.string.p2p_your_location)
    }

    // With the wrist down the map is not drawn, as on watchOS: the controls go too.
    private fun setAmbient(isAmbient: Boolean) {
        overlay.forEach { it.visibility = if (isAmbient) View.INVISIBLE else View.VISIBLE }
        model.setScreen(visible = true, alwaysOn = isAmbient)
    }

    private fun showLocationNote() {
        val root = findViewById<FrameLayout>(android.R.id.content)
        val view =
            AccessNote(this, R.string.watch_location_access_title, R.string.watch_location_access_text) { allow ->
                note?.let { root.removeView(it) }
                note = null
                if (allow) {
                    requestPermissions(
                        arrayOf(Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION),
                        LOCATION_REQUEST,
                    )
                }
            }
        note = view
        root.addView(view)
    }

    private fun hasLocationAccess() = checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) ==
        PackageManager.PERMISSION_GRANTED ||
        checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED

    private fun saveState() {
        if (renderer.tileSizePx == 0) return
        val camera = model.camera()
        getSharedPreferences(PREFS, MODE_PRIVATE)
            .edit()
            .putFloat(KEY_LAT, camera.lat.toFloat())
            .putFloat(KEY_LON, camera.lon.toFloat())
            .putFloat(KEY_ZOOM, camera.zoom.toFloat())
            .putBoolean(KEY_COMPASS, model.usesCompass)
            .apply()
    }

    private fun paths(): MapRenderer.Paths {
        // Until the watch downloads maps (docs/WEARABLES_WEAROS.md, step W2),
        // android/wear/scripts/copy_maps_to_watch.sh copies them here.
        val maps = File(filesDir, MAPS_DIR).apply { mkdirs() }
        return MapRenderer.Paths(
            apk = applicationInfo.sourceDir,
            writable = filesDir.absolutePath + File.separator,
            tmp = cacheDir.absolutePath + File.separator,
            maps = maps.absolutePath + File.separator,
        )
    }

    private fun dp(value: Float) = (value * resources.displayMetrics.density).toInt()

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
        const val MAPS_DIR = "maps"
        const val PREFS = "map"
        const val KEY_LAT = "lat"
        const val KEY_LON = "lon"
        const val KEY_ZOOM = "zoom"
        const val KEY_COMPASS = "compass"
        const val KEY_LOCATION_ANSWERED = "locationAnswered"
        const val LOCATION_REQUEST = 1
        const val EXTRA_PLATFORM_GPS = "platformGps"

        // MapScreen.swift: the shade under the clock, 64 points, black at 55 % at the top.
        const val SHADE = 0x8C000000.toInt()
        const val SHADE_HEIGHT_DP = 64f
        const val CLOCK_SP = 14f
        const val CLOCK_TOP_DP = 6f

        // 48 dp to touch (WO-V2) around a 32 dp circle 4 dp from the rim; cos 45 degrees.
        const val BUTTON_DP = 48f
        const val BUTTON_VISUAL_DP = 32f
        const val RIM_DP = 4f
        const val BUTTON_DIAGONAL = 0.7071f
    }
}
