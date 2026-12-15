package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnScope
import androidx.wear.compose.material3.SurfaceTransformation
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
