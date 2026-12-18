package app.organicmaps.downloader

import app.organicmaps.MwmApplication
import app.organicmaps.bookmarks.startCoreForWatch
import app.organicmaps.sdk.Framework
import app.organicmaps.sdk.downloader.MapManager
import app.organicmaps.sdk.wear.WearMapFile
import app.organicmaps.sdk.wear.WearMapsSource
import app.organicmaps.wear.protocol.WearPhoneMap
import java.io.File

/**
 * The maps downloaded on the phone, for the watch (WearBridge), as the iPhone's WatchDataSource lists them: each map
 * of the newest data folder it is in, named as the downloader names it. Main thread.
 */
internal class WatchMapsSource(private val app: MwmApplication) : WearMapsSource {
    override fun maps(onMaps: (List<WearMapFile>?) -> Unit) {
        if (!startCoreForWatch(app)) return onMaps(null)
        val versions =
            File(Framework.nativeGetWritableDir())
                .listFiles { file -> file.isDirectory && file.name.all(Char::isDigit) }
                .orEmpty()
                .sortedByDescending { it.name.toLong() }
        val maps = LinkedHashMap<String, WearMapFile>()
        for (folder in versions) {
            for (file in folder.listFiles { file -> file.name.endsWith(MAP_EXTENSION) }.orEmpty()) {
                val id = file.name.removeSuffix(MAP_EXTENSION)
                if (id in maps) continue
                val name = MapManager.nativeGetName(id).ifEmpty { id }
                maps[id] = WearMapFile(WearPhoneMap(id, name, file.length(), folder.name.toLong()), file.path)
            }
        }
        onMaps(maps.values.sortedBy { it.map.name })
    }

    private companion object {
        const val MAP_EXTENSION = ".mwm"
    }
}
