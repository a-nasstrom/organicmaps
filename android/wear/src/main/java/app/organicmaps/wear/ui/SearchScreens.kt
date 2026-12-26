package app.organicmaps.wear.ui

import android.annotation.SuppressLint
import android.app.RemoteInput
import android.content.Context
import android.view.inputmethod.EditorInfo
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.Text
import androidx.wear.input.RemoteInputIntentHelper
import androidx.wear.input.wearableExtender
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.FoundPlace
import app.organicmaps.wear.map.distanceText

/**
 * As the phone's search (SearchScreen in the watchOS app): a query typed or dictated in the system's input, the recent
 * ones and the categories with the phone's icons; each opens what is found.
 */
@Composable
internal fun SearchScreen(state: AppState, history: SearchHistory, onSearch: (String, Boolean) -> Unit) {
    val context = LocalContext.current
    val searchLabel = stringResource(R.string.search)
    val input =
        rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
            val text = result.data?.let { RemoteInput.getResultsFromIntent(it)?.getCharSequence(QUERY_KEY) }
            val query = text?.toString()?.trim().orEmpty()
            if (query.isNotEmpty()) {
                history.remember(query)
                onSearch(query, false)
            }
        }
    // The categories file is read on the first use: off the main thread.
    var categories by remember { mutableStateOf<List<Category>>(emptyList()) }
    LaunchedEffect(Unit) {
        state.maps.withCatalog({ WearMapNative.nativeCategoryKeys().mapNotNull { category(context, it) } }) {
            categories = it
        }
    }
    val historyTitle = stringResource(R.string.history)
    val categoriesTitle = stringResource(R.string.categories)
    ListScreen(searchLabel) {
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = { input.launch(searchInput(searchLabel)) },
                modifier = modifier,
                transformation = transformation,
                icon = { Icon(painterResource(R.drawable.ic_search), contentDescription = null) },
                label = { Marquee(searchLabel) },
            )
        }
        if (history.queries.isNotEmpty()) {
            section(historyTitle)
            history.queries.forEach { query -> recent(query, onSearch) }
        }
        section(categoriesTitle)
        categories.forEach { category ->
            row { modifier, transformation ->
                FilledTonalButton(
                    // As the phone: the category's name and a space is its query.
                    onClick = { onSearch(category.name + " ", true) },
                    modifier = modifier,
                    transformation = transformation,
                    icon = {
                        Image(painterResource(category.icon), contentDescription = null, modifier = Modifier.size(ICON))
                    },
                    label = { Marquee(category.name) },
                )
            }
        }
    }
}

/**
 * What was found, the nearest to the user first (to the map's center without a position) (SearchResultsScreen in the
 * watchOS app): the name, the kind and the address, how far, closed now in red; a tap shows the place on the map with
 * its card.
 */
@Composable
internal fun SearchResultsScreen(state: AppState, query: String, isCategory: Boolean, onShow: (FoundPlace) -> Unit) {
    var results by remember { mutableStateOf<List<FoundPlace>>(emptyList()) }
    var isFinished by remember { mutableStateOf(false) }
    DisposableEffect(query, isCategory) {
        val center = state.model.lat to state.model.lon
        state.renderer.search(query, isCategory, state.model.myPosition(), center) { found, finished ->
            results = found
            isFinished = finished
        }
        onDispose { state.renderer.cancelSearch() }
    }
    val notFound = stringResource(R.string.search_not_found)
    val closed = stringResource(R.string.closed)
    ListScreen(query.trim()) {
        results.forEach { found -> foundRow(state, found, closed, onShow) }
        if (!isFinished) {
            plain { Waiting(Modifier.size(PROGRESS)) }
        } else if (results.isEmpty()) {
            plain { PlainText(notFound) }
        }
    }
}

private fun ListRows.foundRow(state: AppState, found: FoundPlace, closed: String, onShow: (FoundPlace) -> Unit) {
    row { modifier, transformation ->
        // The kind and the address, as the phone's second line.
        val details =
            listOfNotNull(
                found.type.takeIf { found.name.isNotEmpty() && it.isNotEmpty() },
                found.address.takeIf { it.isNotEmpty() },
            ).joinToString(SEPARATOR)
        // Read at once, not at the end of a running line: how far; closed in red, unknown hours tell nothing.
        val distance = state.model.distanceText(found.lat, found.lon)
        val closedNow = closed.takeIf { found.isClosed }
        val status = detailsText(distance.orEmpty(), closedNow, palette.danger)
        val told =
            listOfNotNull(
                distance?.let { LocalContext.current.named(R.string.placepage_distance, it) },
                closedNow,
            ).joinToString(", ")
        FilledTonalButton(
            onClick = { onShow(found) },
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(found.name.ifEmpty { found.type }) },
            secondaryLabel =
                if (details.isEmpty() && status.isEmpty()) {
                    null
                } else {
                    {
                        Column {
                            if (details.isNotEmpty()) Marquee(details)
                            if (status.isNotEmpty()) Text(status, Modifier.said(told), maxLines = 1)
                        }
                    }
                },
        )
    }
}

private fun ListRows.recent(query: String, onSearch: (String, Boolean) -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = { onSearch(query, false) },
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_history), contentDescription = null) },
            label = { Marquee(query) },
        )
    }
}

private fun detailsText(details: String, closed: String?, closedColor: Color) = buildAnnotatedString {
    append(details)
    if (closed != null) {
        if (details.isNotEmpty()) append(SEPARATOR)
        withStyle(SpanStyle(color = closedColor)) { append(closed) }
    }
}

private class Category(val name: String, val icon: Int)

// The category's translated name and the phone's icon of it, "category_eat" as ic_category_eat; null for a key the
// watch has neither for.
@SuppressLint("DiscouragedApi")
private fun category(context: Context, key: String): Category? {
    val name = context.resources.getIdentifier(key, "string", context.packageName)
    val icon = context.resources.getIdentifier("ic_$key", "drawable", context.packageName)
    if (name == 0 || icon == 0) return null
    return Category(context.getString(name), icon)
}

// The system's input, typed or dictated, as the watch's text fields are.
private fun searchInput(hint: String) = RemoteInputIntentHelper.createActionRemoteInputIntent().also {
    RemoteInputIntentHelper.putRemoteInputsExtra(
        it,
        listOf(
            RemoteInput
                .Builder(QUERY_KEY)
                .setLabel(hint)
                .wearableExtender {
                    setEmojisAllowed(false)
                    setInputActionType(EditorInfo.IME_ACTION_SEARCH)
                }.build(),
        ),
    )
}

private const val QUERY_KEY = "query"
private val ICON = 24.dp
private val PROGRESS = 32.dp
