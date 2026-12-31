package app.organicmaps.wear.ui

import android.text.format.Formatter
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.snap
import androidx.compose.animation.core.tween
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.wear.compose.foundation.LocalReduceMotion
import app.organicmaps.wear.R
import app.organicmaps.wear.map.MissingMap
import app.organicmaps.wear.map.showAll
import app.organicmaps.wear.maps.MapDownloads
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Trail
import app.organicmaps.wear.route.WorkoutSummary
import app.organicmaps.wear.route.letterOf
import app.organicmaps.wear.route.wantedEnd
import java.util.UUID

/**
 * What the one card at the bottom of the map is of, as MapCardKind in the watchOS app; a place has its own, with a
 * dial. The cross and the swipe back close it.
 */
internal sealed interface OpenCard {
    /** Under the mark, while a point is chosen. */
    data object Point : OpenCard

    /** Of a route by points. */
    data object Draft : OpenCard

    data class OfTrail(val trail: Trail) : OpenCard

    data class Step(val step: RouteStep) : OpenCard

    /** Passed by and left behind: whether to skip it. */
    data class MissedStop(val id: UUID) : OpenCard

    /** Of a past workout. */
    data class Way(val way: WorkoutSummary) : OpenCard

    /** The phone's before the start; while it guides, the panel and the menu have it. */
    data object PhoneRoute : OpenCard

    data class MapToGet(val map: MissingMap) : OpenCard

    data object NoMaps : OpenCard

    val isClosed: Boolean get() = this != NoMaps

    val closeLabel: Int
        get() =
            when (this) {
                is Step -> R.string.cancel
                PhoneRoute -> R.string.watch_hide_on_watch
                else -> R.string.close
            }
}

/** What may have a card over the map now, and what else goes on. */
internal data class Openable(
    val isPicking: Boolean = false,
    val isDraftOpen: Boolean = false,
    val hasPlace: Boolean = false,
    val trail: Trail? = null,
    val step: RouteStep? = null,
    val askedStop: UUID? = null,
    val way: WorkoutSummary? = null,
    val hasPhoneRoute: Boolean = false,
    val isPhoneGuiding: Boolean = false,
    val missingMap: MissingMap? = null,
    val hasMaps: Boolean = true,
    val phase: Navigator.Phase = Navigator.Phase.IDLE,
    val isRecording: Boolean = false,
) {
    /**
     * The last opened is over the rest, its cross brings back the one before. A map is offered by itself: only without
     * anything the user opened.
     */
    val card: OpenCard?
        get() {
            val isIdle = phase == Navigator.Phase.IDLE
            return when {
                isPicking -> OpenCard.Point

                isDraftOpen -> OpenCard.Draft

                hasPlace -> null

                // As a place's, over a planned route too.
                trail != null && step != RouteStep.Building -> OpenCard.OfTrail(trail)

                step != null -> OpenCard.Step(step)

                askedStop != null -> OpenCard.MissedStop(askedStop)

                else -> shownCard.takeIf { isIdle && !isRecording && !isPhoneGuiding } ?: noMaps
            }
        }

    private val shownCard: OpenCard?
        get() = way?.let(OpenCard::Way)
            ?: OpenCard.PhoneRoute.takeIf { hasPhoneRoute }
            ?: missingMap?.let(OpenCard::MapToGet)

    private val noMaps: OpenCard? get() = OpenCard.NoMaps.takeUnless { hasMaps }
}

internal val AppState.openCard: OpenCard?
    get() =
        Openable(
            isPicking = model.picking.isActive,
            isDraftOpen = draft.isOpen,
            hasPlace = showsPlaceCard,
            trail = trails.preview?.trail,
            // Without the location access or with the location off no position will come: only a start on the map
            // helps.
            step = navigator.step(canLocate = locationLack == null),
            askedStop = navigator.guide.missedStop.asked?.id,
            way = trails.way,
            hasPhoneRoute = isShowingPhoneRoute,
            isPhoneGuiding = isPhoneGuiding,
            missingMap = missingMap,
            hasMaps = hasMaps,
            phase = navigator.phase,
            isRecording = navigator.workout.isRunning,
        ).card

/** The map; from a round trip, the others found with it; from an end of one to look for, its settings. */
internal fun AppState.goBack(step: RouteStep) {
    if (step is RouteStep.Ask && navigator.wantedEnd?.isOfLoop == true) {
        navigator.wantedEnd = null
        opensLoops = true
        return
    }
    if (trails.isFound(navigator.goBack(step))) opensLoops = true
}

/** One step back. */
internal fun AppState.close(card: OpenCard) = when (card) {
    OpenCard.Point -> model.cancelPicking()
    OpenCard.Draft -> draft.close()
    is OpenCard.OfTrail, is OpenCard.Way -> trails.show(null)
    is OpenCard.Step -> goBack(card.step)
    is OpenCard.MissedStop -> navigator.guide.missedStop.close()
    OpenCard.PhoneRoute -> hidePhoneRoute()
    is OpenCard.MapToGet -> declineMissingMap()
    OpenCard.NoMaps -> Unit
}

