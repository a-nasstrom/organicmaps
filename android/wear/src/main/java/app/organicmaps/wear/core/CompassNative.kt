package app.organicmaps.wear.core

/**
 * The compass on the position button (wearable/position_heading.hpp): WearCompassJni.cpp, as WatchHeading's on watchOS.
 * [north] is where the north is on the screen, degrees clockwise from its top; what is shown now is -1 at first.
 */
internal object CompassNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** The side of the world the top of the watch looks at: 0 the north, then clockwise by 45°. */
    @JvmStatic
    external fun nativeSide(north: Double, shownSide: Int): Int

    /** The turn of the needle's ends by steps of 5°. */
    @JvmStatic
    external fun nativeTurn(north: Double, shownTurn: Int): Int
}
