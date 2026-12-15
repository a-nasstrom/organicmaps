package app.organicmaps.wear.core

import android.content.Context
import java.io.File
import java.util.Locale

/**
 * The core's platform, set up once per process: by the map's render thread, or by a download that the system runs
 * with no screen open. Resources come from the APK, maps and settings live in the app's files.
 */
internal object WearCore {
    private var isStarted = false

    /** The language of the map labels and the maps' names. */
    val language: String get() = Locale.getDefault().language

    fun mapsDir(context: Context) = File(context.filesDir, "maps").apply { mkdirs() }

    fun terrainDir(context: Context) = File(context.filesDir, "terrain").apply { mkdirs() }

    @Synchronized
    fun init(context: Context) {
        if (isStarted) return
        val app = context.applicationContext
        WearStrings.init(app)
        WearMapNative.nativeInitPlatform(
            app.applicationInfo.sourceDir,
            app.filesDir.absolutePath + File.separator,
            app.cacheDir.absolutePath + File.separator,
            language,
        )
        isStarted = true
    }
}
