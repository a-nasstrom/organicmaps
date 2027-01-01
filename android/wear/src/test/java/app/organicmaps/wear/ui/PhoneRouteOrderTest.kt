package app.organicmaps.wear.ui

import app.organicmaps.wear.PhoneRoute
import app.organicmaps.wear.library.Library
import app.organicmaps.wear.library.PhoneLists
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.map.MapSettings
import app.organicmaps.wear.map.PointPicking
import app.organicmaps.wear.protocol.WearRoute
import app.organicmaps.wear.protocol.WearRouter
import app.organicmaps.wear.route.MetricPages
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteDraft
import app.organicmaps.wear.route.RouteRecovery
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.StartCountdown
import app.organicmaps.wear.route.Workout
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.doAnswer
import org.mockito.Mockito.mock
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/**
 * A route of the phone that came while the app was killed: the workout left is asked about first, the route after the
 * answer by its usual rules.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class PhoneRouteOrderTest {
    private val recovery = mock(RouteRecovery::class.java)
    private val countdown = mock(StartCountdown::class.java)
    private val workout = mock(Workout::class.java)
    private val navigator = mock(Navigator::class.java)
    private val model = mock(MapModel::class.java)
    private val phoneRoute = mock(PhoneRoute::class.java)
    private lateinit var state: AppState
    private var isNew = true

    @Before
    fun killedAndOpened() {
        `when`(navigator.recovery).thenReturn(recovery)
        `when`(navigator.countdown).thenReturn(countdown)
        `when`(navigator.workout).thenReturn(workout)
        `when`(navigator.phase).thenReturn(Navigator.Phase.IDLE)
        `when`(model.isMapShown).thenReturn(true)
        `when`(model.picking).thenReturn(mock(PointPicking::class.java))
        `when`(phoneRoute.route).thenReturn(WearRoute(floatArrayOf(46f, 14f, 46.1f, 14.1f), WearRouter.PEDESTRIAN))
        `when`(phoneRoute.navigationId).thenReturn(1L)
        `when`(phoneRoute.navigationKey).thenReturn(1L)
        state =
            AppState(
                model = model,
                renderer = mock(MapRenderer::class.java),
                maps = mock(MapsState::class.java),
                navigator = navigator,
                trails = mock(TrailsState::class.java),
                draft = mock(RouteDraft::class.java),
                library = mock(Library::class.java),
                phone = mock(PhoneLists::class.java),
                phoneRoute = phoneRoute,
                direction = mock(DirectionState::class.java),
                pages = mock(MetricPages::class.java),
                initialSettings = MapSettings(),
                version = "",
                fingertipPx = 0f,
                onSettingsChanged = {},
                onLocationAnswer = {},
            )
        // As PhoneRoute takes in what is new to it.
        doAnswer {
            if (isNew && !state.holdsPhoneRoute) {
                isNew = false
                state.phoneRouteArrived()
            }
        }.`when`(phoneRoute).takeIn()
        ask(true)
        phoneRoute.takeIn()
        state.showPhoneRouteWhenNavigating()
    }

    private fun ask(isAsked: Boolean) {
        val recovered = Workout.Recovered(RouteType.PEDESTRIAN, true, "", isEnded = false)
        `when`(recovery.asked).thenReturn(if (isAsked) recovered else null)
        `when`(workout.isRunning).thenReturn(isAsked)
    }

    private fun check(isOffered: Boolean, isShown: Boolean) {
        assertEquals(isOffered, state.isOfferingPhoneRoute)
        assertEquals(isShown, state.isShowingPhoneRoute)
    }

    @Test
    fun theWorkoutIsAskedAboutFirst() {
        assertTrue(state.holdsPhoneRoute)
        check(isOffered = false, isShown = false)
    }

    @Test
    fun offeredWhenTheWorkoutGoesOn() {
        ask(false)
        `when`(workout.isRunning).thenReturn(true)
        assertFalse(state.holdsPhoneRoute)
        state.phoneRouteLetIn()
        check(isOffered = true, isShown = false)
    }

    @Test
    fun shownWhenTheWorkoutIsOver() {
        ask(false)
        state.phoneRouteLetIn()
        check(isOffered = false, isShown = true)
    }

    /** Taken in before the kill, not hidden: back once the watch is free, as on any opening of the app. */
    @Test
    fun aKnownRouteIsBackWhenTheWorkoutIsOver() {
        isNew = false
        ask(false)
        state.phoneRouteLetIn()
        check(isOffered = false, isShown = true)
    }

    @Test
    fun anAutomaticOneIsNeverAskedAbout() {
        `when`(phoneRoute.isAutomatic).thenReturn(true)
        ask(false)
        `when`(workout.isRunning).thenReturn(true)
        state.phoneRouteLetIn()
        check(isOffered = false, isShown = false)
    }

    @Test
    fun anAutomaticOneIsShownWhenTheWorkoutIsOver() {
        `when`(phoneRoute.isAutomatic).thenReturn(true)
        ask(false)
        state.phoneRouteLetIn()
        check(isOffered = false, isShown = true)
    }

    @Test
    fun aCountdownIsNotInterrupted() {
        ask(false)
        `when`(countdown.isRunning).thenReturn(true)
        state.phoneRouteLetIn()
        check(isOffered = false, isShown = false)
    }
}
