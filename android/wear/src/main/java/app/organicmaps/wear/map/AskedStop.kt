package app.organicmaps.wear.map

import android.os.SystemClock
import app.organicmaps.wear.core.WearMapNative

/** The card asks whether to skip a stop passed by; the card's upper edge on the screen. */
internal data class AskedStop(val lat: Double, val lon: Double, val cardTopPx: Double)

/** A card where the followed position is: of a stop asked about, or of a way back built on the way. */
internal data class CardOnTheWay(val stop: AskedStop? = null)

/** The map is zoomed out once for an [AskedStop] to be seen over the card, and back with the answer. */
internal class AskedZoom(private val zooming: MapZooming, private val map: MapFit.Host, private val isRound: Boolean) {
    private var before: Double? = null
    private var askedAt = 0L

    val isOut: Boolean get() = before != null

    /** The zoom to go to for the [stop], or after it; null to stay. The [position] is null while not followed. */
    fun change(stop: AskedStop?, position: Pair<Double, Double>?, heading: Double, panelWidth: Double): Double? =
        if (stop != null) out(stop, position, heading, panelWidth) else back().takeIf { position != null }

    private fun out(stop: AskedStop, position: Pair<Double, Double>?, heading: Double, panelWidth: Double): Double? {
        val (lat, lon) = position ?: return null
        if (map.widthPx == 0 || map.tileSizePx == 0) return null
        askedAt = SystemClock.uptimeMillis()
        val from = zooming.target
        val target =
            WearMapNative.nativeAskedZoom(
                from,
                lat,
                lon,
                stop.lat,
                stop.lon,
                heading,
                map.widthPx,
                map.heightPx,
                isRound,
                panelWidth,
                stop.cardTopPx,
                map.tileSizePx,
                map.tiltRule.isBicycle,
                map.tiltRule.setting,
                zooming.secondsSinceByHand,
            )
        if (target == from) return null
        before = from
        return target
    }

    // None also when the user zoomed meanwhile.
    private fun back(): Double? {
        val zoom = before
        before = null
        return zoom?.takeIf { zooming.secondsSinceByHand * MS_PER_S > SystemClock.uptimeMillis() - askedAt }
    }

    private companion object {
        const val MS_PER_S = 1000.0
    }
}
