package app.organicmaps.wear.ui

import android.icu.text.MeasureFormat
import android.icu.util.Measure
import android.icu.util.MeasureUnit
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.foundation.lazy.TransformingLazyColumn
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnScope
import androidx.wear.compose.foundation.lazy.rememberTransformingLazyColumnState
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.ListSubHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.RadioButton
import androidx.wear.compose.material3.ScreenScaffold
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.SwitchButton
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.TransformationSpec
import androidx.wear.compose.material3.lazy.rememberTransformationSpec
import androidx.wear.compose.material3.lazy.transformedHeight
import app.organicmaps.wear.R
import app.organicmaps.wear.map.Appearance
import app.organicmaps.wear.map.GpsMode
import app.organicmaps.wear.map.NamePlacement
import app.organicmaps.wear.maps.TerrainBlock
import java.util.Locale
import kotlin.math.roundToInt

/** A screen of rows, as the watchOS app's lists: its title first, then the rows, scrolled by the crown too. */
@Composable
internal fun ListScreen(title: String, content: ListRows.() -> Unit) {
    val listState = rememberTransformingLazyColumnState()
    val spec = rememberTransformationSpec()
    ScreenScaffold(scrollState = listState) { contentPadding ->
        TransformingLazyColumn(
            state = listState,
            contentPadding = contentPadding,
            modifier = Modifier.scrolledByGesture(listState),
        ) {
            val rows = ListRows(this, spec)
            rows.row { modifier, transformation ->
                ListHeader(modifier = modifier, transformation = transformation) { Marquee(title) }
            }
            rows.content()
            rows.end()
        }
    }
}

internal class MenuItem(
    val icon: Int,
    val title: Int,
    val subtitle: String? = null,
    /** Red, as the watchOS menu's destructive stop. */
    val isStop: Boolean = false,
    val onClick: () -> Unit,
)

/** The map's menu (MenuScreen in ListScreens.swift); its other rows come with their steps. */
@Composable
internal fun MenuScreen(items: List<MenuItem>) {
    // As the watchOS menu: the app's name, not translated.
    ListScreen(stringResource(R.string.app_name)) {
        items.forEach { item ->
            row { modifier, transformation ->
                FilledTonalButton(
                    onClick = item.onClick,
                    modifier = modifier,
                    transformation = transformation,
                    icon = { Icon(painterResource(item.icon), contentDescription = null) },
                    label = { Marquee(stringResource(item.title)) },
                    secondaryLabel = item.subtitle?.let { { Marquee(it) } },
                    colors =
                        if (item.isStop) {
                            ButtonDefaults.filledTonalButtonColors(contentColor = STOP_RED, iconColor = STOP_RED)
                        } else {
                            ButtonDefaults.filledTonalButtonColors()
                        },
                )
            }
        }
    }
}

/** The phone's five layers, in its order, as LayersScreen in ListScreens.swift. */
@Composable
internal fun LayersScreen(state: AppState, onMaps: () -> Unit) {
    val settings = state.settings
    val maps = state.maps
    val isTerrain = { id: String -> id.startsWith(TerrainBlock.TERRAIN_PREFIX) }
    val names = rememberNames(state, maps.downloads.states.keys.filter(isTerrain))
    val updateMaps = stringResource(R.string.downloader_update_maps)
    ListScreen(stringResource(R.string.layers_title)) {
        toggle(R.string.button_layer_outdoor, settings.outdoors) { state.change(settings.copy(outdoors = it)) }
        toggle(R.string.watch_terrain, settings.terrain) { state.change(settings.copy(terrain = it)) }
        // The terrain being downloaded with the maps, as on the phone; when some is missing, the maps to update.
        if (settings.terrain) {
            downloading(maps, names, title = null, filter = isTerrain)
            if (maps.downloads.states.keys.none(isTerrain) && maps.updates.terrain.isNotEmpty()) {
                row { modifier, transformation ->
                    FilledTonalButton(
                        onClick = onMaps,
                        modifier = modifier,
                        transformation = transformation,
                        icon = { Icon(painterResource(R.drawable.ic_update), contentDescription = null) },
                        label = { Marquee(updateMaps) },
                    )
                }
            }
        }
        toggle(R.string.button_layer_hiking, settings.hikingTrails) { state.change(settings.copy(hikingTrails = it)) }
        toggle(R.string.button_layer_cycling, settings.cyclingTrails) {
            state.change(settings.copy(cyclingTrails = it))
        }
        toggle(R.string.button_layer_subway, settings.subway) { state.change(settings.copy(subway = it)) }
    }
}

