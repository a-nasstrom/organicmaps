package app.organicmaps.wear.ui

import androidx.compose.runtime.Composable
import androidx.compose.ui.res.stringResource
import app.organicmaps.wear.R
import app.organicmaps.wear.map.PickedPoint

/** What is under the mark while a point is chosen, in words, also before the first answer. */
@Composable
internal fun pickedTitle(picked: PickedPoint?): String = when {
    picked != null && picked.name.isNotEmpty() -> picked.name
    picked?.kind == PickedPoint.Kind.JUNCTION -> stringResource(R.string.watch_junction)
    picked?.kind == PickedPoint.Kind.DIRECTION -> stringResource(R.string.watch_direction)
    else -> stringResource(R.string.core_placepage_unknown_place)
}
