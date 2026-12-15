package app.organicmaps.wear.ui

import androidx.compose.foundation.basicMarquee
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnScope
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.TransformationSpec
import androidx.wear.compose.material3.lazy.transformedHeight

/**
 * The rows of a list. Each row shrinks and narrows toward the round screen's top and bottom edges, as the system's
 * lists do (Material 3's surface transformations), so that a small screen shows whole rows rather than cut ones.
 */
internal class ListRows(private val column: TransformingLazyColumnScope, private val spec: TransformationSpec) {
    fun row(content: @Composable (Modifier, SurfaceTransformation) -> Unit) {
        column.item {
            content(Modifier.fillMaxWidth().transformedHeight(this, spec), SurfaceTransformation(spec))
        }
    }

    /** Text without a surface: it keeps its size, as the watchOS app's list text. */
    fun plain(content: @Composable () -> Unit) {
        column.item { content() }
    }
}

/** A row's title in one line running along it rather than cut or wrapped, as MarqueeText in the watchOS app. */
@Composable
internal fun Marquee(text: String) {
    Text(text, maxLines = 1, modifier = Modifier.basicMarquee())
}

@Composable
internal fun MarqueeLine(text: String, style: TextStyle, color: Color) {
    Text(text, style = style, color = color, maxLines = 1, modifier = Modifier.basicMarquee())
}
