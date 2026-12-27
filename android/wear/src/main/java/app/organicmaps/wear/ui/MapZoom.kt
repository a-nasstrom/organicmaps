package app.organicmaps.wear.ui

import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.MapCamera
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.coordinateAt
import kotlin.math.roundToInt

/** The +/- buttons: one level in or out, smoothly, as the phone's buttons zoom. */
internal fun MapModel.zoomIn() = zoomStep(1.0)

internal fun MapModel.zoomOut() = zoomStep(-1.0)

private fun MapModel.zoomStep(step: Double) =
    zoomTo((zoomTarget.roundToInt() + step).coerceIn(MapCamera.MIN_ZOOM, MapCamera.MAX_ZOOM))

/**
 * A double tap at a point of the screen, in pixels, toggles two zooms (wearable::screen::GetDoubleTapZoom), as
 * MapModel.doubleTap on watchOS: in, the tapped point in the middle, as after a drag (navigating, the map comes back by
 * itself); out, around the position, or to the overview of a route shown and not followed here. While a point is
 * chosen, the tapped one comes under the mark, and out is around the mark.
 */
internal fun AppState.doubleTap(x: Float, y: Float) {
    val from = model.zoomTarget
    val shownRoute = shownRouteLine
    val target = WearMapNative.nativeDoubleTapZoom(from, shownRoute != null && model.isAreaShown)
    val point = if (target > from) model.coordinateAt(x, y) else null
    val leavesPlace = target < from && !model.picking.isActive
    val route = if (leavesPlace) shownRoute else null
    when {
        point != null -> {
            model.slideTo(point.first, point.second)
            model.returnLater()
        }

        route != null -> {
            // First: the fit publishes the new camera, and the ring with it.
            model.zoomedByHand()
            model.showAll(route)
            return
        }

        leavesPlace && model.lastLocation != null -> model.showMyPosition()
    }
    model.zoomTo(target)
}
