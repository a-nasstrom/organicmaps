package app.organicmaps.wear.library

import android.content.Context
import android.net.Uri
import android.util.Log
import androidx.compose.runtime.mutableStateListOf
import app.organicmaps.wear.PhoneLink
import app.organicmaps.wear.core.LibraryNative
import app.organicmaps.wear.protocol.WearBookmarkList
import app.organicmaps.wear.protocol.WearBookmarks
import app.organicmaps.wear.protocol.gms.WearBookmarksCodec
import com.google.android.gms.tasks.Tasks
import com.google.android.gms.wearable.DataClient
import com.google.android.gms.wearable.DataEvent
import com.google.android.gms.wearable.DataItem
import com.google.android.gms.wearable.DataMapItem
import com.google.android.gms.wearable.PutDataRequest
import com.google.android.gms.wearable.Wearable
import java.io.IOException
import java.util.concurrent.ExecutionException
import java.util.concurrent.Executors

/**
 * The phone's lists, as PhoneLink of the watchOS app: asked for by the watch or sent by the user from the phone, they
 * come as items, imported at start and while the app is open, then deleted. Main thread.
 */
internal class PhoneLists(private val context: Context, private val library: Library) {
    private val client = Wearable.getDataClient(context)
    private val phone = PhoneLink(context)
    private val listener =
        DataClient.OnDataChangedListener { events ->
            events.filter { it.type == DataEvent.TYPE_CHANGED }.forEach { import(it.dataItem.freeze()) }
        }

    /**
     * The phone's lists, by their id there, that came while the app runs: the import screen marks them as on the watch
     * whatever name their file gives them. Asked again, one is on its way until it comes again.
     */
    val arrived = mutableStateListOf<Long>()

    fun start() {
        client.addListener(listener, ITEMS, DataClient.FILTER_PREFIX)
        client.getDataItems(ITEMS, DataClient.FILTER_PREFIX).addOnSuccessListener { items ->
            items.forEach { import(it.freeze()) }
            items.release()
        }
    }

    fun stop() {
        client.removeListener(listener)
    }

    /** The phone's lists, null when the phone cannot be reached. */
    fun lists(onLists: (List<WearBookmarkList>?) -> Unit) =
        phone.request(WearBookmarks.PATH_LISTS, ByteArray(0)) { answer ->
            onLists(answer?.let(WearBookmarksCodec::decodeLists))
        }

    /** Asks for a list; told whether the phone sends it. It comes as an item. */
    fun ask(id: Long, onSent: (Boolean) -> Unit) {
        arrived.remove(id)
        phone.request(WearBookmarks.PATH_SEND, WearBookmarksCodec.encodeSend(id)) { answer ->
            onSent(answer != null && WearBookmarksCodec.decodeSent(answer))
        }
    }

    /** The phone's share sheet with the text; told whether the phone could be reached. */
    fun share(text: String, onShared: (Boolean) -> Unit) {
        val uri = Uri.parse(
            WearBookmarks.SHARE_URI,
        ).buildUpon().appendQueryParameter(WearBookmarks.KEY_TEXT, text).build()
        phone.open(uri, onShared)
    }

    // The KML is read off the main thread; the list is then added, the item deleted.
    private fun import(item: DataItem) {
        if (item.data == null) return
        val map = DataMapItem.fromDataItem(item).dataMap
        val asset = map.getAsset(WearBookmarks.KEY_KML)
        if (map.getInt(WearBookmarks.KEY_VERSION, -1) != WearBookmarks.VERSION || asset == null) return
        val name = map.getString(WearBookmarks.KEY_NAME, "")
        io.execute {
            val list =
                try {
                    Tasks.await(client.getFdForAsset(asset)).inputStream.use { stream ->
                        Collection.read(0, LibraryNative.nativeReadKml(stream.readBytes()))
                    }
                } catch (e: ExecutionException) {
                    Log.w(TAG, "The list $name is not read", e)
                    null
                } catch (e: IOException) {
                    Log.w(TAG, "The list $name is not read", e)
                    null
                }
            context.mainExecutor.execute {
                // The file's name is the list's on the phone; the KML may have none.
                list?.let { library.add(it.copy(name = it.name.ifEmpty { name })) }
                // The item is named by the list's id on the phone (WearBookmarks.PATH_ITEMS).
                val id = item.uri.lastPathSegment?.toLongOrNull()
                if (list != null && id != null && id !in arrived) arrived.add(id)
                client.deleteDataItems(item.uri)
            }
        }
    }

    private companion object {
        const val TAG = "PhoneLists"
        val ITEMS: Uri = Uri.Builder().scheme(PutDataRequest.WEAR_URI_SCHEME).path(WearBookmarks.PATH_ITEMS).build()
        val io = Executors.newSingleThreadExecutor()
    }
}
