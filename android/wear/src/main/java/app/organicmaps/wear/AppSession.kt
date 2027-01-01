package app.organicmaps.wear

import android.app.Activity
import android.content.Context
import android.os.Handler
import android.os.Looper
import android.text.format.DateUtils
import app.organicmaps.wear.core.SessionNative
import app.organicmaps.wear.core.WearCore
import app.organicmaps.wear.glance.GlanceUpdates
import app.organicmaps.wear.library.Library
import app.organicmaps.wear.library.PhoneLists
import app.organicmaps.wear.map.LocationSource
import app.organicmaps.wear.map.MapDirection
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.map.MapSettings
import app.organicmaps.wear.map.PointDirection
import app.organicmaps.wear.map.PositionSource
import app.organicmaps.wear.maps.MapDownloads
import app.organicmaps.wear.route.MetricPages
import app.organicmaps.wear.route.NavigationTask
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteDraft
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.TurnTaps
import app.organicmaps.wear.route.VoiceGuide
import app.organicmaps.wear.route.Workout
import app.organicmaps.wear.route.WorkoutHistory
import app.organicmaps.wear.route.WorkoutSensors
import app.organicmaps.wear.route.canRemoveStop
import app.organicmaps.wear.ui.AppState
import app.organicmaps.wear.ui.DirectionState
import app.organicmaps.wear.ui.MapsState
import app.organicmaps.wear.ui.TrailsState
import app.organicmaps.wear.ui.buildAwaitedDraft
import app.organicmaps.wear.ui.isPhoneGuiding
import app.organicmaps.wear.ui.otherWaysFound
import app.organicmaps.wear.ui.reopenDraft
import java.io.File
import java.util.Locale

/**
 * The map with its state and the navigation, kept by the process rather than by the screen: a navigation goes on with
 * the app behind the watch face and through a screen made anew. Released with the screen when nothing is navigated.
 * Main thread.
 */
internal class AppSession private constructor(private val app: Context, platformGps: Boolean) {
    val renderer: MapRenderer
    val model: MapModel
    val navigator: Navigator
    val downloads = MapDownloads(app)
    val sensors = WorkoutSensors(app)
    private val taps = TurnTaps(app) { state.settings.turnTaps }
    private val health = HealthLink(app, onRefused = ::refuseHealthConnect)
    private val phoneLists: PhoneLists
    val phoneRoute = PhoneRoute(app)
    val task: NavigationTask
    val glances: GlanceUpdates
    val state: AppState

    /** The screen in front asks the system for the location. */
    var askLocation: (() -> Unit)? = null

    /** A navigation or a workout began: the screen asks for the sensors and the notification that leads back to it. */
    var onNavigationStarted: (() -> Unit)? = null

    /** The phone guides along its route shown here: the screen asks for the notification that keeps it there. */
    var onPhoneTask: (() -> Unit)? = null

