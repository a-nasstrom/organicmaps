package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Dp
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.LocalTextStyle
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Notice
import app.organicmaps.wear.route.Turn
import kotlin.math.roundToInt

/**
 * The phone's route taken to the watch, as PhoneRouteButtons in the watchOS app: the cross hides it on the watch (while
 * the phone navigates it asks whether to stop there too), what is left when the phone navigates, and the green way of
 * travel guides it on the watch.
 */
@Composable
internal fun BoxScope.PhoneRouteBar(state: AppState, screen: Dp) {
    val route = state.phoneRoute.route ?: return
    val details = state.phoneRoute.details
    val name = stringResource(R.string.watch_route_from_phone)
    val minutes = details?.remainingTimeSeconds?.let { (it / SECONDS_PER_MINUTE).roundToInt() }
    val time = minutes?.let { PlaceTexts.interval(LocalContext.current, it) }
    // Guiding, its numbers are in the panel.
    if (!state.isPhoneGuiding) {
        BottomLens({ state.model.showAll(route.latLons) }, Modifier.align(Alignment.BottomCenter), below = time) {
            val meters = details?.metersLeft
            if (meters != null) {
                LensDistance(meters, null)
            } else {
                Marquee(name, Modifier.weight(1f, fill = false), style = MaterialTheme.typography.labelMedium)
            }
        }
    }
    RimButtons(
        screen,
        onClose = state::closePhoneRoute,
        startIcon = state.phoneRoute.type.icon,
        onStart = { state.followPhoneRoute(name) },
        isBesidePanel = state.isPhoneGuiding,
    )
    PhoneLostDialog(state, name)
    ArrivalTap(state.phoneRoute.arrivals)
}

// A send that came while the route is shown, the same route sent again too: a tap, as nothing on the map may move.
@Composable
private fun ArrivalTap(arrivals: Int) {
    val haptics = LocalHapticFeedback.current
    var told by remember { mutableIntStateOf(arrivals) }
    LaunchedEffect(arrivals) {
        if (arrivals != told) {
            told = arrivals
            haptics.performHapticFeedback(HapticFeedbackType.LongPress)
        }
    }
}

/**
 * The phone that sent its route went quiet while it navigates (PhoneRoute.isPhoneLost): the watch goes on by itself
 * along the same route, as a walk or a ride by its kind, or hides it. Asked once until the phone is back; when it comes
 * back unanswered, the question goes and nothing else moves. A tap on the wrist tells it.
 */
@Composable
private fun PhoneLostDialog(state: AppState, name: String) {
    val phoneRoute = state.phoneRoute
    val haptics = LocalHapticFeedback.current
    LaunchedEffect(phoneRoute.asksAboutLostPhone) {
        if (phoneRoute.asksAboutLostPhone) haptics.performHapticFeedback(HapticFeedbackType.LongPress)
    }
    AlertDialog(
        visible = phoneRoute.asksAboutLostPhone,
        onDismissRequest = phoneRoute::answerLostPhone,
        title = { Text(stringResource(R.string.watch_phone_not_connected), textAlign = TextAlign.Center) },
        edgeButton = {
            AlertDialogDefaults.EdgeButton(onClick = {
                phoneRoute.answerLostPhone()
                state.followPhoneRoute(name)
            }) {
                WrappingText(
                    stringResource(R.string.watch_go_on_with_watch),
                    LocalTextStyle.current.copy(textAlign = TextAlign.Center),
                )
            }
        },
    ) {
        item {
            FilledTonalButton(
                onClick = {
                    phoneRoute.answerLostPhone()
                    state.hidePhoneRoute()
                },
                modifier = Modifier.fillMaxWidth(),
                label = { Text(stringResource(R.string.watch_hide_on_watch)) },
            )
        }
    }
}

/** The cross while the phone navigates: hidden on the watch, the phone going on, or stopped on the phone. */
@Composable
internal fun PhoneStopDialog(state: AppState) {
    AlertDialog(
        visible = state.isAskingPhoneStop,
        onDismissRequest = state::dismissPhoneStop,
        title = { Text(stringResource(R.string.watch_stop_navigation_question), textAlign = TextAlign.Center) },
        edgeButton = {
            AlertDialogDefaults.EdgeButton(onClick = state::hidePhoneRoute) {
                Text(stringResource(R.string.watch_hide_on_watch))
            }
        },
    ) {
        item {
            FilledTonalButton(
                onClick = state::stopPhoneNavigation,
                modifier = Modifier.fillMaxWidth(),
                label = { Text(stringResource(R.string.watch_stop_on_phone)) },
            )
        }
    }
}

