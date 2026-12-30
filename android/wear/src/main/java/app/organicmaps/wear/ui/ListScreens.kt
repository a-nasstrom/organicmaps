package app.organicmaps.wear.ui

import android.content.pm.ApplicationInfo
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.foundation.lazy.TransformingLazyColumn
import androidx.wear.compose.foundation.lazy.rememberTransformingLazyColumnState
import androidx.wear.compose.foundation.rotary.RotaryScrollableDefaults
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.EdgeButton
import androidx.wear.compose.material3.EdgeButtonSize
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.ListSubHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.RadioButton
import androidx.wear.compose.material3.ScreenScaffold
import androidx.wear.compose.material3.SwitchButton
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.Appearance
import app.organicmaps.wear.map.GpsMode
import app.organicmaps.wear.map.MapSettings
import app.organicmaps.wear.map.NamePlacement
import app.organicmaps.wear.maps.TerrainBlock
import app.organicmaps.wear.route.BackSetting
import kotlinx.coroutines.flow.filter

/**
 * How a list scrolls by itself. When [key] changes to a value, to the row marked by ListRows.scrollTarget. [onScroll]
 * is called as a scroll of it begins; the crown does not scroll it while it is taken by a wheel in it.
 */
internal class ListScroll(val key: Any? = null, val isCrownTaken: Boolean = false, val onScroll: () -> Unit = {})

/**
 * [SHORT] stands in the middle of the screen when all of it fits, [TIGHT] begins right under the clock, for more of it
 * to be seen at once, a [QUESTION] is lower at the round top.
 */
internal enum class ListForm { USUAL, SHORT, TIGHT, QUESTION }

/**
 * A screen of rows, as the watchOS app's lists: its title first, then the rows, scrolled by the crown too; the main
 * [answer] over them if there is one.
 */
@Composable
internal fun ListScreen(
    title: String,
    scroll: ListScroll = ListScroll(),
    answer: (@Composable () -> Unit)? = null,
    form: ListForm = ListForm.USUAL,
    content: ListRows.() -> Unit,
) {
    ListLayout(scroll, answer, form) {
        if (form == ListForm.TIGHT) {
            // The system's header is as high as a button.
            plain {
                Marquee(title, Modifier.semantics { heading() }, MaterialTheme.typography.titleSmall)
            }
        } else {
            row { modifier, transformation ->
                ListHeader(modifier = modifier, transformation = transformation) { Marquee(title) }
            }
        }
        content()
    }
}

/** The rows of a [ListScreen] or of a question, over the main [answer] if there is one. */
@Composable
internal fun ListLayout(
    scroll: ListScroll = ListScroll(),
    answer: (@Composable () -> Unit)? = null,
    form: ListForm = ListForm.USUAL,
    content: ListRows.() -> Unit,
) {
    val listState = rememberTransformingLazyColumnState()
    val spec = rememberRowSpec()
    val target = remember { ScrollTarget() }
    LaunchedEffect(scroll.key) {
        if (scroll.key == null) return@LaunchedEffect
        // After the rows of the new value are laid out.
        withFrameNanos {}
        target.index?.let { listState.animateScrollToItem(it) }
    }
    val latest by rememberUpdatedState(scroll)
    // Kept with the list's place, as one comes back to it.
    var isScrolled by rememberSaveable { mutableStateOf(false) }
    LaunchedEffect(listState) {
        snapshotFlow { listState.isScrollInProgress }.filter { it }.collect {
            isScrolled = true
            latest.onScroll()
        }
    }
    // The system holds the row in the middle of the screen as others come or grow: the title went under the clock.
    LaunchedEffect(listState) {
        snapshotFlow { listState.canScrollBackward && !isScrolled }.filter { it }.collect { listState.scrollToItem(0) }
    }
    val isShort = form == ListForm.SHORT
    val top =
        when (form) {
            ListForm.TIGHT -> TIGHT_TOP
            ListForm.QUESTION -> QUESTION_TOP
            else -> null
        }
    val padding = listPadding(top, bottom = answer?.let { ANSWER_ROOM })
    ScreenScaffold(scrollState = listState, contentPadding = padding) { contentPadding ->
        TransformingLazyColumn(
            state = listState,
            contentPadding = contentPadding,
            modifier = Modifier.scrolledByGesture(listState),
            verticalArrangement =
                Arrangement.spacedBy(rowSpacing(), if (isShort) Alignment.CenterVertically else Alignment.Top),
            // A list takes the crown before what is in it.
            rotaryScrollableBehavior = if (scroll.isCrownTaken) null else RotaryScrollableDefaults.behavior(listState),
        ) {
            val rows = ListRows(this, spec, target) { listState.isScrollInProgress }
            rows.content()
            if (answer == null && !isShort) rows.end()
        }
        if (answer != null) AnswerPlace(listState, answer)
    }
}

