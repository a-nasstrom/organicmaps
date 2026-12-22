package app.organicmaps.wear.ui

import app.organicmaps.wear.core.WearMapNative

/**
 * A double tap at a point of the screen, in pixels, toggles two zooms (wearable::screen::GetDoubleTapZoom), as
 * MapModel.doubleTap on watchOS: in, around the tapped point (around the position while the map follows it); out,
 * around the position, or to the overview of a route shown and not followed here.
 */
internal fun AppState.doubleTap(x: Float, y: Float) {
    val from = model.zoomTarget
    val target = WearMapNative.nativeDoubleTapZoom(from)
    val point = if (target > from && !model.isFollowing) model.coordinateAt(x, y) else null
    val route = if (target < from) shownRouteLine else null
    when {
        point != null -> {
            model.slideTo(point.first, point.second)
            model.returnLater()
        }

        route != null -> {
            model.showAll(route)
            return
        }

        target < from && model.lastLocation != null -> model.showMyPosition()
    }
    model.zoomTo(target)
}
