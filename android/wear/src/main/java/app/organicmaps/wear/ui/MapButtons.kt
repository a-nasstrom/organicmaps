package app.organicmaps.wear.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.painter.Painter
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ProgressIndicatorDefaults
import kotlin.math.PI

/**
 * A button over the map, as the watchOS app's: a small dark circle in the middle of a 48 dp target (Wear app quality,
 * WO-V2) or nearer to the screen's edge in it ([MapPlace]), darker on the light map, outlined brighter on the dark one.
 */
@Composable
internal fun MapButton(
    description: String,
    isDarkMap: Boolean,
    place: MapPlace,
    onClick: () -> Unit,
    content: @Composable () -> Unit,
) {
    Box(
        modifier =
            place.modifier
                .size(touchTarget())
                .semantics { contentDescription = description }
                .clickable(role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        MapCircle(isDarkMap, Modifier.offset(place.shift.x, place.shift.y), content)
    }
}

/** Where a button over the map is, [shift] from its target's middle to that of what is drawn. */
internal class MapPlace(val modifier: Modifier, val shift: DpOffset)

/** What of a [MapButton] is drawn. */
@Composable
internal fun MapCircle(isDarkMap: Boolean, modifier: Modifier = Modifier, content: @Composable () -> Unit) {
    Box(
        modifier =
            modifier
                .size(MAP_CIRCLE)
                .overMap()
                .background(mapCircleSurface(isDarkMap), CircleShape)
                .border(1.dp, mapCircleRim(isDarkMap), CircleShape),
        contentAlignment = Alignment.Center,
    ) {
        content()
    }
}

@Composable
internal fun mapCircleSurface(isDarkMap: Boolean) =
    palette.panel.copy(alpha = if (isDarkMap) DARK_ALPHA else LIGHT_ALPHA)

@Composable
internal fun mapCircleRim(isDarkMap: Boolean) = palette.primaryText.copy(alpha = if (isDarkMap) DARK_RIM else LIGHT_RIM)

@Composable
internal fun MapIconButton(
    icon: Painter,
    description: String,
    isDarkMap: Boolean,
    place: MapPlace,
    onClick: () -> Unit,
) {
    MapButton(description, isDarkMap, place, onClick) {
        MapIcon(icon)
    }
}

@Composable
internal fun MapIcon(icon: Painter) =
    Icon(icon, contentDescription = null, tint = palette.primaryText, modifier = Modifier.size(MAP_ICON))

/**
 * The position button's face (CompassNeedle): red north and white south in two tones each, pointing where the north
 * is; with the compass off, the location arrow, filled while the map follows the position.
 */
@Composable
internal fun PositionButtonFace(north: Float, showsCompass: Boolean, isFollowing: Boolean) {
    if (showsCompass) {
        Canvas(Modifier.size(NEEDLE_WIDTH, NEEDLE_HEIGHT).rotate(north)) {
            val w = size.width / 2
            val h = size.height / 2
            val c = Offset(w, h)

            fun facet(tip: Float, side: Float, color: Color) {
                val path =
                    Path().apply {
                        moveTo(c.x, tip)
                        lineTo(c.x + side, c.y)
                        lineTo(c.x, c.y)
                        close()
                    }
                drawPath(path, color)
            }
            facet(0f, -w, NORTH_LIGHT)
            facet(0f, w, NORTH_DARK)
            facet(size.height, -w, SOUTH_DARK)
            facet(size.height, w, SOUTH_LIGHT)
        }
    } else {
        val color = palette.primaryText
        Canvas(Modifier.size(ARROW)) {
            val s = size.width / 2
            val path =
                Path().apply {
                    // SF Symbols' location: an arrow pointing up and right.
                    moveTo(s + s, 0f)
                    lineTo(0f, s - s * ARROW_BACK)
                    lineTo(s - s * ARROW_NOTCH, s + s * ARROW_NOTCH)
                    lineTo(s + s * ARROW_BACK, s + s)
                    close()
                }
            if (isFollowing) {
                drawPath(path, color)
            } else {
                drawPath(path, color, style = Stroke(width = 1.5.dp.toPx()))
            }
        }
    }
}

/**
 * The position is looked for: a ring turning by the edge of its button, the face smaller inside it, as on watchOS.
 * Still when nothing may move on and on, of dashes then: an arc would look like something half done.
 */
@Composable
internal fun Locating(face: @Composable () -> Unit) {
    val color = palette.primaryText
    Box(Modifier.size(MAP_CIRCLE), contentAlignment = Alignment.Center) {
        if (LocalMovesOn.current) {
            CircularProgressIndicator(
                Modifier.fillMaxSize(),
                colors = ProgressIndicatorDefaults.colors(indicatorColor = color, trackColor = Color.Transparent),
                strokeWidth = RING,
            )
        } else {
            Canvas(Modifier.fillMaxSize()) {
                val radius = (size.width - RING.toPx()) / 2
                val dash = (PI * radius / DASHES).toFloat()
                val stroke = Stroke(RING.toPx(), pathEffect = PathEffect.dashPathEffect(floatArrayOf(dash, dash)))
                drawCircle(color, radius, style = stroke)
            }
        }
        Box(Modifier.graphicsLayer(scaleX = FACE_IN_RING, scaleY = FACE_IN_RING)) { face() }
    }
}

private val RING = 2.5.dp
private const val DASHES = 10
private const val FACE_IN_RING = 0.8f

internal val MAP_CIRCLE = 32.dp
internal val MAP_ICON = 18.dp
private val ARROW = 12.dp

// CompassNeedle's shape, smaller: the button sits over the map.
private val NEEDLE_WIDTH = 6.dp
private val NEEDLE_HEIGHT = 20.dp
private val NORTH_LIGHT = Color(0xFFF0574A)
private val NORTH_DARK = Color(0xFFC9382B)
private val SOUTH_DARK = Color(0xFFC7C7C7)
private val SOUTH_LIGHT = Color(0xFFF5F5F5)
private const val ARROW_BACK = 0.1f
private const val ARROW_NOTCH = 0.05f
private const val LIGHT_ALPHA = 0.65f
private const val DARK_ALPHA = 0.5f
private const val LIGHT_RIM = 0.2f
private const val DARK_RIM = 0.35f