/** The settings chosen on a screen of their own. */
internal enum class SettingChoice { ROUTE_OPTIONS, GPS_MODE, MAX_HEART_RATE, BACKPACK, NAMES, APPEARANCE, UNITS }

/** Where the settings lead. */
internal class SettingsLinks(val maps: () -> Unit, private val open: (SettingChoice) -> Unit) {
    fun to(choice: SettingChoice): () -> Unit = { open(choice) }
}

/** The settings that apply to the map and the navigation now, as SettingsScreen.swift's sections. */
@Composable
internal fun SettingsScreen(state: AppState, links: SettingsLinks) {
    val settings = state.settings
    val appearance =
        stringResource(
            when (settings.appearance) {
                Appearance.AUTO -> R.string.auto
                Appearance.LIGHT -> R.string.pref_appearance_light
                Appearance.DARK -> R.string.pref_appearance_dark
            },
        )
    val units = stringResource(if (settings.imperialUnits) R.string.miles else R.string.kilometres)
    val generalTitle = stringResource(R.string.general_settings)
    val mapTitle = stringResource(R.string.map)
    val version = stringResource(R.string.version, state.version)
    val mapsTitle = stringResource(R.string.download_maps)
    // As the phone's badge of the downloader: maps or terrain to update.
    val updateMaps = stringResource(R.string.downloader_update_maps).takeUnless { state.maps.updates.isEmpty }
    val networkTitle = stringResource(R.string.prefs_group_network)
    val routeTitle = stringResource(R.string.prefs_group_route)
    ListScreen(stringResource(R.string.settings)) {
        // What is set up once, kept out of the menu used on the way.
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = links.maps,
                modifier = modifier,
                transformation = transformation,
                icon = { Icon(painterResource(R.drawable.ic_download), contentDescription = null) },
                label = { Marquee(mapsTitle) },
                secondaryLabel = updateMaps?.let { { Marquee(it, color = UPDATE_COLOR) } },
            )
        }
        section(generalTitle)
        choice(R.string.pref_appearance_title, links.to(SettingChoice.APPEARANCE)) { appearance }
        choice(R.string.measurement_units, links.to(SettingChoice.UNITS)) { units }
        section(mapTitle)
        toggle(R.string.pref_zoom_title, settings.zoomButtons) { state.change(settings.copy(zoomButtons = it)) }
        toggle(R.string.pref_map_3d_buildings_title, settings.buildings3d) {
            state.change(settings.copy(buildings3d = it))
        }
        choice(R.string.bookmarks_text_placement_title, links.to(SettingChoice.NAMES)) {
            stringResource(settings.namePlacement.title)
        }
        toggle(R.string.watch_compass, settings.compass, R.string.watch_compass_hint) {
            state.change(settings.copy(compass = it))
        }
        toggle(R.string.big_font, settings.largeFont) { state.change(settings.copy(largeFont = it)) }
        toggle(R.string.transliteration_title, settings.transliteration) {
            state.change(settings.copy(transliteration = it))
        }
        section(routeTitle)
        navigationSettings(state, links)
        healthConnectRow(state)
        section(networkTitle)
        toggle(R.string.mobile_data, settings.mobileData) { state.change(settings.copy(mobileData = it)) }
        versionRow(version)
    }
}

private fun ListRows.navigationSettings(state: AppState, links: SettingsLinks) {
    val settings = state.settings
    toggle(R.string.pref_map_auto_zoom, settings.autoZoom) { state.change(settings.copy(autoZoom = it)) }
    toggle(R.string.watch_turn_haptics, settings.turnTaps) { state.change(settings.copy(turnTaps = it)) }
    toggle(R.string.pref_tts_enable_title, settings.voice) { state.change(settings.copy(voice = it)) }
    toggle(R.string.watch_stop_confirmation, settings.stopConfirmation) {
        state.change(settings.copy(stopConfirmation = it))
    }
    toggle(R.string.watch_auto_pause, settings.autoPause) { state.change(settings.copy(autoPause = it)) }
    toggle(R.string.watch_laps, settings.laps) { state.change(settings.copy(laps = it)) }
    choice(R.string.driving_options_title, links.to(SettingChoice.ROUTE_OPTIONS))
    choice(R.string.watch_gps_accuracy, links.to(SettingChoice.GPS_MODE)) { stringResource(settings.gpsMode.title) }
    choice(R.string.watch_max_heart_rate, links.to(SettingChoice.MAX_HEART_RATE)) {
        heartRateText(settings.maxHeartRate) ?: stringResource(R.string.auto)
    }
    choice(R.string.watch_backpack, links.to(SettingChoice.BACKPACK)) {
        loadText(settings.loadKg, settings.imperialUnits) ?: stringResource(R.string.off)
    }
}