internal sealed interface MenuRow

/** Of a group of the menu, as those of the settings. */
internal class MenuHeader(val title: String) : MenuRow

internal class MenuItem(
    val icon: Int,
    val title: Int,
    val subtitle: String? = null,
    /** Red, as the watchOS menu's destructive stop. */
    val isStop: Boolean = false,
    /** In the words of the [title], where they have a place for it. */
    val named: String = "",
    val onClick: () -> Unit,
) : MenuRow

/** The map's menu (MenuScreen in ListScreens.swift); its other rows come with their steps. */
@Composable
internal fun MenuScreen(rows: List<MenuRow>) {
    // As the watchOS menu: the app's name, not translated.
    ListScreen(stringResource(R.string.app_name)) {
        rows.forEach { menuRow(it) }
    }
}

internal fun ListRows.menuRow(row: MenuRow) = when (row) {
    is MenuHeader -> section(row.title)
    is MenuItem -> menuItem(row)
}

private fun ListRows.menuItem(item: MenuItem) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = item.onClick,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(item.icon), contentDescription = null) },
            label = { Marquee(stringResource(item.title, item.named)) },
            secondaryLabel = item.subtitle?.let { { Marquee(it) } },
            colors =
                if (item.isStop) {
                    dangerButtonColors()
                } else {
                    ButtonDefaults.filledTonalButtonColors()
                },
        )
    }
}

/** Four of the phone's layers, in its order, as LayersScreen in ListScreens.swift. */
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
    }
}

/** The settings chosen on a screen of their own. */
internal enum class SettingChoice {
    PANEL,
    APPEARANCE,
    NAMES,
    GPS_MODE,
    MAX_HEART_RATE,
    ROUTE_OPTIONS,
    BACK_LEADS,
    UNITS,
}

/** Where the settings lead. */
internal class SettingsLinks(private val open: (SettingChoice) -> Unit) {
    fun to(choice: SettingChoice): () -> Unit = { open(choice) }
}

/** The settings that apply to the map and the navigation now, in the core's four groups as on watchOS. */
@Composable
internal fun SettingsScreen(state: AppState, links: SettingsLinks) {
    val texts = SettingsTexts.of(state)
    val isDebug = LocalContext.current.applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE != 0
    ListScreen(stringResource(R.string.settings)) {
        // The same rows in the same order as on watchOS (wearable::screen::GetSettings).
        ScreenLists.settings().forEach { settingsRow(it, state, links, texts) }
        if (isDebug) tiltRow(state)
    }
}

