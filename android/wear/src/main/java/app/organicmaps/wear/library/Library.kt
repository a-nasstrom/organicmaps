package app.organicmaps.wear.library

import android.content.SharedPreferences
import android.util.AtomicFile
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import java.io.File
import java.io.IOException
import kotlin.math.abs
import kotlin.random.Random
import org.json.JSONArray
import org.json.JSONException

/**
 * The lists on the watch, as WatchLibrary of the watchOS app: those the phone sent and the watch's own, My places,
 * where the heart saves a place and a recording its way. Each shown on the map or not. Main thread.
 */
internal class Library(private val dir: File, private val prefs: SharedPreferences, private val myPlacesName: String) {
    data class Entry(val collection: Collection, val isVisible: Boolean)

    /** My places first, then by name. */
    var entries by mutableStateOf<List<Entry>>(emptyList())
        private set

    /** A list came, went or changed, or was shown or hidden. */
    var onChanged: (() -> Unit)? = null

    init {
        load()
    }

    val myPlaces: Collection
        get() =
            entries.firstOrNull { it.collection.id == MY_PLACES_ID }?.collection
                ?: Collection(MY_PLACES_ID, myPlacesName, emptyList(), emptyList())

    /** The bookmarks of the lists shown, as the places ahead on a route tell them. */
    val shownBookmarks: List<Bookmark> get() = entries.filter { it.isVisible }.flatMap { it.collection.bookmarks }

    fun find(id: Long): Entry? = entries.firstOrNull { it.collection.id == id }

    /**
     * The phone numbers its lists anew on each start, so a list is known by its name, which the phone keeps unique; the
     * watch's own is not one of them.
     */
    fun named(name: String): Collection? =
        entries.firstOrNull { it.collection.id != MY_PLACES_ID && it.collection.name == name }?.collection

    /** A list sent by the phone: one of the same name is replaced and keeps its number. */
    fun add(received: Collection) {
        val id = named(received.name)?.id ?: newId()
        store(received.copy(id = id))
    }

    fun remove(id: Long) {
        File(dir, "$id$EXTENSION").delete()
        entries = entries.filter { it.collection.id != id }
        onChanged?.invoke()
    }

    fun setVisible(id: Long, isVisible: Boolean) {
        entries = entries.map { if (it.collection.id == id) it.copy(isVisible = isVisible) else it }
        prefs.edit().putStringSet(
            KEY_HIDDEN,
            entries.filter {
                !it.isVisible
            }.map { "${it.collection.id}" }.toSet(),
        ).apply()
        onChanged?.invoke()
    }

    /** As the phone's "Show all" and "Hide all". */
    fun setAllVisible(isVisible: Boolean) = entries.forEach { setVisible(it.collection.id, isVisible) }

    fun isSaved(lat: Double, lon: Double): Boolean = myPlaces.bookmarks.any { it.isAt(lat, lon) }

    fun save(name: String, lat: Double, lon: Double) {
        if (!isSaved(lat, lon)) {
            store(
                myPlaces.let {
                    it.copy(
                        bookmarks =
                            it.bookmarks + Bookmark(name, lat, lon, BOOKMARK_COLOR),
                    )
                },
            )
        }
    }

    fun unsave(lat: Double, lon: Double) = store(
        myPlaces.let { places ->
            places.copy(bookmarks = places.bookmarks.filterNot { it.isAt(lat, lon) })
        },
        shows = false,
    )

    /**
     * A recorded way, as the phone saves a track recording: its stretches, the way not counted left out. Or a planned
     * route.
     */
    fun saveTrack(parts: List<FloatArray>, name: String) =
        store(myPlaces.let { it.copy(tracks = it.tracks + Track(name, TRACK_COLOR, parts)) })

    /**
     * A track of the watch goes by this very line, within 2 m: the same route built again, back from another way of
     * travel, ends a rounding off.
     */
    fun hasTrack(line: FloatArray): Boolean = myPlaces.tracks.mapNotNull { it.parts.singleOrNull() }.any { part ->
        part.size == line.size && part.indices.all { abs(part[it] - line[it]) < SAME_LINE }
    }

