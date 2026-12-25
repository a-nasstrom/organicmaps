package app.organicmaps.wear.map

import app.organicmaps.wear.route.Navigator
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * An icon or a label of the map under the finger (MWMWatchPlace): its name, where it is, how far from the finger as a
 * share of the fingertip's radius, and whether it is a map object with a place page rather than a mark of the user.
 */
internal data class MapPlace(
    val name: String,
    val lat: Double,
    val lon: Double,
    val distanceShare: Double,
    val isObject: Boolean,
)

/** What the phone's place page tells about a map object (wearable::PlaceInfo). */
internal data class PlaceInfo(
    val title: String,
    val secondaryTitle: String,
    /** Localized types separated by the core's " • ". */
    val types: String,
    val cuisines: String,
    /** As in OSM, see [OpeningHours]. */
    val openingHours: String,
    val phones: List<String>,
    val operatorName: String,
    val level: String,
    val wheelchair: String,
    /** Null when not known. */
    val hasInternet: Boolean?,
    val hasAtm: Boolean,
    /** Meters, the object's own, as a summit's. */
    val elevation: Double?,
    val description: String,
    /** HTML of the Wikipedia article's beginning. */
    val wikiDescription: String,
) {
    companion object {
        // feature::Internet: Unknown, Wlan, Terminal, Wired, Yes, No.
        private const val INTERNET_UNKNOWN = 0
        private const val INTERNET_NO = 5

        /** The layout of WearMap::GetPickedInfo; null for an empty buffer. */
        fun read(bytes: ByteArray): PlaceInfo? {
            if (bytes.isEmpty()) return null
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            val title = buffer.string()
            val secondaryTitle = buffer.string()
            val types = buffer.string()
            val cuisines = buffer.string()
            val openingHours = buffer.string()
            val phones = List(buffer.int) { buffer.string() }
            val operatorName = buffer.string()
            val level = buffer.string()
            val wheelchair = buffer.string()
            val internet = buffer.get().toInt()
            val hasAtm = buffer.get().toInt() != 0
            val elevation = buffer.string().toDoubleOrNull()
            return PlaceInfo(
                title = title,
                secondaryTitle = secondaryTitle,
                types = types,
                cuisines = cuisines,
                openingHours = openingHours,
                phones = phones,
                operatorName = operatorName,
                level = level,
                wheelchair = wheelchair,
                hasInternet = if (internet == INTERNET_UNKNOWN) null else internet != INTERNET_NO,
                hasAtm = hasAtm,
                elevation = elevation,
                description = buffer.string(),
                wikiDescription = buffer.string(),
            )
        }
    }
}

/** A place the search found, as a row of the phone's results (wearable::FoundPlace). */
internal data class FoundPlace(
    val name: String,
    /** Localized, as "Cafe". */
    val type: String,
    val address: String,
    val lat: Double,
    val lon: Double,
    /** By its opening hours now; unknown hours are not closed. */
    val isClosed: Boolean,
    /** A map object with a page, not coordinates typed as the query. */
    val isObject: Boolean,
) {
    companion object {
        /** The layout of WearSearchJni.cpp. */
        fun read(bytes: ByteArray): List<FoundPlace> {
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return List(buffer.int) {
                FoundPlace(
                    name = buffer.string(),
                    type = buffer.string(),
                    address = buffer.string(),
                    lat = buffer.double,
                    lon = buffer.double,
                    isClosed = buffer.get().toInt() != 0,
                    isObject = buffer.get().toInt() != 0,
                )
            }
        }
    }
}

/** A map of the catalog not on the watch, by its file name, with its localized name and size. */
internal data class MissingMap(val id: String, val name: String, val sizeBytes: Long) {
    companion object {
        /** The layout of WearMap::GetMissingMapAt. */
        fun read(bytes: ByteArray): MissingMap? {
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            if (buffer.get().toInt() == 0) return null
            return MissingMap(buffer.string(), buffer.string(), buffer.double.toLong())
        }
    }
}

/** A place on the map the screens show: the selected one, with its object when it is one. */
internal data class SelectedPlace(
    val name: String?,
    val lat: Double,
    val lon: Double,
    val isObject: Boolean = false,
    /** A point of the planned route: its card offers to remove it. */
    val routePoint: Navigator.Point? = null,
    val pointKind: Navigator.PointKind? = null,
    /** The point the direction to which is shown, by its mark: its card offers to clear it. */
    val isDirection: Boolean = false,
    /** By a long tap: moving the map then goes on choosing, the mark over the point (AppState.startPicking). */
    val isLongTapped: Boolean = false,
    /** Tells one selection from the next of the same place, so that late answers about the old one are dropped. */
    val id: Long = nextId++,
) {
    /** On the map already: the selection needs no other. */
    val hasMark: Boolean get() = routePoint != null || isDirection

    private companion object {
        var nextId = 0L
    }
}

internal fun ByteBuffer.string(): String {
    val bytes = ByteArray(int)
    get(bytes)
    return String(bytes, Charsets.UTF_8)
}
