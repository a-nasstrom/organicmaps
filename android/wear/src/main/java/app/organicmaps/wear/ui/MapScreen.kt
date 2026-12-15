package app.organicmaps.wear.ui

import android.view.HapticFeedbackConstants
import android.view.ViewConfiguration
import androidx.compose.foundation.background
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.rotary.onRotaryScrollEvent
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import app.organicmaps.wear.R
import app.organicmaps.wear.map.MapSurfaceView
import kotlin.math.floor

/**
 * The map with its buttons, as the watchOS app's MapScreen: the menu at the top left, the position at the top right,
 * the zoom buttons on the right when the setting asks for them, a shade under the clock. The crown or the bezel zooms
 * with a tick at every half level.
 */
@Composable
internal fun MapScreen(state: AppState, onMenu: () -> Unit) {
    val view = LocalView.current
    val scrollFactor = ViewConfiguration.get(LocalContext.current).scaledVerticalScrollFactor
    val focus = remember { FocusRequester() }
    BoxWithConstraints(
        modifier =
            Modifier
                .fillMaxSize()
                .onRotaryScrollEvent { event ->
                    // Clockwise zooms in, as the Digital Crown does; a quarter level per step of the crown.
                    val before = state.model.zoom
                    state.model.zoomBy((event.verticalScrollPixels / scrollFactor * ZOOM_PER_ROTARY_STEP).toDouble())
                    if (floor(state.model.zoom / TICK_ZOOM) != floor(before / TICK_ZOOM)) {
                        view.performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
                    }
                    true
                }.focusRequester(focus)
                .focusable(),
    ) {
        AndroidView(
            factory = { context -> MapSurfaceView(context, state.renderer, state.model) },
            modifier = Modifier.fillMaxSize(),
        )
        if (!state.isAmbient) MapButtons(state, maxWidth, maxHeight, onMenu)
    }
    LaunchedEffect(Unit) { focus.requestFocus() }
}

// The shade under the clock and the buttons over the map, not drawn with the wrist down.
@Composable
private fun BoxScope.MapButtons(state: AppState, width: Dp, height: Dp, onMenu: () -> Unit) {
    // A shade under the clock and the buttons, as the watch's own map apps have: the time reads over a light map.
    Box(
        Modifier
            .fillMaxWidth()
            .height(SHADE_HEIGHT)
            .background(
                Brush.verticalGradient(
                    listOf(
                        Color.Black.copy(alpha = if (state.isDarkMap) DARK_SHADE else LIGHT_SHADE),
                        Color.Transparent,
                    ),
                ),
            ),
    )
    // The buttons' centers at 45 degrees inside the round screen, their small circles clear of the rim.
    val diagonal = (minOf(width, height) / 2 - BUTTON_CIRCLE / 2 - RIM) * COS_45
    MapIconButton(
        icon = painterResource(R.drawable.ic_menu),
        description = stringResource(R.string.menu),
        isDarkMap = state.isDarkMap,
        modifier = Modifier.centeredAt(width / 2 - diagonal, height / 2 - diagonal),
        onClick = onMenu,
    )
    MapButton(
        description =
            stringResource(if (state.settings.compass) R.string.watch_compass else R.string.p2p_your_location),
        isDarkMap = state.isDarkMap,
        modifier = Modifier.centeredAt(width / 2 + diagonal, height / 2 - diagonal),
        onClick = state.model::tapPositionButton,
    ) {
        PositionButtonFace(state.north, state.settings.compass, state.isFollowing)
    }
    if (state.settings.zoomButtons) {
        // Their 48 dp targets one under the other, on the right edge.
        Column(modifier = Modifier.align(Alignment.CenterEnd)) {
            MapIconButton(
                painterResource(R.drawable.ic_plus),
                stringResource(R.string.zoom_in),
                state.isDarkMap,
                onClick = state.model::zoomIn,
            )
            MapIconButton(
                painterResource(R.drawable.ic_minus),
                stringResource(R.string.zoom_out),
                state.isDarkMap,
                onClick = state.model::zoomOut,
            )
        }
    }
}

// A 48 dp target with its center at the point.
private fun Modifier.centeredAt(x: Dp, y: Dp) = offset(x - TARGET / 2, y - TARGET / 2)

private val TARGET = 48.dp
private val BUTTON_CIRCLE = 32.dp
private val RIM = 4.dp
private val SHADE_HEIGHT = 64.dp
private const val COS_45 = 0.7071f
private const val ZOOM_PER_ROTARY_STEP = 0.25f
private const val TICK_ZOOM = 0.5

// MapScreen.swift: black at 55 % under the clock on the light map, 35 % on the dark one.
private const val LIGHT_SHADE = 0.55f
private const val DARK_SHADE = 0.35f