/**
 * The [card] of what is open over the map: it comes and goes, the lens rising and falling, at once where a place's
 * takes its place.
 */
@Composable
internal fun BoxScope.OpenMapCard(state: AppState, card: OpenCard?, places: MapCardPlaces, links: MapLinks) {
    val last = remember { LastCard() }
    if (card != null) {
        last.content = cardContent(state, card)
        last.places = places
    }
    // Beside a panel the button is not over the lens, for a moment only; the panel of a way begun comes at once.
    val hasPanel = (places.besidePanel ?: last.places?.besidePanel) != null
    val isAtOnce = LocalReduceMotion.current || state.showsPlaceCard || hasPanel
    val progress =
        animateFloatAsState(
            if (card != null) 1f else 0f,
            if (isAtOnce) snap() else tween(OPEN_MS, easing = FastOutSlowInEasing),
            label = "card",
        )
    if (card == null && (isAtOnce || progress.value == 0f)) return
    val content = last.content ?: return
    // Leaving, it holds no place on the map any more.
    CompositionLocalProvider(LocalMapControls provides LocalMapControls.current.takeIf { card != null }) {
        Card(
            content,
            last.places ?: places,
            CardGrowth { if (isAtOnce) 1f else progress.value },
            actions(state, card, content.title.text, links),
        )
    }
}

@Composable
private fun BoxScope.Card(
    content: MapCardContent,
    places: MapCardPlaces,
    growth: CardGrowth,
    actions: MapCardActions,
) = if (content.id is OpenCard.MissedStop) {
    SkipStopCard(content, places, growth, actions.main)
} else {
    MapCard(content, places, growth, actions)
}

/** On the screen while it goes. */
private class LastCard {
    var content: MapCardContent? = null
    var places: MapCardPlaces? = null
}

@Composable
private fun actions(state: AppState, card: OpenCard?, title: String, links: MapLinks): MapCardActions {
    val trails = state.trails
    return when (card) {
        null -> MapCardActions(open = null, main = {})

        OpenCard.Point -> pointActions(state, title)

        OpenCard.Draft -> {
            val showWhole = { state.model.showArea(state.draft.outline) }
            MapCardActions(showWhole, { state.actOnDraft(links.search) }, R.string.search_show_on_map)
        }

        is OpenCard.OfTrail ->
            MapCardActions(links.shownWay, { trails.routeTo(card.trail) })

        is OpenCard.Step -> stepActions(state.navigator, card.step, links)

        is OpenCard.MissedStop -> MapCardActions(open = null, main = state.navigator.guide::skipStop)

        is OpenCard.Way -> MapCardActions(links.shownWay, { trails.followWay(title) })

        OpenCard.PhoneRoute -> {
            val name = stringResource(R.string.watch_route_from_phone)
            val showAll = { state.phoneRoute.route?.let { state.model.showAll(it.latLons) } ?: Unit }
            MapCardActions(showAll, { state.followPhoneRoute(name) }, R.string.search_show_on_map)
        }

        is OpenCard.MapToGet -> MapCardActions(open = null, main = { state.maps.download(card.map.id) })

        OpenCard.NoMaps -> MapCardActions(links.maps, links.maps)
    }
}

private fun pointActions(state: AppState, title: String): MapCardActions {
    val take = { state.model.picking.picked?.let { state.takePicked(it, title) } ?: Unit }
    return MapCardActions(take, take)
}

private fun stepActions(navigator: Navigator, step: RouteStep, links: MapLinks) = when (step) {
    RouteStep.Ready -> MapCardActions(links.route, navigator::start)
    RouteStep.Starting -> MapCardActions(links.route, main = {})
    is RouteStep.Ask -> MapCardActions(open = null, main = links.search)
    RouteStep.Locating, RouteStep.Building -> MapCardActions(open = null, main = {})
}

@Composable
private fun cardContent(state: AppState, card: OpenCard): MapCardContent = when (card) {
    OpenCard.Point -> pointContent(state)

    OpenCard.Draft -> draftContent(state)

    is OpenCard.OfTrail -> trailContent(state, card)

    is OpenCard.Step -> state.navigator.cardContent(card.step, card)

    is OpenCard.MissedStop -> missedStopContent(state, card)

    is OpenCard.Way -> wayContent(card)

    OpenCard.PhoneRoute -> phoneRouteContent(state)

    is OpenCard.MapToGet -> mapToGetContent(state, card)

    OpenCard.NoMaps ->
        MapCardContent(
            card,
            MapCardContent.Line(
                stringResource(R.string.watch_no_maps),
                stringResource(R.string.downloader_no_downloaded_maps_title),
            ),
            below = MapCardContent.Line(stringResource(R.string.download_maps)),
            main = MapCardContent.Main.GoOn(R.drawable.ic_download, R.string.watch_maps),
        )
}