/** What the settings' rows show, read where strings can be. */
@Suppress("LongParameterList")
private class SettingsTexts(
    val panel: String,
    val appearance: String,
    val units: String,
    val namePlacement: String,
    val gpsMode: String,
    val maxHeartRate: String,
    val backSetting: String,
    val outingScreenTitle: String,
    val mapTitle: String,
    val outingTitle: String,
    val systemTitle: String,
    val version: String,
) {
    companion object {
        @Composable
        fun of(state: AppState): SettingsTexts {
            val settings = state.settings
            return SettingsTexts(
                panel = stringResource(settings.panelForm.title),
                appearance = settings.appearance.title(),
                units = stringResource(if (settings.imperialUnits) R.string.miles else R.string.kilometres),
                namePlacement = stringResource(settings.namePlacement.title),
                gpsMode = stringResource(settings.gpsMode.title),
                maxHeartRate = heartRateText(settings.maxHeartRate) ?: stringResource(R.string.auto),
                backSetting = stringResource(settings.backSetting.title),
                outingScreenTitle = stringResource(R.string.watch_outing_screen),
                mapTitle = stringResource(R.string.map),
                outingTitle = stringResource(R.string.watch_outing),
                systemTitle = stringResource(R.string.watch_system),
                version = stringResource(R.string.version, state.version),
            )
        }
    }
}

@Suppress("CyclomaticComplexMethod", "LongMethod")
private fun ListRows.settingsRow(
    row: ScreenLists.SettingsRow,
    state: AppState,
    links: SettingsLinks,
    texts: SettingsTexts,
) {
    val settings = state.settings
    when (row) {
        ScreenLists.SettingsRow.OUTING_SCREEN_GROUP -> section(texts.outingScreenTitle)

        ScreenLists.SettingsRow.PANEL ->
            choice(R.string.watch_panel, links.to(SettingChoice.PANEL)) { texts.panel }

        ScreenLists.SettingsRow.MAP_GROUP -> section(texts.mapTitle)

        ScreenLists.SettingsRow.APPEARANCE ->
            choice(R.string.pref_appearance_title, links.to(SettingChoice.APPEARANCE)) { texts.appearance }

        ScreenLists.SettingsRow.START_COUNTDOWN ->
            toggle(R.string.watch_start_countdown, settings.startCountdown) {
                state.change(settings.copy(startCountdown = it))
            }

        ScreenLists.SettingsRow.COMPASS ->
            toggle(R.string.watch_compass, settings.compass, R.string.watch_compass_hint) {
                state.change(settings.copy(compass = it))
            }

        ScreenLists.SettingsRow.AUTO_ZOOM ->
            toggle(R.string.pref_map_auto_zoom, settings.autoZoom) { state.change(settings.copy(autoZoom = it)) }

        ScreenLists.SettingsRow.ZOOM_BUTTONS ->
            toggle(R.string.pref_zoom_title, settings.zoomButtons) { state.change(settings.copy(zoomButtons = it)) }

        ScreenLists.SettingsRow.LARGE_LABELS ->
            toggle(R.string.big_font, settings.largeFont) { state.change(settings.copy(largeFont = it)) }

        ScreenLists.SettingsRow.BOOKMARK_NAMES ->
            choice(R.string.bookmarks_text_placement_title, links.to(SettingChoice.NAMES)) { texts.namePlacement }

        ScreenLists.SettingsRow.OUTING_GROUP -> section(texts.outingTitle)

        ScreenLists.SettingsRow.AUTO_PAUSE ->
            toggle(R.string.watch_auto_pause, settings.autoPause) { state.change(settings.copy(autoPause = it)) }

        // Each kilometer or mile and by hand; off by default.
        ScreenLists.SettingsRow.LAPS ->
            toggle(R.string.watch_laps, settings.laps) { state.change(settings.copy(laps = it)) }

        ScreenLists.SettingsRow.STOP_CONFIRMATION ->
            toggle(R.string.watch_stop_confirmation, settings.stopConfirmation) {
                state.change(settings.copy(stopConfirmation = it))
            }

        ScreenLists.SettingsRow.TURN_TAPS ->
            toggle(R.string.watch_turn_haptics, settings.turnTaps) { state.change(settings.copy(turnTaps = it)) }

        ScreenLists.SettingsRow.VOICE ->
            toggle(R.string.pref_tts_enable_title, settings.voice) { state.change(settings.copy(voice = it)) }

        ScreenLists.SettingsRow.GPS_ACCURACY ->
            choice(R.string.watch_gps_accuracy, links.to(SettingChoice.GPS_MODE)) { texts.gpsMode }

        ScreenLists.SettingsRow.MAX_HEART_RATE ->
            choice(R.string.watch_max_heart_rate, links.to(SettingChoice.MAX_HEART_RATE)) { texts.maxHeartRate }

        ScreenLists.SettingsRow.ROUTING_OPTIONS ->
            choice(R.string.driving_options_title, links.to(SettingChoice.ROUTE_OPTIONS))

        ScreenLists.SettingsRow.BACK_LEADS ->
            choice(R.string.watch_back_leads, links.to(SettingChoice.BACK_LEADS)) { texts.backSetting }

        ScreenLists.SettingsRow.SYSTEM_GROUP -> section(texts.systemTitle)

        ScreenLists.SettingsRow.UNITS ->
            choice(R.string.measurement_units, links.to(SettingChoice.UNITS)) { texts.units }

        ScreenLists.SettingsRow.MOBILE_DATA ->
            toggle(R.string.watch_maps_mobile_data, settings.mobileData) {
                state.change(settings.copy(mobileData = it))
            }

        ScreenLists.SettingsRow.HEALTH_CONNECT -> healthConnectRow(state)

        ScreenLists.SettingsRow.VERSION -> versionRow(texts.version)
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

// For trials of the tilted map: each tap goes to the next angle. Not for the users, so not translated.
private fun ListRows.tiltRow(state: AppState) {
    val settings = state.settings
    val degrees = settings.tiltDegrees
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = {
                val choices = MapSettings.TILT_CHOICES
                state.change(settings.copy(tiltDegrees = choices[(choices.indexOf(degrees) + 1) % choices.size]))
            },
            modifier = modifier,
            transformation = transformation,
            label = { Marquee("Tilt (debug)") },
            secondaryLabel = { Marquee(if (degrees == MapSettings.TILT_AUTO) "Auto" else "$degrees°") },
        )
    }
}

