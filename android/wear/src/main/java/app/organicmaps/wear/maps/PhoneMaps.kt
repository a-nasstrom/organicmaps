package app.organicmaps.wear.maps

import android.content.Context
import android.net.Uri
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.PhoneLink
import app.organicmaps.wear.protocol.WearMaps
import app.organicmaps.wear.protocol.WearPhoneMap
import app.organicmaps.wear.protocol.gms.WearMapsCodec
import com.google.android.gms.wearable.ChannelClient
import com.google.android.gms.wearable.Wearable
import java.io.File

/**
 * The maps downloaded on the phone, as PhoneLink's listMaps and sendMaps on watchOS: listed, asked for, and taken as
 * their files come, each over a channel of its own, while the app runs. Main thread.
 */
internal class PhoneMaps(context: Context, private val onReceived: (id: String, file: File) -> Unit) {
    private val app = context.applicationContext
    private val phone = PhoneLink(app)
    private val channels = Wearable.getChannelClient(app)
    private val incoming = File(app.cacheDir, INCOMING)
    private val receiving = mutableMapOf<String, File>()

    /** The maps asked for and not yet on the watch. */
    var pending by mutableStateOf<Set<String>>(emptySet())
        private set

    private val callback =
        object : ChannelClient.ChannelCallback() {
            override fun onChannelOpened(channel: ChannelClient.Channel) {
                if (!channel.path.startsWith(WearMaps.PATH_FILE)) return
                val id = channel.path.removePrefix(WearMaps.PATH_FILE)
                incoming.mkdirs()
                val file = File(incoming, id + MapDownloadWorker.MAP_EXTENSION)
                file.delete()
                receiving[channel.path] = file
                channels.receiveFile(channel, Uri.fromFile(file), false)
            }

            override fun onInputClosed(channel: ChannelClient.Channel, closeReason: Int, appSpecificErrorCode: Int) {
                val file = receiving.remove(channel.path) ?: return
                val id = channel.path.removePrefix(WearMaps.PATH_FILE)
                channels.close(channel)
                if (closeReason == ChannelClient.ChannelCallback.CLOSE_REASON_NORMAL) {
                    Log.i(TAG, "The map $id came from the phone: ${file.length()} bytes")
                    onReceived(id, file)
                } else {
                    Log.w(TAG, "The map $id did not come whole: $closeReason")
                    file.delete()
                    pending = pending - id
                }
            }
        }

    fun start() {
        channels.registerChannelCallback(callback)
    }

    fun stop() {
        channels.unregisterChannelCallback(callback)
    }

    /** The phone's maps, null when the phone cannot be reached. */
    fun list(onMaps: (List<WearPhoneMap>?) -> Unit) =
        phone.request(WearMaps.PATH_LIST, ByteArray(0)) { answer -> onMaps(answer?.let(WearMapsCodec::decodeList)) }

    /** Asks for the maps; they are pending until they come or the phone says it cannot send them. */
    fun ask(ids: List<String>) {
        pending = pending + ids
        phone.request(WearMaps.PATH_SEND, WearMapsCodec.encodeSend(ids)) { answer ->
            if (answer == null || !WearMapsCodec.decodeSent(answer)) pending = pending - ids.toSet()
        }
    }

    /** The map is on the watch now. */
    fun installed(id: String) {
        pending = pending - id
    }

    private companion object {
        const val TAG = "PhoneMaps"
        const val INCOMING = "phone_maps"
    }
}
