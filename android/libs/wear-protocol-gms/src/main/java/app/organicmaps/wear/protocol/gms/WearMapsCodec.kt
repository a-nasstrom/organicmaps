package app.organicmaps.wear.protocol.gms

import app.organicmaps.wear.protocol.WearMaps
import app.organicmaps.wear.protocol.WearPhoneMap
import com.google.android.gms.wearable.DataMap

/** The requests and answers of [WearMaps] as message bytes; null for those of another version. */
object WearMapsCodec {
    fun encodeList(maps: List<WearPhoneMap>): ByteArray = message {
        putDataMapArrayList(
            WearMaps.KEY_MAPS,
            maps.mapTo(ArrayList()) { map ->
                DataMap().apply {
                    putString(WearMaps.KEY_ID, map.id)
                    putString(WearMaps.KEY_NAME, map.name)
                    putLong(WearMaps.KEY_SIZE, map.sizeBytes)
                    putLong(WearMaps.KEY_DATA_VERSION, map.version)
                }
            },
        )
    }

    fun decodeList(bytes: ByteArray): List<WearPhoneMap>? = read(bytes)?.getDataMapArrayList(WearMaps.KEY_MAPS)?.map {
        WearPhoneMap(
            it.getString(WearMaps.KEY_ID, ""),
            it.getString(WearMaps.KEY_NAME, ""),
            it.getLong(WearMaps.KEY_SIZE),
            it.getLong(WearMaps.KEY_DATA_VERSION),
        )
    }

    fun encodeSend(ids: List<String>): ByteArray = message { putStringArrayList(WearMaps.KEY_IDS, ArrayList(ids)) }

    fun decodeSend(bytes: ByteArray): List<String>? = read(bytes)?.getStringArrayList(WearMaps.KEY_IDS)

    fun encodeSent(isSent: Boolean): ByteArray = message { putBoolean(WearMaps.KEY_SENT, isSent) }

    fun decodeSent(bytes: ByteArray): Boolean = read(bytes)?.getBoolean(WearMaps.KEY_SENT) ?: false

    private fun message(fill: DataMap.() -> Unit): ByteArray = DataMap()
        .apply {
            putInt(WearMaps.KEY_VERSION, WearMaps.VERSION)
            fill()
        }.toByteArray()

    private fun read(bytes: ByteArray): DataMap? = try {
        DataMap.fromByteArray(bytes).takeIf { it.getInt(WearMaps.KEY_VERSION) == WearMaps.VERSION }
    } catch (_: IllegalArgumentException) {
        null
    }
}
