package app.organicmaps.wear

import android.app.Activity
import android.content.ComponentCallbacks2
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.util.Log
import app.organicmaps.wear.map.MapCamera
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.map.MapSurfaceView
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
 * The watch's own map, drawn by the watch's core from the maps on the watch, as on watchOS. When the phone
 * navigates as the app opens, its navigation screen comes first, as before the map existed.
 */
class MapActivity : Activity() {
    private lateinit var renderer: MapRenderer

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        renderer = MapRenderer(resources.displayMetrics.density, Locale.getDefault().language)
        val view = MapSurfaceView(this, renderer)
        setContentView(view)
        view.requestFocus()

        val saved = loadCamera()
        saved?.let { renderer.setCamera(it) }
        renderer.start(paths()) { shown ->
            if (saved == null) renderer.setCamera(shown ?: renderer.camera)
        }

        if (savedInstanceState == null) showPhoneNavigationIfActive()
    }

    override fun onPause() {
        saveCamera(renderer.camera)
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

    private fun loadCamera(): MapCamera? {
        val prefs = getSharedPreferences(PREFS, MODE_PRIVATE)
        if (!prefs.contains(KEY_ZOOM)) return null
        return MapCamera(
            prefs.getFloat(KEY_LAT, 0f).toDouble(),
            prefs.getFloat(KEY_LON, 0f).toDouble(),
            prefs.getFloat(KEY_ZOOM, 0f).toDouble(),
        )
    }

    private fun saveCamera(camera: MapCamera) {
        if (renderer.worldTileSizePx == 0) return
        getSharedPreferences(PREFS, MODE_PRIVATE)
            .edit()
            .putFloat(KEY_LAT, camera.lat.toFloat())
            .putFloat(KEY_LON, camera.lon.toFloat())
            .putFloat(KEY_ZOOM, camera.zoom.toFloat())
            .apply()
    }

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
    }
}
