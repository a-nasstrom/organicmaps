package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.BoxScope
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.Dp
import app.organicmaps.wear.R
import app.organicmaps.wear.map.restore
import app.organicmaps.wear.maps.Catalog
import app.organicmaps.wear.route.DraftButton
import app.organicmaps.wear.route.DraftDetails
import app.organicmaps.wear.route.DraftOtherStart
import app.organicmaps.wear.route.DraftState
import app.organicmaps.wear.route.DraftTitle
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.plan
import app.organicmaps.wear.route.takePointsLeft

/** The first point is tapped: what can be done with it is in its dial. */
internal val AppState.isDraftStartChosen: Boolean
    get() = draft.shown?.card?.button == DraftButton.OF_START

/** "By points": the selected place is the first one. */
internal fun AppState.startDraft() {
    val place = selection ?: return
    val first = Navigator.Point(selectionTitle, place.lat, place.lon)
    clearSelection()
    dropShown()
    draft.start(first)
}

/** The card's round button. */
internal fun AppState.actOnDraft(onSearch: () -> Unit) {
    val card = draft.shown?.card?.takeIf { it.isEnabled && !draft.isButtonGuarded } ?: return
    when (card.button) {
        DraftButton.SEARCH -> onSearch()

        DraftButton.ACCEPT -> draft.accept()

        DraftButton.BUILD -> makeDraftRoute(isRound = false)

        DraftButton.BUILD_FROM_FIRST_POINT ->
            buildDraft(isRound = draft.state?.isRoundAwaited == true, isFromFirstPoint = true)

        DraftButton.REMOVE -> draft.remove()

        DraftButton.FROM_FIRST_POINT -> draft.startAt(user = false)

        // Its own dial.
        DraftButton.OF_START -> Unit
    }
}

/** The user is asked first when it is to start at them and their position is not known yet. */
internal fun AppState.makeDraftRoute(isRound: Boolean) {
    if (draft.state?.asksForStart != true) return buildDraft(isRound, isFromFirstPoint = false)
    draft.isRoundAsked = isRound
    draft.isAskingForStart = true
}

/** One route from the user, or from the first point, through the others; the points stay to come back to them. */
internal fun AppState.buildDraft(isRound: Boolean, isFromFirstPoint: Boolean, opensOverview: Boolean = true) {
    val route = draft.makeRoute(isRound, isFromFirstPoint) ?: return
    val finish = route.finish ?: return
    draft.viewLeft = model.camera()
    navigator.setStart(route.start?.named())
    navigator.plan(finish.named(), route.stops.map { it.named() })
    if (opensOverview && navigator.phase == Navigator.Phase.BUILDING) opensRoute = true
}

/** The position waited for came: as "Route to" waited for, its route comes over no other screen. */
internal fun AppState.buildAwaitedDraft(isRound: Boolean) =
    buildDraft(isRound, isFromFirstPoint = false, opensOverview = model.isMapShown)

/**
 * Its route is not to be: the points are on the map again, as they were in it, where the user had the map; with one
 * more all of them are shown.
 */
internal fun AppState.reopenDraft() {
    val points = navigator.takePointsLeft()
    if (!draft.isOpen) return
    val hasNew = points != null && draft.setRoute(points)
    // The first point is no start of another route.
    navigator.setStart(null)
    draft.viewLeft?.let(model::restore)
    draft.viewLeft = null
    if (hasNew) model.showArea(draft.outline)
}

internal fun Navigator.Point.named() = if (name.isEmpty()) copy(name = coordinatesText(lat, lon)) else this

/** What the card tells of a route by points. */
@Composable
internal fun draftContent(state: AppState): MapCardContent {
    val card = state.draft.state?.card ?: return MapCardContent(OpenCard.Draft, MapCardContent.Line(""))
    val isLength = card.title == DraftTitle.LENGTH
    val title = if (isLength) card.length else stringResource(R.string.watch_point_letter, card.letter)
    return MapCardContent(
        OpenCard.Draft,
        MapCardContent.Line(title, inWords(title)),
        isNumber = isLength,
        below = card.details(state),
        main =
            when (card.button) {
                DraftButton.SEARCH -> MapCardContent.Main.GoOn(R.drawable.ic_search, R.string.search)

                DraftButton.ACCEPT -> MapCardContent.Main.GoOn(R.drawable.ic_check, R.string.watch_pick_point)

                DraftButton.BUILD -> MapCardContent.Main.Start(R.drawable.ic_by_points, R.string.watch_by_points)

                DraftButton.REMOVE -> MapCardContent.Main.Remove(R.string.delete)

                DraftButton.FROM_FIRST_POINT, DraftButton.BUILD_FROM_FIRST_POINT ->
                    MapCardContent.Main.GoOn(R.drawable.ic_route_start, R.string.p2p_from_here)

                // The first point's are in its dial, over the card.
                DraftButton.OF_START -> null
            },
        isMainEnabled = card.isEnabled,
    )
}