/**
 * The route the user sent from the phone, arrived while the watch guides its own, records a workout or shows another
 * screen: where it goes and how long it is, then accepted, the watch's own ends as by its Stop and the phone's is
 * shown; not now, it stays in the menu. A tap on the wrist tells it.
 */
@Composable
internal fun PhoneRouteOfferDialog(state: AppState) {
    val haptics = LocalHapticFeedback.current
    // An older send is not asked about (PhoneRoute.asksAboutSend).
    val isAsking = state.isOfferingPhoneRoute && state.phoneRoute.asksAboutSend
    LaunchedEffect(isAsking) {
        if (isAsking) haptics.performHapticFeedback(HapticFeedbackType.LongPress)
    }
    val route = state.phoneRoute.route
    AlertDialog(
        visible = isAsking,
        onDismissRequest = state::declinePhoneRoute,
        title = { Text(stringResource(R.string.watch_route_from_phone), textAlign = TextAlign.Center) },
        text = route?.let {
            { Marquee(phoneRouteSummary(it.destination, PlaceTexts.distance(it.meters))) }
        },
        edgeButton = {
            AlertDialogDefaults.EdgeButton(onClick = state::acceptPhoneRoute) {
                Text(stringResource(R.string.accept))
            }
        },
    ) {
        item {
            FilledTonalButton(
                onClick = state::declinePhoneRoute,
                modifier = Modifier.fillMaxWidth(),
                label = { Text(stringResource(R.string.later)) },
            )
        }
    }
}

/** Where the phone's route goes and how long it is; its length alone when the phone names no place (an older phone). */
internal fun phoneRouteSummary(destination: String?, distance: String): String =
    if (destination.isNullOrBlank()) distance else "$destination · $distance"

/** The phone's route is shown and the watch has none of its own going. */
internal val AppState.showsPhoneRouteBar: Boolean
    get() = isShowingPhoneRoute && navigator.phase == Navigator.Phase.IDLE

/** The phone navigates and its route is shown, the watch's own route aside. */
internal val AppState.isPhoneGuiding: Boolean
    get() = isShowingPhoneRoute && navigator.route == null && phoneRoute.isNavigating

internal val AppState.phoneTurn: NavigationState?
    get() = if (isPhoneGuiding) phoneRoute.details?.asState() else null

/** The phone's time left while it navigates and its route is shown, the watch's own aside: its arrival, as on iOS. */
internal val AppState.phoneArrivalSeconds: Double?
    get() = phoneRoute.details?.remainingTimeSeconds?.takeIf { isPhoneGuiding }?.toDouble()

/** The phone's details as the watch's own navigation state, for the same sign and panel. */
internal fun WearNavigationDetails.asState(): NavigationState? {
    val meters = metersToTurn ?: return null
    return NavigationState(
        onRoute = true,
        isFinished = false,
        isStopReached = false,
        isWrongWay = false,
        isOffRoute = false,
        isOnApproach = false,
        notice = Notice.NONE,
        turn = Turn.entries.getOrElse(turn ?: 0) { Turn.NONE },
        thenTurn = Turn.NONE,
        roundaboutExit = roundaboutExit ?: 0,
        metersToTurn = meters,
        metersLeft = metersLeft ?: 0.0,
        secondsLeft = remainingTimeSeconds?.toDouble() ?: 0.0,
        // The phone's own arrival, as its time left; none when it sent none.
        arrivalSeconds = remainingTimeSeconds?.toDouble(),
        routeMetersLeft = metersLeft ?: 0.0,
        completion = completion ?: 0.0,
        snap = null,
        rejoinMeters = -1.0,
        rejoinCourse = -1.0,
        metersToRoute = null,
        nextStreet = nextStreet.orEmpty(),
        voiceText = "",
    )
}

private const val SECONDS_PER_MINUTE = 60.0
