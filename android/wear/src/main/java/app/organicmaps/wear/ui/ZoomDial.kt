package app.organicmaps.wear.ui

import android.content.res.Configuration
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.graphics.RectangleShape
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalDensity
import app.organicmaps.wear.R
import app.organicmaps.wear.map.ZOOM_PLACE_SIZE
import app.organicmaps.wear.route.wantedPoint

/**
 * The zoom button, a setting, next to "my position" ([top]): a tap opens the + and the - after it, which stay while the
 * map is zoomed and moved; the button, a cross then, folds them. The core places all three among the other controls and
 * tells when there is no room (wearable::screen::GetZoomDial): it is not shown then.
 */
@Composable
internal fun BoxScope.ZoomDial(state: AppState, top: TopPlaces) {
    val isOn = state.settings.zoomButtons
    val density = LocalDensity.current
    val target = touchTarget()
    DisposableEffect(isOn, density, top) {
        val request =
            with(density) { floatArrayOf(top.right.x.toPx(), top.right.y.toPx(), target.toPx(), MAP_CIRCLE.toPx()) }
        state.model.fit.setZoomDial(request.takeIf { isOn })
        onDispose {
            // The screen dims.
            state.model.fit.setZoomDial(null)
            state.openZoomDial(false)
        }
    }
    // Another card, route or place on the map: folded.
    LaunchedEffect(state.shownCards) { state.openZoomDial(false) }
    val places = state.zoomDial ?: return
    // Not among the controls by its own frames: the core has placed it (MapFit).
    CompositionLocalProvider(LocalMapControls provides null) { ZoomDial(state, places) }
}

@Composable
private fun BoxScope.ZoomDial(state: AppState, places: FloatArray) {
    val screen = LocalConfiguration.current
    val watch = watchDensity()
    // The circles are drawn as those of the other buttons, in the screens' own scale.
    val scale = LocalDensity.current.density / watch.density
    val dialPlaces = remember(places, screen, watch) { ZoomPlaces(places, screen, watch.density) }
    val tint = palette.primaryText
    val look =
        DialLook(
            opener = R.drawable.ic_zoom,
            disc = MAP_CIRCLE * scale,
            icon = MAP_ICON * scale,
            colors = DiscColors(mapCircleSurface(state.isDarkMap), mapCircleRim(state.isDarkMap)),
            target = if (screen.isScreenRound) CircleShape else RectangleShape,
            staysOpen = true,
        )
    val content =
        SpeedDialContent(
            "zoom",
            R.string.watch_zoom,
            listOf(
                SpeedDialAction(0, R.drawable.ic_plus, R.string.zoom_in, tint, perform = state.model::zoomIn),
                SpeedDialAction(1, R.drawable.ic_minus, R.string.zoom_out, tint, perform = state.model::zoomOut),
            ),
            look,
            hasMain = false,
        )
    InDensity(watch) { Dial(content, dialPlaces, state.isZoomDialOpen, state::openZoomDial) }
}

// The core's, in pixels: the target's middle, then the circle's, for the button, the + and the -.
private class ZoomPlaces(px: FloatArray, screen: Configuration, density: Float) : DialPlaces {
    private val all =
        px.toList().chunked(ZOOM_PLACE_SIZE).map { at ->
            val (x, y) = at.map { it / density }
            val (circleX, circleY) = at.drop(2).map { it / density }
            SpeedDialPlaces.Place(
                x - screen.screenWidthDp / 2f,
                y - screen.screenHeightDp / 2f,
                shiftX = circleX - x,
                shiftY = circleY - y,
            )
        }
    override val main = all.first()
    override val actions = all.drop(1)
}

// What is told or chosen over the map.
private val AppState.shownCards: List<Any?>
    get() =
        listOf(
            selection != null,
            isPlaceDialOpen,
            trails.preview != null,
            trails.way != null,
            navigator.phase,
            navigator.wantedPoint != null,
            isShowingPhoneRoute,
            missingMap,
            model.picking.isActive,
        )
