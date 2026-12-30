package app.organicmaps.wear.map

import app.organicmaps.wear.core.CompassNative
import kotlin.math.abs

/**
 * What the position button of a turned map shows: the [side] of the world the top of the watch looks at, 0 the north,
 * then clockwise by 45°, and the [turn] of the needle's ends, degrees clockwise. Changed seldom: the button is drawn
 * anew with it.
 */
internal data class CompassFace(val side: Int, val turn: Int) {
    companion object {
        /** The face for the north there on the screen, degrees clockwise from its top, after the [shown] one. */
        fun at(north: Double, shown: CompassFace?) = CompassFace(
            CompassNative.nativeSide(north, shown?.side ?: -1),
            CompassNative.nativeTurn(north, shown?.turn ?: -1),
        )
    }
}

/** Where the north is from the watch by the compass, whichever way the map is turned; without one, the map's north. */
internal class NorthOnScreen {
    /** The position button's compass while the map turns. */
    var face: CompassFace? = null
        private set

    /** By degrees, clockwise, for the arrows of the guidance. */
    var degrees = 0.0
        private set

    /** Whether something of them changed. */
    fun update(north: Double, showsFace: Boolean): Boolean {
        val shown = face
        face = if (showsFace) CompassFace.at(north, shown) else null
        // Less than a degree is not seen on an arrow.
        val turnsArrows = abs(MapCamera.angleDifference(degrees, north)) >= 1
        if (turnsArrows) degrees = north
        return turnsArrows || face != shown
    }
}