private fun ListRows.versionRow(version: String) {
    plain { PlainText(version) }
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
    ListScreen(title, form = if (options.size == 2) ListForm.SHORT else ListForm.USUAL) {
        options.forEach { (label, value) ->
            row { modifier, transformation ->
                RadioButton(
                    selected = value == selected,
                    onSelect = { onSelect(value) },
                    modifier = modifier,
                    transformation = transformation,
                    label = { Marquee(label) },
                    secondaryLabel = hint(value)?.let { { RowHint(stringResource(it)) } },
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

/** Where the Back card of an outing leads by. */
@Composable
internal fun BackLeadsScreen(state: AppState, onDone: () -> Unit) {
    ChoiceScreen(
        title = stringResource(R.string.watch_back_leads),
        options = BackSetting.entries.map { stringResource(it.title) to it },
        selected = state.settings.backSetting,
    ) { setting ->
        state.change(state.settings.copy(backSetting = setting))
        onDone()
    }
}

/** How much of the panel there is over the map during an outing. */
@Composable
internal fun PanelFormScreen(state: AppState, onDone: () -> Unit) {
    ChoiceScreen(
        title = stringResource(R.string.watch_panel),
        options = PanelForm.entries.map { stringResource(it.title) to it },
        selected = state.settings.panelForm,
    ) { form ->
        state.change(state.settings.copy(panelForm = form))
        onDone()
    }
}

private val PanelForm.title: Int
    get() =
        when (this) {
            PanelForm.USUAL -> R.string.watch_panel_usual
            PanelForm.MINIMAL -> R.string.watch_panel_minimal
        }

/** What the heart rate's zones count from: the watch does not tell the user's age. */
@Composable
internal fun MaxHeartRateScreen(state: AppState, onDone: () -> Unit) {
    val selected = state.settings.maxHeartRate
    val chosen = remember { mutableIntStateOf(selected) }
    val rates = remember { WearMapNative.nativeMaxHeartRates().toList() }
    val auto = stringResource(R.string.auto)
    ScreenScaffold {
        Column(modifier = Modifier.fillMaxSize(), horizontalAlignment = Alignment.CenterHorizontally) {
            WheelTitle(stringResource(R.string.watch_max_heart_rate))
            Wheel(
                WheelChoice(rates, selected, { heartRateText(it) ?: auto }, onTurn = { chosen.intValue = it }),
                isActive = true,
                modifier = Modifier.weight(1f).fillMaxWidth(),
            ) {
                Box(Modifier.fillMaxWidth(WHEEL_WIDTH_SHARE), contentAlignment = Alignment.Center) {
                    WheelNumber(heartRateText(it) ?: auto, isLarge = true)
                }
            }
            EdgeButton(
                onClick = {
                    state.change(state.settings.copy(maxHeartRate = chosen.intValue))
                    onDone()
                },
                buttonSize = EdgeButtonSize.ExtraSmall,
            ) { Text(stringResource(R.string.ok)) }
        }
    }
}

// Clear of the clock and, on a round screen, as wide as the circle is there.
@Composable
private fun WheelTitle(text: String) {
    val configuration = LocalConfiguration.current
    val width = configuration.screenWidthDp.dp.ofWatch()
    val top = configuration.screenHeightDp.dp.ofWatch() * WHEEL_TITLE_TOP
    val rim = if (configuration.isScreenRound) rimInset(top.value, width.value).dp else 0.dp
    Box(Modifier.padding(top = top).width(width - rim * 2)) {
        FittingMarquee(
            text,
            style = MaterialTheme.typography.bodySmall.copy(textAlign = TextAlign.Center),
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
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

@Composable
internal fun Appearance.title(): String = when (this) {
    Appearance.AUTO -> stringResource(R.string.auto)

    Appearance.LIGHT -> stringResource(R.string.pref_appearance_light)

    Appearance.DARK -> stringResource(R.string.pref_appearance_dark)

    // Names, the same in every language.
    Appearance.NEON_BLUE -> "Neon Blue"

    Appearance.ROADSTER -> "Roadster"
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

private val BackSetting.title: Int
    get() =
        when (this) {
            BackSetting.TRACK -> R.string.watch_back_same_way
            BackSetting.SHORTEST -> R.string.watch_back_by_route
            BackSetting.ASK -> R.string.watch_back_ask
        }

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
    CoversMap()
    val laterLabel = stringResource(R.string.later)
    val colors = ButtonDefaults.buttonColors(containerColor = CONTINUE, contentColor = Color.White)
    ListScreen(title, answer = { MainAnswer(R.string.continue_button, { onAnswer(true) }, colors = colors) }) {
        row { _, _ ->
            if (icon == null) {
                LocationIcon()
            } else {
                Icon(painterResource(icon), contentDescription = null, tint = palette.heartFilled)
            }
        }
        plain { PlainText(text) }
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
            secondaryLabel = hint?.let { { RowHint(stringResource(it)) } },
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

// The location arrow in the position's color, as the note's image on watchOS.
@Composable
private fun LocationIcon() {
    val color = palette.position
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
        drawPath(path, color)
    }
}

private const val HEALTH_CONNECT = "Health Connect"
private val ICON = 22.dp
private const val QUESTION_TOP = 0.17f
private const val TIGHT_TOP = 0.11f
private val CONTINUE = Color(0xFF2E7D32)
private const val ARROW_BACK_Y = 0.9f
private const val ARROW_NOTCH_X = 0.95f
private const val ARROW_NOTCH_Y = 1.05f
private const val ARROW_TIP_X = 1.1f

// A word in it as "Automatic" is not from edge to edge.
private const val WHEEL_WIDTH_SHARE = 0.8f
private const val WHEEL_TITLE_TOP = 0.17f
