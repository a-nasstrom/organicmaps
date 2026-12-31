package app.organicmaps.wear.route

import android.content.Context
import app.organicmaps.wear.R
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.core.WearStrings
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * What may lie ahead on a route (wearable::AheadKind, in its order), named by the map's type or by a string. The places
 * of the map have its icons ([app.organicmaps.wear.map.MapIcon]), the others a [sign].
 */
internal enum class AheadKind(private val type: String?, val sign: Int? = null, private val title: Int = 0) {
    WATER("amenity-drinking_water"),
    TOILETS("amenity-toilets"),
    SHELTER("amenity-shelter"),
    HUT("tourism-wilderness_hut"),
    VIEWPOINT("tourism-viewpoint"),
    PEAK("natural-peak"),
    MARK(null, R.drawable.ic_mark, R.string.core_my_places),
    STOP(null, R.drawable.ic_route_add_stop, R.string.watch_stop),
    FINISH(null, R.drawable.ic_route_finish, R.string.watch_finish),
    ;

    /** The stops and the finish have their own notices. */
    val isOfRoute: Boolean get() = this == STOP || this == FINISH

    fun title(context: Context): String = type?.let(WearStrings::localizedType) ?: context.getString(title)
}

/** A place ahead, `routeMeters` along the route from its start. */
internal data class AheadPoint(
    val kind: AheadKind,
    val name: String,
    val lat: Double,
    val lon: Double,
    val routeMeters: Double,
) {
    /** Its own name, the stop's or the destination's, else its kind's. */
    fun title(context: Context, routeName: String? = null): String {
        val kindTitle = kind.title(context)
        return when {
            !routeName.isNullOrEmpty() -> "$kindTitle • $routeName"

            name.isEmpty() -> kindTitle

            // A number alone names nothing to the user (a shelter's "1"): with its kind.
            name.all(Char::isDigit) -> "$kindTitle $name"

            else -> name
        }
    }

    companion object {
        /** The layout of WearRouter::FindAhead; nothing for an empty buffer. */
        fun readAll(bytes: ByteArray): List<AheadPoint> {
            if (bytes.isEmpty()) return emptyList()
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return List(buffer.int) {
                AheadPoint(
                    kind = AheadKind.entries[buffer.int],
                    name = buffer.text(),
                    lat = buffer.double,
                    lon = buffer.double,
                    routeMeters = buffer.double,
                )
            }
        }
    }
}

/** What lies ahead on the route being followed, ordered along it, and which of it was told as it came near. */
internal class Ahead(
    val points: List<AheadPoint> = emptyList(),
    private val findNear: (DoubleArray, Int, Double) -> Int = { meters, first, passed ->
        RouterNative.nativeNearPlace(meters, first, passed)
    },
) {
    private val places = points.filterNot { it.kind.isOfRoute }
    private val placeMeters = DoubleArray(places.size) { places[it].routeMeters }
    private var toldCount = 0

    /** The place to tell now as it is near, by the core's choice; each once. */
    fun takeNear(passedMeters: Double): AheadPoint? {
        val near = findNear(placeMeters, toldCount, passedMeters)
        if (near < 0) return null
        toldCount = near + 1
        return places[near]
    }

    /** A place just passed stays a few steps. */
    fun upcoming(passedMeters: Double): List<AheadPoint> = points.filter { it.routeMeters >= passedMeters - PASSED_M }

    /**
     * What matters most on the way, in this order of importance (the watchOS app's choice): the next water, toilets and
     * two sights, else the next stop or the finish; as they come along the route.
     */
    fun highlights(passedMeters: Double): List<AheadPoint> {
        val upcoming = upcoming(passedMeters)
        val picked =
            listOfNotNull(
                upcoming.firstOrNull { it.kind == AheadKind.WATER },
                upcoming.firstOrNull { it.kind == AheadKind.TOILETS },
            ) + upcoming.filter { it.kind in SIGHTS }.take(2)
        return picked
            .ifEmpty { listOfNotNull(upcoming.firstOrNull { it.kind.isOfRoute }) }
            .sortedBy { it.routeMeters }
    }

    private companion object {
        const val PASSED_M = 20.0
        val SIGHTS =
            setOf(AheadKind.VIEWPOINT, AheadKind.PEAK, AheadKind.HUT, AheadKind.SHELTER, AheadKind.MARK)
    }
}