@Composable
private fun inWords(text: String) = signsInWords(text, LocalContext.current::getString)

@Composable
private fun DraftState.Card.details(state: AppState): MapCardContent.Line = when (details) {
    DraftDetails.TAP_MAP -> MapCardContent.Line(stringResource(R.string.watch_tap_map))

    DraftDetails.NO_WAY ->
        MapCardContent.Line(stringResource(R.string.dialog_routing_unable_locate_route), isError = true)

    DraftDetails.NO_MAP ->
        MapCardContent.Line(stringResource(R.string.watch_no_maps) + SEPARATOR + rememberMapName(state.maps, text))

    DraftDetails.TEXT -> {
        val from =
            when {
                isLocating -> stringResource(R.string.watch_gps_wait)
                isFromUser -> stringResource(R.string.watch_from_me)
                else -> null
            }
        val line = listOfNotNull(from, text).joinToString(SEPARATOR)
        MapCardContent.Line(line, inWords(line))
    }
}

@Composable
private fun rememberMapName(maps: MapsState, id: String): String {
    var name by remember(id) { mutableStateOf(id) }
    LaunchedEffect(id) { maps.withCatalog({ Catalog.node(id) }) { node -> node?.let { name = it.name } } }
    return name
}

/**
 * What can be done with the first point, over its card: the route starts there or at the user, ends there too, or it
 * goes. None of them is the main one.
 */
@Composable
internal fun BoxScope.DraftStartDial(state: AppState, screen: Dp) {
    val draft = state.draft
    val card = draft.shown?.card?.takeIf { it.button == DraftButton.OF_START } ?: return
    val white = palette.primaryText
    val otherStart =
        when (card.otherStart) {
            DraftOtherStart.FIRST_POINT ->
                SpeedDialAction(0, R.drawable.ic_route_start, R.string.p2p_from_here, white) {
                    draft.startAt(user = false)
                }

            DraftOtherStart.USER ->
                SpeedDialAction(1, R.drawable.ic_my_location, R.string.watch_from_me, white) {
                    draft.startAt(user = true)
                }

            DraftOtherStart.NONE -> null
        }
    val back =
        SpeedDialAction(2, R.drawable.ic_loop, R.string.watch_back_here, palette.good) {
            state.makeDraftRoute(isRound = true)
        }.apply { isEnabled = card.isEnabled }
    val remove =
        SpeedDialAction(3, R.drawable.ic_route_remove, R.string.delete, palette.bin, perform = draft::remove)
    SpeedDial(
        SpeedDialContent(
            "draft",
            R.string.watch_place_actions,
            listOfNotNull(otherStart, back.takeIf { card.canGoBack }, remove),
            hasMain = false,
        ),
        screen,
        state.isPlaceDialOpen,
        state::openPlaceDial,
    )
    // With the wrist down it is folded.
    DisposableEffect(Unit) { onDispose { state.openPlaceDial(false) } }
}

/** Before the cross loses more than a point, and before a route from the user whose position is not known. */
@Composable
internal fun DraftDialogs(state: AppState) {
    val draft = state.draft
    ConfirmDialog(
        draft.isAsking,
        stringResource(R.string.watch_delete_points_question),
        onDismiss = { draft.isAsking = false },
        onConfirm = draft::drop,
    )
    val dismiss = { draft.isAskingForStart = false }
    AnswerDialog(
        R.string.watch_no_location.takeIf { draft.isAskingForStart },
        question = { QuestionText(stringResource(it)) },
        onDismiss = dismiss,
        answer = {
            MainAnswer(R.string.watch_wait_for_gps, {
                dismiss()
                draft.waitForUser()
            })
        },
    ) {
        answerRow(R.string.watch_from_point, AppState.START_LETTER) {
            dismiss()
            state.buildDraft(isRound = draft.isRoundAsked, isFromFirstPoint = true)
        }
    }
}
