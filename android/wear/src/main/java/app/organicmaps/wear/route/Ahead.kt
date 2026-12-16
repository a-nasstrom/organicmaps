package app.organicmaps.wear.route

import android.content.Context
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearStrings
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** What may lie ahead on a route (wearable::AheadKind, in its order), named by the map's type or by a string. */
internal enum class AheadKind(val icon: Int, private val type: String?, private val title: Int = 0) {
    WATER(R.drawable.ic_ahead_water, "amenity-drinking_water"),
    TOILETS(R.drawable.ic_ahead_toilets, "amenity-toilets"),
    SHELTER(R.drawable.ic_ahead_shelter, "amenity-shelter"),
    HUT(R.drawable.ic_ahead_hut, "tourism-wilderness_hut"),
    VIEWPOINT(R.drawable.ic_ahead_viewpoint, "tourism-viewpoint"),
    PEAK(R.drawable.ic_ahead_peak, "natural-peak"),
    MARK(R.drawable.ic_heart_filled, null, R.string.core_my_places),
    STOP(R.drawable.ic_route_add_stop, null, R.string.watch_stop),
    FINISH(R.drawable.ic_route_finish, null, R.string.watch_finish),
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
                    name = ByteArray(buffer.int).also(buffer::get).decodeToString(),
                    lat = buffer.double,
                    lon = buffer.double,
                    routeMeters = buffer.double,
                )
            }
        }
    }
}

/** What lies ahead on the route being followed, ordered along it, and which of it was told as it came near. */
internal class Ahead(val points: List<AheadPoint> = emptyList()) {
    private val told = HashSet<Int>()

    /** Within 100 m of a place (the watchOS app's choice: some steps before); each once, not when passed already. */
    fun cameNear(passedMeters: Double): AheadPoint? {
        var near: AheadPoint? = null
        for ((index, point) in points.withIndex()) {
            val left = point.routeMeters - passedMeters
            // Ordered along the route: the rest is farther.
            if (left > NEAR_M) break
            if (told.add(index) && left > -PASSED_M && !point.kind.isOfRoute) near = point
        }
        return near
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
        const val NEAR_M = 100.0
        const val PASSED_M = 20.0
        val SIGHTS =
            setOf(AheadKind.VIEWPOINT, AheadKind.PEAK, AheadKind.HUT, AheadKind.SHELTER, AheadKind.MARK)
    }
}