// Its own name in every language.
private fun ListRows.healthConnectRow(state: AppState) {
    row { modifier, transformation ->
        SwitchButton(
            checked = state.settings.healthConnect,
            onCheckedChange = state::setHealthConnect,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(HEALTH_CONNECT) },
        )
    }
}

private fun ListRows.versionRow(version: String) {
    row { modifier, _ ->
        Text(
            version,
            modifier = modifier.marquee(),
            textAlign = TextAlign.Center,
            style = MaterialTheme.typography.bodySmall,
            maxLines = 1,
        )
    }
}

/** One of a few options, as the watchOS app's pickers: a tap chooses it and goes back. */
@Composable
internal fun <T> ChoiceScreen(
    title: String,
    options: List<Pair<String, T>>,
    selected: T,
    hint: (T) -> Int? = { null },
    onSelect: (T) -> Unit,
) {
    ListScreen(title) {
        options.forEach { (label, value) ->
            row { modifier, transformation ->
                RadioButton(
                    selected = value == selected,
                    onSelect = { onSelect(value) },
                    modifier = modifier,
                    transformation = transformation,
                    label = { Marquee(label) },
                    secondaryLabel = hint(value)?.let { { Marquee(stringResource(it)) } },
                )
            }
        }
    }
}

/** How exact the positions are while navigating; each choice tells what it costs. */
@Composable
internal fun GpsModeScreen(state: AppState, onDone: () -> Unit) {
    ChoiceScreen(
        title = stringResource(R.string.watch_gps_accuracy),
        options = GpsMode.entries.map { stringResource(it.title) to it },
        selected = state.settings.gpsMode,
        hint = { it.hint },
    ) { mode ->
        state.change(state.settings.copy(gpsMode = mode))
        onDone()
    }
}

/** What the heart rate's zones count from: the watch does not tell the user's age. */
@Composable
internal fun MaxHeartRateScreen(state: AppState, onDone: () -> Unit) {
    ChoiceScreen(
        title = stringResource(R.string.watch_max_heart_rate),
        options =
            listOf(stringResource(R.string.auto) to 0) +
                (MIN_HEART_RATE..MAX_HEART_RATE step HEART_RATE_STEP).map { it.toString() to it },
        selected = state.settings.maxHeartRate,
    ) { rate ->
        state.change(state.settings.copy(maxHeartRate = rate))
        onDone()
    }
}

/**
 * The weight carried on a walk (a backpack), for its energy, from the next walk on: as on watchOS, 0 to 40 kg each
 * 2.5 kg, or 0 to 90 lb each 5 lb.
 */
@Composable
internal fun BackpackScreen(state: AppState, onDone: () -> Unit) {
    val imperial = state.settings.imperialUnits
    val loads =
        if (imperial) {
            (1..LOAD_POUNDS_COUNT).map { it * LOAD_POUNDS_STEP * KG_PER_POUND }
        } else {
            (1..LOAD_KG_COUNT).map { it * LOAD_KG_STEP }
        }
    ChoiceScreen(
        title = stringResource(R.string.watch_backpack),
        options = listOf(stringResource(R.string.off) to 0.0) + loads.map { loadText(it, imperial).orEmpty() to it },
        selected = state.settings.loadKg,
    ) { kg ->
        state.change(state.settings.copy(loadKg = kg))
        onDone()
    }
}

// In kilograms or pounds as the user's units; none for no load.
private fun loadText(kg: Double, imperial: Boolean): String? {
    if (kg <= 0) return null
    val format = MeasureFormat.getInstance(Locale.getDefault(), MeasureFormat.FormatWidth.SHORT)
    return if (imperial) {
        format.format(Measure((kg / KG_PER_POUND).roundToInt(), MeasureUnit.POUND))
    } else {
        format.format(Measure(kg, MeasureUnit.KILOGRAM))
    }
}

/** Where the bookmarks' names go, as the phone's setting. */
@Composable
internal fun NamePlacementScreen(state: AppState, onDone: () -> Unit) {
    ChoiceScreen(
        title = stringResource(R.string.bookmarks_text_placement_title),
        // The phone's order; the enum's is the core's.
        options = listOf(NamePlacement.RIGHT, NamePlacement.BOTTOM, NamePlacement.HIDDEN).map {
            stringResource(it.title) to
                it
        },
        selected = state.settings.namePlacement,
    ) { placement ->
        state.change(state.settings.copy(namePlacement = placement))
        onDone()
    }
}

