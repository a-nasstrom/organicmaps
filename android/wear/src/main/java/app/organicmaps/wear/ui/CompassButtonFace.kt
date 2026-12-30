package app.organicmaps.wear.ui

import android.graphics.Matrix
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.graphics.Typeface
import androidx.annotation.VisibleForTesting
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path as ComposePath
import androidx.compose.ui.graphics.asComposePath
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.graphics.drawscope.translate
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.stringResource
import app.organicmaps.wear.R
import app.organicmaps.wear.map.CompassFace
import java.text.BreakIterator
import kotlin.math.hypot

/**
 * The position button of a turned map, as on watchOS (CompassButtonFace): the letters of the side the top of the watch
 * looks at, by the rim the needle's ends, red at the north and white at the south, each in two tones.
 */
@Composable
internal fun CompassButtonFace(face: CompassFace) {
    val names = SIDES.map { stringResource(it) }
    val height = with(LocalDensity.current) { MAP_CIRCLE.toPx() }
    val letters = remember(names, height) { CompassLetters(names, height) }
    val color = palette.primaryText
    Canvas(Modifier.size(MAP_CIRCLE)) {
        // Right to left too: a turn is not mirrored.
        rotate(face.turn.toFloat()) { drawEnd(NORTH_LIGHT, NORTH_DARK) }
        rotate(face.turn + HALF_TURN) { drawEnd(SOUTH_DARK, SOUTH_LIGHT) }
        translate(center.x, center.y) { drawPath(letters.paths[face.side].asComposePath(), color) }
    }
}

// An end of the needle at the top: its left half in one tone, the right one in the other.
private fun DrawScope.drawEnd(left: Color, right: Color) {
    val tip = Offset(center.x, size.height * END_MARGIN)
    val base = tip.y + size.height * END_HEIGHT
    for ((side, color) in listOf(-1 to left, 1 to right)) {
        val half =
            ComposePath().apply {
                moveTo(tip.x, tip.y)
                lineTo(tip.x + side * size.height * END_WIDTH / 2, base)
                lineTo(tip.x, base)
                close()
            }
        drawPath(half, color)
    }
}

/**
 * The outlines of the eight sides' letters around their middles in a button of that height: of one size for one letter
 * and of a smaller one for two, both smaller in a language whose widest would come to the needle's ends.
 */
@VisibleForTesting
internal class CompassLetters(names: List<String>, height: Float) {
    val paths: List<Path>

    init {
        val areTwo = names.map(::hasTwo)
        val outlines = names.mapIndexed { i, name -> outline(name, height * if (areTwo[i]) TWO else ONE) }
        val scales =
            areTwo.distinct().associateWith { two ->
                val widest = outlines.filterIndexed { i, _ -> areTwo[i] == two }.maxOf(::radius)
                minOf(1f, height * REACH / widest)
            }
        paths =
            outlines.mapIndexed { i, path ->
                val scale = scales.getValue(areTwo[i])
                path.apply { transform(Matrix().apply { setScale(scale, scale) }) }
            }
    }

    private fun outline(name: String, size: Float): Path {
        val paint =
            Paint(Paint.ANTI_ALIAS_FLAG).apply {
                typeface = Typeface.DEFAULT_BOLD
                textSize = size
            }
        val path = Path()
        paint.getTextPath(name, 0, name.length, 0f, 0f, path)
        val bounds = path.bounds()
        return path.apply { offset(-bounds.centerX(), -bounds.centerY()) }
    }

    // From the button's middle to the farthest corner of the letters.
    private fun radius(path: Path): Float = path.bounds().let { hypot(it.width() / 2, it.height() / 2) }

    private fun Path.bounds() = RectF().also { computeBounds(it, true) }

    // More than one, as the user sees them: an accent is not a letter of its own.
    private fun hasTwo(name: String): Boolean = BreakIterator.getCharacterInstance().run {
        setText(name)
        next() < name.length
    }
}

private val SIDES =
    listOf(
        R.string.watch_compass_n,
        R.string.watch_compass_ne,
        R.string.watch_compass_e,
        R.string.watch_compass_se,
        R.string.watch_compass_s,
        R.string.watch_compass_sw,
        R.string.watch_compass_w,
        R.string.watch_compass_nw,
    )

private const val HALF_TURN = 180f

// Shares of the button's height, as on watchOS.
private const val ONE = 0.38f
private const val TWO = 0.27f
private const val END_MARGIN = 0.04f
private const val END_WIDTH = 0.14f
private const val END_HEIGHT = 0.13f

// How far from the middle the letters may come: a point short of the ends, wherever they are.
private const val REACH = 0.3f

private val NORTH_LIGHT = Color(0xFFF0574A)
private val NORTH_DARK = Color(0xFFC9382B)
private val SOUTH_DARK = Color(0xFFC7C7C7)
private val SOUTH_LIGHT = Color(0xFFF5F5F5)