    init {
        val density = app.resources.displayMetrics.density
        val settings = MapSettings.load(app)
        val main = Handler(Looper.getMainLooper())
        renderer =
            MapRenderer(
                density,
                Locale.getDefault().language,
                checkNotNull(app.getDrawable(R.drawable.ic_dropped_pin)),
                checkNotNull(app.getDrawable(R.drawable.ic_mark)).mutate(),
            )
        model =
            MapModel(
                app,
                renderer,
                PositionSource(LocationSource.create(app, platformGps), LocationSource.create(app, platformGps)),
            )
        val voice = VoiceGuide(app) { state.settings.voice }
        val history = WorkoutHistory(File(app.filesDir, WORKOUTS_DIR))
        val workout =
            Workout(
                sensors = sensors,
                taps = taps,
                history = history,
                journal = File(app.filesDir, JOURNAL),
                inputs =
                    Workout.Inputs(
                        autoPauses = { state.settings.autoPause },
                        lapMeters = { state.settings.lapMeters },
                        distanceFilter = { model.distanceFilterMeters },
                        isGpsResting = { model.isGpsResting },
                    ),
            )
        model.onPlanChanged = workout::planChanged
        model.onMotion = workout::motion
        model.onPicked = taps::picked
        workout.onMark = model::setWorkoutMark
        workout.onMarks = renderer::setOutingMarks
        navigator =
            Navigator(app, renderer, model, taps, voice, workout)
        downloads.allowsMobileData = settings.mobileData
        val maps =
            MapsState(
                context = app,
                renderer = renderer,
                downloads = downloads,
                onChanged = { hasMaps -> state.mapsChanged(hasMaps) },
            )
        val direction = directionState()
        val library =
            Library(
                File(app.filesDir, BOOKMARKS_DIR),
                app.getSharedPreferences(LISTS, Context.MODE_PRIVATE),
                app.getString(R.string.core_my_places),
            )
        phoneLists = PhoneLists(app, library)
        val draft =
            RouteDraft(
                navigator,
                model,
                renderer,
                density,
                canLocate = { state.locationLack == null },
                onChanged = { state.draftChanged() },
            )
        state =
            AppState(
                model = model,
                renderer = renderer,
                maps = maps,
                navigator = navigator,
                trails = TrailsState(navigator, navigator.router, model, renderer),
                draft = draft,
                library = library,
                phone = phoneLists,
                phoneRoute = phoneRoute,
                direction = direction,
                pages = MetricPages(app),
                initialSettings = settings,
                version = app.packageManager.getPackageInfo(app.packageName, 0).versionName.orEmpty(),
                // MapModel.tap on watchOS: a fingertip of 22 points around the point, as lines are thin on a watch.
                fingertipPx = FINGERTIP_DP * density,
                onSettingsChanged = { changed ->
                    MapSettings.save(app, changed)
                    if (!changed.voice) voice.silence()
                    model.applySettings(changed)
                    downloads.allowsMobileData = changed.mobileData
                    updateDirection()
                },
                onLocationAnswer = { allow -> if (allow) askLocation?.invoke() },
            )
        navigator.onLocationNeeded = state::needLocation
        draft.onAwaited = state::buildAwaitedDraft
        state.trails.onNewWay = draft::drop
        state.trails.onLoopEndTaken = { state.opensLoops = true }
        state.onHealthConnect = ::changeHealthConnect
        state.onMarkPlace = ::markPlace
        // To the phone's health data only once the user kept it, deleted there when deleted here (review 2 P1-9).
        val healthHold = HealthHold(File(app.filesDir, HEALTH_HOLD_DIR))
        navigator.onWorkoutDone = { if (state.settings.healthConnect) healthHold.hold(it) }
        navigator.onSummaryLeft = { id, isDeleted -> healthHold.left(id, isDeleted, health::send, health::delete) }
        // Left by a process killed with the summary open: kept unless deleted.
        healthHold.takeAll().forEach { if (history.contains(it.startMillis)) health.send(it) }
        health.start()
        phoneLists.start()
        state.library.onChanged = state::updateMarks
        model.onButtonChanged = state::refresh
        model.onCameraDrawn = state::cameraDrawn
        model.picking.stops = { if (navigator.canRemoveStop) navigator.stops else emptyList() }
        phoneRoute.onChanged = state::phoneRouteChanged
        phoneRoute.onArrived = state::phoneRouteArrived
        phoneRoute.isHeld = state::holdsPhoneRoute
        phoneRoute.onRead = ::updatePhoneTask
        state.onPhoneGuiding = ::updatePhoneTask
        model.onEarlierLocations = navigator.workout::addEarlier
        model.locationListeners += { direction.onPosition(it.latitude, it.longitude) }
        model.locationListeners += { draft.userMoved() }
        navigator.onPointsChanged = {
            direction.routeChanged(navigator.phase)
            state.phoneRouteChanged()
            state.updateMarks()
            state.trails.routeChanged()
            draft.routeChanged()
            // Once the navigator is as it will be.
            if (navigator.pointsLeft != null) main.post(state::reopenDraft)
        }
        navigator.otherWays.onFound = { state.otherWaysFound(it, app) }
        navigator.aheadMarks = { state.library.shownBookmarks }
        task = NavigationTask(app, navigator)
        glances = GlanceUpdates(app, navigator)
        navigator.onActiveChanged = { isActive ->
            model.setTracking(isActive)
            // Also when another one began meanwhile: a route from the phone.
            navigator.countdown.cancel()
            checkSensors()
            draft.routeChanged()
            if (isActive) {
                task.start()
                onNavigationStarted?.invoke()
            } else {
                task.stop()
            }
            updatePhoneTask()
            glances.update()
        }
        navigator.countdown.isNeeded = { isOutingRunning ->
            SessionNative.nativeIsCountdownNeeded(state.settings.startCountdown, isByUser = true, isOutingRunning)
        }
        navigator.countdown.onChanged = ::countdownChanged
        navigator.guide.onProgress = {
            task.update()
            glances.update()
        }
        navigator.workout.onUpdated = glances::update
        model.applySettings(settings)
        val paths =
            MapRenderer.Paths(
                maps = WearCore.mapsDir(app).absolutePath + File.separator,
                terrain = WearCore.terrainDir(app).absolutePath + File.separator,
            )
        renderer.start(app, paths) { shown ->
            main.post {
                state.hasMaps = shown != null
                shown?.let(model::showMaps)
                state.checkMissingMap()
            }
        }
        updateDirection()
        state.updateMarks()
        maps.refresh()
        // A workout the killed app left: asked about once the screen shows (RecoveryDialog).
        navigator.recovery.check()
    }