@Composable
private fun pointContent(state: AppState): MapCardContent {
    val picked = state.model.picking.picked
    // The line is kept until the first answer.
    val detail = picked?.detail ?: " "
    // Without the position the coordinates.
    val hasDistance = picked != null && state.model.myPosition() != null
    val spoken = if (hasDistance) LocalContext.current.named(R.string.placepage_distance, detail) else detail
    return MapCardContent(
        OpenCard.Point,
        MapCardContent.Line(pickedTitle(picked)),
        below = MapCardContent.Line(detail, spoken),
        main = MapCardContent.Main.GoOn(R.drawable.ic_check, R.string.watch_pick_point),
        isKnown = picked != null,
    )
}

@Composable
private fun trailContent(state: AppState, card: OpenCard.OfTrail): MapCardContent {
    // The line is kept until the heights are read.
    val facts = state.trails.previewShape?.elevation?.let { wayFacts(it.length.toDouble(), it.ascent) } ?: " "
    return MapCardContent(
        card,
        MapCardContent.Line(card.trail.name),
        below = MapCardContent.Line(facts),
        main = state.trails.action?.look(pointKind = null)?.let { MapCardContent.Main.GoOn(it.icon, it.label) },
    )
}

@Composable
private fun missedStopContent(state: AppState, card: OpenCard.MissedStop): MapCardContent {
    val distance = PlaceTexts.distance(state.navigator.guide.missedStop.asked?.meters ?: 0.0)
    val letter = state.navigator.letterOf(card.id)
    return MapCardContent(
        card,
        MapCardContent.Line(letter, LocalContext.current.named(R.string.watch_stop, letter)),
        below = MapCardContent.Line(distance, LocalContext.current.named(R.string.placepage_distance, distance)),
    )
}

@Composable
private fun wayContent(card: OpenCard.Way) = MapCardContent(
    card,
    MapCardContent.Line(card.way.name.ifEmpty { stringResource(R.string.watch_workout) }),
    below = MapCardContent.Line(wayFacts(card.way.meters, card.way.ascent)),
    main = MapCardContent.Main.Start(card.way.followedType.icon),
)

private fun wayFacts(meters: Double, ascent: Double?): String =
    listOfNotNull(PlaceTexts.distance(meters), ascent?.let(::climbText)).joinToString(SEPARATOR)

// As a route ready to start: chosen by its length.
@Composable
private fun phoneRouteContent(state: AppState): MapCardContent {
    val route = state.phoneRoute.route
    val seconds = state.phoneRoute.details?.remainingTimeSeconds
    val time = seconds?.let { PlaceTexts.interval(LocalContext.current, minutesOf(it.toDouble())) }
    val known = listOfNotNull(route?.destination?.ifBlank { null }, time).joinToString(SEPARATOR)
    return MapCardContent(
        OpenCard.PhoneRoute,
        MapCardContent.Line(PlaceTexts.distance(route?.meters ?: 0.0)),
        isNumber = true,
        below = MapCardContent.Line(known.ifEmpty { stringResource(R.string.watch_route_from_phone) }),
        main = MapCardContent.Main.Start(state.phoneRoute.type.icon),
    )
}

// Its size, the download's progress, or in the words of the rows of Maps what it waits for or why it failed.
@Composable
private fun mapToGetContent(state: AppState, card: OpenCard.MapToGet): MapCardContent {
    val context = LocalContext.current
    val map = card.map
    val download = state.maps.downloads.states[map.id]
    val failure = state.maps.downloads.failures[map.id]
    // What the download brings: the world maps and the terrain with the first map too (the core's).
    val size = Formatter.formatShortFileSize(context, rememberShownSize(state.maps, map.id, map.sizeBytes))
    // The button beside it retries.
    val status = download?.let { statusText(context, it, failure, tellsRetry = false) }
    val isLoading = download is MapDownloads.State.Downloading && !download.isWaiting
    return MapCardContent(
        card,
        MapCardContent.Line(map.name),
        below =
            when {
                status == null || download == MapDownloads.State.Checking -> MapCardContent.Line(size)
                else -> MapCardContent.Line(status, isError = download == MapDownloads.State.Failed)
            },
        main =
            when {
                isLoading -> MapCardContent.Main.Progress((download as MapDownloads.State.Downloading).progress)

                // Not when the servers have no such file.
                downloadTap(download, failure) == RowTap.DOWNLOAD -> {
                    val label = if (download == null) R.string.downloader_download_map else R.string.downloader_retry
                    MapCardContent.Main.Start(R.drawable.ic_download, label)
                }

                download == MapDownloads.State.Failed -> null

                else -> MapCardContent.Main.Wait
            },
    )
}
