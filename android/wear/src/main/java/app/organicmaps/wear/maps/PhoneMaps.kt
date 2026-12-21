package app.organicmaps.wear.maps

import android.content.Context
import android.net.Uri
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.PhoneLink
import app.organicmaps.wear.core.CatalogNative
import app.organicmaps.wear.protocol.WearMaps
import app.organicmaps.wear.protocol.WearPhoneMap
import app.organicmaps.wear.protocol.gms.WearMapsCodec
import com.google.android.gms.wearable.ChannelClient
import com.google.android.gms.wearable.Wearable
import java.io.File

/**
 * Why a map asked from the phone did not come: the phone out of reach, no room on the watch (with the bytes to free,
 * as the core counts them for a download), or the transfer broken off; told as the downloads tell their causes.
 */
internal data class PhoneMapFailure(val cause: Cause, val missingBytes: Long = 0) {
    enum class Cause { PHONE_AWAY, NO_SPACE, INTERRUPTED }
}

/**
 * The maps downloaded on the phone, as PhoneLink's listMaps and sendMaps on watchOS: listed, asked for, and taken as
 * their files come, each over a channel of its own, while the app runs; one that does not come is told why. Main
 * thread.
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

    /** The maps asked for that did not come, and why; asked again, the cause goes. */
    var failures by mutableStateOf<Map<String, PhoneMapFailure>>(emptyMap())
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
                    val cause =
                        if (closeReason == ChannelClient.ChannelCallback.CLOSE_REASON_DISCONNECTED) {
                            PhoneMapFailure.Cause.PHONE_AWAY
                        } else {
                            PhoneMapFailure.Cause.INTERRUPTED
                        }
                    fail(listOf(id), PhoneMapFailure(cause))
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

    /**
     * Asks for the maps; they are pending until they come or fail. Maps that do not fit on the watch are not asked
     * for: they fail at once with the bytes to free.
     */
    fun ask(maps: List<WearPhoneMap>) {
        val ids = maps.map { it.id }
        failures = failures - ids.toSet()
        val missingBytes = CatalogNative.nativeMissingBytes(maps.sumOf { it.sizeBytes }, app.cacheDir.usableSpace)
        if (missingBytes > 0) {
            failures = failures + ids.associateWith { PhoneMapFailure(PhoneMapFailure.Cause.NO_SPACE, missingBytes) }
            return
        }
        pending = pending + ids
        phone.request(WearMaps.PATH_SEND, WearMapsCodec.encodeSend(ids)) { answer ->
            when {
                answer == null -> fail(ids, PhoneMapFailure(PhoneMapFailure.Cause.PHONE_AWAY))
                !WearMapsCodec.decodeSent(answer) -> fail(ids, PhoneMapFailure(PhoneMapFailure.Cause.INTERRUPTED))
            }
        }
    }

    /** The map is on the watch now. */
    fun installed(id: String) {
        pending = pending - id
        failures = failures - id
    }

    private fun fail(ids: List<String>, failure: PhoneMapFailure) {
        pending = pending - ids.toSet()
        failures = failures + ids.associateWith { failure }
    }

    private companion object {
        const val TAG = "PhoneMaps"
        const val INCOMING = "phone_maps"
    }
}