    private fun directionState(): DirectionState {
        val main = Handler(Looper.getMainLooper())
        return DirectionState(
            PointDirection(app.getSharedPreferences(DIRECTION, Context.MODE_PRIVATE)),
            object : DirectionState.Host {
                // The core tells no distances before it is set up, with the map.
                override val position get() = model.myPosition().takeIf { renderer.tileSizePx != 0 }

                override fun draw(direction: MapDirection?) = renderer.direction.show(direction)

                override fun tapReached() = taps.told()

                override fun post(action: Runnable, delayMs: Long) {
                    main.postDelayed(action, delayMs)
                }

                override fun cancel(action: Runnable) = main.removeCallbacks(action)
            },
        )
    }

    // Once the renderer's thread set up the core or gave it the new units.
    private fun updateDirection() = renderer.ask<Unit>({ state.direction.update() }) { null }

    // The precise positions and the heart rate are there by the start, with the wrist down too.
    private fun countdownChanged(type: RouteType?) {
        model.awaitPosition(type != null || navigator.isWaitingForPosition)
        if (type != null) sensors.warmUp(type) else sensors.coolDown()
        if (navigator.isActive) return
        model.setTracking(type != null)
        if (type != null) task.start() else task.stop()
        updatePhoneTask()
    }

    /** The phone's navigation shown here is a task of the system too, never beside the watch's own. */
    val isPhoneTaskDue: Boolean
        get() = PhoneTask.isDue(
            isPhoneGuiding = state.isPhoneGuiding,
            hasOwnOuting = navigator.isActive || navigator.countdown.isRunning,
            seenAtMillis = phoneRoute.seenAt,
            nowMillis = System.currentTimeMillis(),
        )

    fun updatePhoneTask() {
        if (!isPhoneTaskDue) return PhoneTask.cancel(app)
        PhoneTask.show(app, phoneRoute.navigationId, phoneRoute.type, phoneRoute.seenAt)
        onPhoneTask?.invoke()
    }

    /** Also as the app comes to the front: the access may be given in the settings. */
    fun checkSensors() {
        state.lacksSensors = navigator.workout.type.isMeasured && sensors.missingAccess.isNotEmpty()
    }

    /** The access to the sensors was given while a workout runs: it is measured from now on. */
    fun didAllowSensors() {
        checkSensors()
        if (!navigator.isActive) return
        // The service tells the system that it measures too.
        task.start()
        navigator.workout.startSensors()
    }

    /** The last of the start's access questions is answered: the workout begins now if it went nowhere yet. */
    fun accessAnswered() = navigator.workout.accessAnswered()

