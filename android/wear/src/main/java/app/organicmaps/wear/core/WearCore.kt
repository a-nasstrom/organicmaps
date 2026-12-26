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

    /** The language of the maps' names and the search, with the script or the region, which tell the Chinese one. */
    private val languageTag: String get() = Locale.getDefault().toLanguageTag()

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
            languageTag,
        )
        isStarted = true
    }
}