    fun removeBookmark(id: Long, index: Int) {
        val collection = find(id)?.collection ?: return
        store(collection.copy(bookmarks = collection.bookmarks.filterIndexed { i, _ -> i != index }), shows = false)
    }

    fun removeTrack(id: Long, index: Int) {
        val collection = find(id)?.collection ?: return
        store(collection.copy(tracks = collection.tracks.filterIndexed { i, _ -> i != index }), shows = false)
    }

    /** What came to a list `shows` it on the map; one that lost something stays as it was. */
    private fun store(collection: Collection, shows: Boolean = true) {
        try {
            dir.mkdirs()
            val file = AtomicFile(File(dir, "${collection.id}$EXTENSION"))
            val stream = file.startWrite()
            try {
                stream.write(collection.write())
                file.finishWrite(stream)
            } catch (e: IOException) {
                file.failWrite(stream)
                throw e
            }
        } catch (e: IOException) {
            Log.e(TAG, "Cannot keep the list ${collection.name}", e)
        }
        val shown = find(collection.id)?.isVisible ?: true
        entries = sorted(entries.filter { it.collection.id != collection.id } + Entry(collection, shown))
        // Also of a list not here: My places deleted while hidden is still kept as hidden.
        if (shows) setVisible(collection.id, true) else onChanged?.invoke()
    }

    private fun load() {
        val hidden = prefs.getStringSet(KEY_HIDDEN, emptySet()).orEmpty()
        val read =
            dir.listFiles { file -> file.name.endsWith(EXTENSION) }.orEmpty().mapNotNull { file ->
                val id = file.name.removeSuffix(EXTENSION).toLongOrNull() ?: return@mapNotNull null
                try {
                    Collection.read(id, AtomicFile(file).readFully())?.let { list ->
                        // The watch's own list is named in the language of the day.
                        Entry(if (id == MY_PLACES_ID) list.copy(name = myPlacesName) else list, "$id" !in hidden)
                    }
                } catch (e: IOException) {
                    Log.w(TAG, "Cannot read ${file.name}", e)
                    null
                }
            }
        entries = sorted(read)
        migratePlaces()
    }

    // The hearts saved before there were lists (my_places.json) become My places.
    private fun migratePlaces() {
        val old = File(dir, OLD_PLACES)
        if (!old.exists()) return
        try {
            val array = JSONArray(old.readText())
            val bookmarks =
                List(array.length()) {
                    val place = array.getJSONObject(it)
                    Bookmark(place.getString("name"), place.getDouble("lat"), place.getDouble("lon"), BOOKMARK_COLOR)
                }
            store(
                myPlaces.let { places ->
                    places.copy(
                        bookmarks =
                            places.bookmarks +
                                bookmarks.filterNot { b -> places.bookmarks.any { it.isAt(b.lat, b.lon) } },
                    )
                },
            )
            old.delete()
        } catch (e: IOException) {
            Log.w(TAG, "Cannot read the old places", e)
        } catch (e: JSONException) {
            Log.w(TAG, "Cannot read the old places", e)
        }
    }

    private fun newId(): Long {
        var id: Long
        do {
            id = Random.nextLong(1L shl 32, 1L shl 62)
        } while (find(id) != null)
        return id
    }

    private fun sorted(list: List<Entry>) = list.sortedWith(
        compareBy<Entry> { it.collection.id != MY_PLACES_ID }.thenBy(nameOrder()) { it.collection.name },
    )

    companion object {
        private const val TAG = "Library"
        private const val EXTENSION = ".list"
        private const val OLD_PLACES = "my_places.json"
        private const val KEY_HIDDEN = "hiddenLists"

        // Of a degree.
        private const val SAME_LINE = 2e-5f

        /** The watch's own list, as WatchLibrary.myPlacesId. */
        const val MY_PLACES_ID = 0x4F4D_5741_5443_4800L

        /** The phone's color of new bookmarks and of recorded tracks. */
        const val BOOKMARK_COLOR = 0xFFE51B23.toInt()
        const val TRACK_COLOR = 0xFFFF9800.toInt()
    }
}