private val NamePlacement.title: Int
    get() =
        when (this) {
            NamePlacement.BOTTOM -> R.string.show_at_the_bottom
            NamePlacement.RIGHT -> R.string.show_to_the_right
            NamePlacement.HIDDEN -> R.string.hide
        }

// "Auto" as on watchOS, where it is the age's; a watch without the age shows no zones.
private fun heartRateText(rate: Int) = if (rate > 0) rate.toString() else null

private val GpsMode.title: Int
    get() =
        when (this) {
            GpsMode.AUTO -> R.string.auto
            GpsMode.MAXIMUM -> R.string.watch_gps_maximum
            GpsMode.SAVING -> R.string.watch_gps_saving
        }

private val GpsMode.hint: Int
    get() =
        when (this) {
            GpsMode.AUTO -> R.string.watch_gps_auto_hint
            GpsMode.MAXIMUM -> R.string.watch_gps_maximum_hint
            GpsMode.SAVING -> R.string.watch_gps_saving_hint
        }

/**
 * The app's note before the system asks for an access, as the watchOS app's AccessNote: what it is for and what comes
 * next, then Continue and Later. Without the access the app goes on without what it gives.
 */
@Composable
internal fun AccessNoteScreen(title: String, text: String, icon: Int? = null, onAnswer: (Boolean) -> Unit) {
    val continueLabel = stringResource(R.string.continue_button)
    val laterLabel = stringResource(R.string.later)
    ListScreen(title) {
        row { _, _ ->
            if (icon == null) {
                LocationIcon()
            } else {
                Icon(painterResource(icon), contentDescription = null, tint = UPDATE_COLOR)
            }
        }
        row { modifier, _ ->
            Text(
                text,
                modifier = modifier,
                textAlign = TextAlign.Center,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        row { modifier, transformation ->
            Button(
                onClick = { onAnswer(true) },
                modifier = modifier,
                transformation = transformation,
                colors = ButtonDefaults.buttonColors(containerColor = CONTINUE, contentColor = Color.White),
                label = { Marquee(continueLabel) },
            )
        }
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = { onAnswer(false) },
                modifier = modifier,
                transformation = transformation,
                label = { Marquee(laterLabel) },
            )
        }
    }
}

internal fun ListRows.section(title: String) {
    row { modifier, transformation ->
        ListSubHeader(modifier = modifier, transformation = transformation) { Marquee(title) }
    }
}

internal fun ListRows.toggle(label: Int, checked: Boolean, hint: Int? = null, onChange: (Boolean) -> Unit) {
    row { modifier, transformation ->
        SwitchButton(
            checked = checked,
            onCheckedChange = onChange,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(stringResource(label)) },
            secondaryLabel = hint?.let { { Marquee(stringResource(it)) } },
        )
    }
}

private fun ListRows.choice(label: Int, onClick: () -> Unit, value: (@Composable () -> String)? = null) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(stringResource(label)) },
            secondaryLabel = value?.let { { Marquee(it()) } },
        )
    }
}

// The location arrow in blue, as the note's image on watchOS.
@Composable
private fun LocationIcon() {
    Canvas(Modifier.size(ICON)) {
        val s = size.width / 2
        val path =
            Path().apply {
                moveTo(2 * s, 0f)
                lineTo(0f, s * ARROW_BACK_Y)
                lineTo(s * ARROW_NOTCH_X, s * ARROW_NOTCH_Y)
                lineTo(s * ARROW_TIP_X, 2 * s)
                close()
            }
        drawPath(path, POSITION_BLUE)
    }
}

private const val HEALTH_CONNECT = "Health Connect"
private val ICON = 22.dp

// Of anyone from a long retired to a child.
private const val MIN_HEART_RATE = 120
private const val MAX_HEART_RATE = 220

// The Backpack setting's scale (as watchOS's): 2.5 kg up to 40 kg, 5 lb up to 90 lb.
private const val LOAD_KG_STEP = 2.5
private const val LOAD_KG_COUNT = 16
private const val LOAD_POUNDS_STEP = 5
private const val LOAD_POUNDS_COUNT = 18
private const val KG_PER_POUND = 0.45359237
private const val HEART_RATE_STEP = 5

// The red of the phone's badge on the downloader.
private val UPDATE_COLOR = Color(0xFFFF453A)
private val CONTINUE = Color(0xFF2E7D32)
private val POSITION_BLUE = Color(0xFF1E96F0)
private const val ARROW_BACK_Y = 0.9f
private const val ARROW_NOTCH_X = 0.95f
private const val ARROW_NOTCH_Y = 1.05f
private const val ARROW_TIP_X = 1.1f