    /** The screen's main action; a countdown is over any screen, whichever came to it last. */
    fun mainAction() {
        if (navigator.countdown.isRunning) navigator.countdown.skip() else state.mainActions.perform()
    }

    /**
     * Opened from outside. At rest a recording begins, always with the countdown, whatever the setting: a touch of the
     * watch face by accident is called off by it. An outing is only shown.
     */
    fun open(entry: Entry) {
        state.showMap()
        val kind = entry.kind(navigator) ?: return
        state.clearSelection()
        navigator.startWorkout(kind, entry.isChoice, alwaysCountsDown = true)
    }

    /** A recording of the kind last chosen in the menu, its countdown cut short; in a workout the place is marked. */
    fun recordOrMark() {
        if (navigator.countdown.isRunning) {
            navigator.countdown.skip()
        } else if (navigator.workout.isRunning) {
            markPlace()
        } else {
            state.clearSelection()
            navigator.startWorkout(navigator.startKind)
        }
    }

    /**
     * A mark where the user is, a waypoint of the way: the outing's, told and on the map at once, and a place of My
     * places named by its time. The same spot again is the same mark.
     */
    private fun markPlace() {
        // None yet, at the start or after a relaunch: the outing's mark waits for the first one.
        val (lat, lon) = model.myPosition() ?: (Double.NaN to Double.NaN)
        val name = DateUtils.formatDateTime(app, System.currentTimeMillis(), MARK_NAME)
        // On the approach to a route's start: a place only.
        val isNew = navigator.workout.dropMark(lat, lon) { atLat, atLon -> state.library.save(name, atLat, atLon) }
        if (isNew == null && !lat.isNaN()) {
            state.library.save(name, lat, lon)
            taps.told()
        }
    }

    private fun changeHealthConnect(isOn: Boolean) {
        if (!isOn) {
            health.forget()
            return
        }
        health.ask { isAsked ->
            state.phoneMessage =
                if (isAsked) R.string.car_continue_on_the_phone else R.string.watch_phone_not_connected
            if (!isAsked) refuseHealthConnect()
        }
    }

    // Refused on the phone, or it is not there to ask.
    private fun refuseHealthConnect() {
        if (state.settings.healthConnect) state.change(state.settings.copy(healthConnect = false))
    }

    private fun release() {
        health.stop()
        phoneLists.stop()
        state.draft.release()
        state.maps.phone.stop()
        // The router reads the map's data: the map goes only after the router is gone.
        navigator.release(renderer::release)
    }

    companion object {
        private const val BOOKMARKS_DIR = "bookmarks"
        private const val LISTS = "lists"
        private const val DIRECTION = "direction"
        private const val WORKOUTS_DIR = "workouts"
        private const val HEALTH_HOLD_DIR = "health_hold"

        // The running workout's inputs, wearable::activity_journal: its presence at a launch is a workout to recover.
        private const val JOURNAL = "workout.journal"
        private const val MARK_NAME =
            DateUtils.FORMAT_SHOW_DATE or DateUtils.FORMAT_SHOW_TIME or DateUtils.FORMAT_ABBREV_MONTH or
                DateUtils.FORMAT_NO_YEAR
        private const val FINGERTIP_DP = 22f

        /** Null before the first screen and after the last one. */
        var current: AppSession? = null
            private set

        // Closed and opened again at once, the app has two for a while: the old one goes after the new one is there.
        private var screen: Activity? = null

        fun get(screen: Activity, platformGps: Boolean): AppSession {
            this.screen = screen
            return current ?: AppSession(screen.applicationContext, platformGps).also { current = it }
        }

        fun isOf(screen: Activity): Boolean = this.screen === screen

        /** The [screen] is gone: the session too, unless it navigates or is another screen's by now. */
        fun releaseIfIdle(screen: Activity) {
            if (!isOf(screen)) return
            this.screen = null
            val session = current ?: return
            session.askLocation = null
            session.onNavigationStarted = null
            session.onPhoneTask = null
            session.state.askSensors = null
            session.state.onSensorsAnswer = null
            if (session.navigator.isActive) return
            current = null
            session.release()
        }
    }
}
