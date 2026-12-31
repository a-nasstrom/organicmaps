package app.organicmaps.wear.map

/** What the glides of the map and of the position's mark have come to (wearable::GlidePicture), in the core's order. */
internal class GlidePicture(camera: MapCamera, mark: PositionMark?, latest: Pair<Double, Double>?) {
    val values = doubleArrayOf(
        camera.lat,
        camera.lon,
        camera.zoom,
        camera.heading,
        camera.centerOffsetXPx.toDouble(),
        camera.centerOffsetYPx.toDouble(),
        camera.tilt.degrees,
        mark?.lat ?: Double.NaN,
        mark?.lon ?: Double.NaN,
        // Where the mark glides to.
        latest?.first ?: mark?.lat ?: Double.NaN,
        latest?.second ?: mark?.lon ?: Double.NaN,
        mark?.accuracyMeters ?: 0.0,
        mark?.dotRadius?.toDouble() ?: 0.0,
        mark?.arrowSize?.toDouble() ?: 0.0,
        mark?.arrowOffset?.toDouble() ?: 0.0,
        // From the north.
        (mark?.angle?.toDouble() ?: 0.0) + camera.heading,
        mark?.edge?.toDouble() ?: 0.0,
        if (mark?.isDimmed == true) 1.0 else 0.0,
    )
}

/** What the glides go by until any news (wearable::GlideAim), in the core's order. */
internal data class GlideAim(
    /** Of nativeMapTurn. */
    val turn: Int,
    val isOuting: Boolean,
    val isFollowing: Boolean,
    val isMapTurned: Boolean,
    val mapHeading: Double,
    val routeCourse: Double,
    val view: View,
) {
    val values get() = doubleArrayOf(
        turn.toDouble(),
        if (isOuting) 1.0 else 0.0,
        if (isFollowing) 1.0 else 0.0,
        if (isMapTurned) 1.0 else 0.0,
        mapHeading,
        routeCourse,
        view.ordinal.toDouble(),
    )
}

/** The screen in pixels (wearable::GlideScreen), in the core's order. */
internal class GlideScreen(widthPx: Int, heightPx: Int, isRound: Boolean, density: Float, tileSizePx: Int) {
    val values = doubleArrayOf(
        widthPx.toDouble(),
        heightPx.toDouble(),
        if (isRound) 1.0 else 0.0,
        density.toDouble(),
        tileSizePx.toDouble(),
    )
}
