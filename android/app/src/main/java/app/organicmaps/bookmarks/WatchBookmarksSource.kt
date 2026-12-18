package app.organicmaps.bookmarks

import android.util.Log
import app.organicmaps.MwmApplication
import app.organicmaps.sdk.bookmarks.data.BookmarkManager
import app.organicmaps.sdk.bookmarks.data.BookmarkSharingResult
import app.organicmaps.sdk.bookmarks.data.FileType
import app.organicmaps.sdk.wear.WearBookmarksSource
import app.organicmaps.wear.protocol.WearBookmarkList
import java.io.IOException

/**
 * The phone's lists for the watch (WearBridge), also when only the watch woke the app: the core is started then, as
 * for Android Auto, and the lists are read once loaded. Main thread.
 */
internal class WatchBookmarksSource(private val app: MwmApplication) : WearBookmarksSource {
    override fun lists(onLists: (List<WearBookmarkList>?) -> Unit) = whenLoaded(onLists) {
        BookmarkManager.INSTANCE.categories.map {
            WearBookmarkList(it.id, it.name, it.bookmarksCount, it.tracksCount)
        }
    }

    override fun export(id: Long, onFile: (String?) -> Unit) = whenLoaded(onFile) { manager ->
        val ids = longArrayOf(id)
        manager.addSharingListener(
            object : BookmarkManager.BookmarksSharingListener {
                override fun onPreparedFileForSharing(result: BookmarkSharingResult) {
                    // The phone's own sharing gets its results too.
                    if (!result.categoriesIds.contentEquals(ids)) return
                    manager.removeSharingListener(this)
                    onFile(result.sharingPath.takeIf { result.code == BookmarkSharingResult.SUCCESS })
                }
            },
        )
        manager.prepareCategoriesForSharing(ids, FileType.Kml)
        WAITING
    }

    // Runs the action, its result given at once unless it is WAITING; null when the core cannot start.
    private fun <T> whenLoaded(onResult: (T?) -> Unit, action: (BookmarkManager) -> Any?) {
        if (!startCoreForWatch(app)) return onResult(null)
        val manager = BookmarkManager.INSTANCE
        val run = {
            val result = action(manager)
            @Suppress("UNCHECKED_CAST")
            if (result !== WAITING) onResult(result as T?)
        }
        // A process the watch woke has not loaded them yet: its first load may not even have begun.
        if (manager.loadingGeneration > 0 && !manager.isAsyncBookmarksLoadingInProgress) return run()
        manager.addLoadingListener(
            object : BookmarkManager.BookmarksLoadingListener {
                override fun onBookmarksLoadingFinished() {
                    manager.removeLoadingListener(this)
                    run()
                }
            },
        )
    }

    private companion object {
        val WAITING = Any()
    }
}

/** The core, started as for Android Auto when only the watch woke the app; false when it cannot start. */
internal fun startCoreForWatch(app: MwmApplication): Boolean {
    if (app.organicMaps.arePlatformAndCoreInitialized()) return true
    return try {
        app.initOrganicMaps()
        true
    } catch (e: IOException) {
        Log.e("WatchSource", "The core is not started for the watch", e)
        false
    }
}
