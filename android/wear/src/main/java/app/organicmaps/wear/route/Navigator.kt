package app.organicmaps.wear.route

import android.content.Context
import android.location.Location
import android.os.SystemClock
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.R
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.core.SessionNative
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.library.Bookmark
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.protocol.WearWorkout
import java.io.File
import java.util.TimeZone
import java.util.UUID

/**
 * Plans routes on the watch, as Navigator.swift does before the start: to a place from the user or from a chosen
 * start, through stops, by a way of travel, with the approach to a chosen start; the built route on the map, fitted
 * to the screen, and what the overview tells. Builds run on the router's thread, one at a time; a new one cancels the
 * one before, whose result is dropped. From the start on, the [guide] follows the route. Main thread.
 */
@Suppress("TooManyFunctions")
internal class Navigator(
    context: Context,
    private val renderer: MapRenderer,
    private val model: MapModel,
    taps: TurnTaps,
    voice: VoiceGuide,
    /** Each navigation is one, and a route may be taken on one. */
    val workout: Workout,
) {
    enum class Phase { IDLE, BUILDING, PREVIEW, NAVIGATING }

    /**
     * A point of the route with its name: the finish, a stop or a chosen start. Of a way back, [outingName] is what the
     * history calls the outing, as without it: not "Start" nor "Mark 1", and [backMark] the mark it leads to, 0 for the
     * start: whether the outing ends there ([Workout.endsAtArrival]).
     */
    data class Point(
        val name: String,
        val lat: Double,
        val lon: Double,
        val id: UUID = UUID.randomUUID(),
        val outingName: String? = null,
        val backMark: Int? = null,
        /** "To here" of a trail while its start is not known: its nearest point then is the finish. */
        val trail: Trail? = null,
    )

    // Empty: the workout's own, or where it began.
    private val outingName: String get() = destination?.let { it.outingName ?: it.name }.orEmpty()

    /** The maps a route needs that are not on the watch: blocking it, or only along a route built without them. */
    data class MissingMaps(val ids: List<String>, val blocksRoute: Boolean)

    /** The light at the arrival, wearable::daylight::Light in its order: each later one is worse. */
    enum class Light { DAY, NEAR_SUNSET, AFTER_SUNSET, AFTER_DARK }

    /** The finish close to the sunset (within the estimate's margin), after it or in the dark; the sunset's time. */
    data class Daylight(val light: Light, val sunsetMillis: Long) {
        val isDark: Boolean get() = light == Light.AFTER_DARK
    }

    enum class PointKind { START, STOP, FINISH }

    private val prefs = context.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
    private val app = context.applicationContext
    val router = RouterThread(context.applicationContext, renderer, prefs)

    val trailGoal = TrailGoal(router)

    /** The guidance along the route once it is started. */
    val guide = Guide(this, router, model, taps, voice)

    /** The user's places, told as the route passes them. */
    var aheadMarks: () -> List<Bookmark> = { emptyList() }

    // Tells the latest build's result from an earlier one's.
    private var buildNumber = 0
    private var retryBuild: (() -> Unit)? = null

    // A stop taken out while navigating: the new route is followed at once.
    private var startsWhenBuilt = false

    /** The user looks at the map, not at a list over it (showsWhole). */
    var isMapSeen = true

    // The route being built is shown whole once it is (showsWhole).
    private var isShownWhole = true
    private val plan = PlanOnMap(model)

    private val positionWait =
        PositionWait(model::awaitPosition) { errorMessage = R.string.unknown_current_position }

    /** Go waits for a recent position, told as "Waiting for GPS…" with a cancel ([cancelWaitingForPosition]). */
    val isWaitingForPosition: Boolean get() = positionWait.isWaiting

    /** The wait is of a pressed Go: leaving the planned route cancels it, not a recovered or handed over route's. */
    val isWaitingAfterGo: Boolean get() = positionWait.isAfterGo

    // The route's length at the start, rebuilt or not.
    private var startMeters = 0.0

    var course: Course = Course.Roads
        private set

    /** Along a trail or a track: no stops, and off it the way back to it rather than another route. */
    val isFollowingTrack: Boolean get() = course != Course.Roads

    // The route followed, for a workout recovered after a kill (FollowedRoute).
    private val followedFile = File(app.filesDir, FOLLOWED_FILE)

    private val approachPosition = ApproachPosition(prefs)

    // On the way to the route's start with the workout waiting for it.
    private val isOnApproachOnly: Boolean get() = phase == Phase.NAVIGATING && workout.waitsForRoute

    // The route of a recovered workout, taken again once the user's position is known.
    private var pendingRoute by mutableStateOf<FollowedRoute?>(null)

    /** Continue waits for the first position to take the recovered route up: "Waiting for GPS…", not a recording. */
    val isWaitingToResume: Boolean get() = pendingRoute != null

    /** No route followed, nor a recovered one to follow once a position comes: what stops is a recording. */
    val isRecordingOnly: Boolean get() = phase == Phase.IDLE && !isWaitingToResume

    // The recovered route being built again, and one whose build failed: tried again by the rebuilds' pauses
    // (wearable::RouteRebuild) while the workout goes on, as a route lost off it (review 5, P2-6).
    private var resumingRoute: FollowedRoute? = null
    private var failedResume: FollowedRoute? = null
    private var isRetryingResume = false

    init {
        model.locationListeners += { location ->
            if (positionWait.isStillWaiting()) start(isByUser = false)
            pendingRoute?.let { resumeRoute(it) }
            if (phase == Phase.IDLE && !trailGoal.isLooking) waitingDestination?.let(::buildWaiting)
            failedResume?.let {
                if (workout.isRunning && phase == Phase.IDLE && guide.retriesResume(location)) {
                    failedResume = null
                    isRetryingResume = true
                    resumeRoute(it)
                }
            }
            workout.add(location, isGuided = phase != Phase.IDLE) {
                val passed = guide.passedMeters
                val elevation = route?.elevation
                if (passed == null || elevation == null) null else elevation.altitudeAt(passed.toFloat()).toDouble()
            }
            if (isOnApproachOnly) approachPosition.keep(location.latitude, location.longitude)
            guide.update(location)
            if (phase == Phase.NAVIGATING) guide.passedMeters?.let(workout::progress)
            if (workout.isRunning && phase != Phase.NAVIGATING) guide.onProgress?.invoke()
        }
        voice.onLocale = router::setVoiceLocale
        workout.readTerrain = renderer::elevation
        workout.seaLevel = SeaLevel.of(context)
    }

    var phase by mutableStateOf(Phase.IDLE)
        private set

    /** The way of travel of the next route, the last one used. */
    var type by mutableStateOf(RouteType.of(prefs.getInt(KEY_TYPE, 0)) ?: RouteType.PEDESTRIAN)
        private set

    /** The way to a far start is in the workout too, as the watchOS setting of the route's overview. */
    var includesApproachInWorkout by mutableStateOf(prefs.getBoolean(KEY_APPROACH_IN_WORKOUT, false))
        private set

    fun includeApproachInWorkout(isIncluded: Boolean) {
        includesApproachInWorkout = isIncluded
        prefs.edit().putBoolean(KEY_APPROACH_IN_WORKOUT, isIncluded).apply()
    }

    var destination by mutableStateOf<Point?>(null)
        private set
    var stops by mutableStateOf<List<Point>>(emptyList())
        private set

    /** The route's start when chosen ("Route from"); the user's position otherwise. */
    var startPoint by mutableStateOf<Point?>(null)
        private set

    /** A finish chosen while no start is known: the route is built once there is one. */
    var waitingDestination by mutableStateOf<Point?>(null)
        private set

    var route by mutableStateOf<RouteData?>(null)
        private set
    var missingMaps by mutableStateOf<MissingMaps?>(null)
        private set
    var daylight by mutableStateOf<Daylight?>(null)
        private set

    /** The trail or track is entered at its nearest point, its start much farther (wearable::ChooseTrailEntry). */
    var entersAtNearest by mutableStateOf(false)
        private set

    /**
     * To the finish with the user's rests, the approach included (wearable::Guidance's arrival; before the start the
     * route's and the approach's time with them): the arrival is now + this.
     */
    var arrivalSeconds by mutableStateOf(0.0)
        internal set

    /** The workout that just ended, until its summary is seen. */
    var arrival by mutableStateOf<WorkoutSummary?>(null)

    /** A workout the killed app left, paused until the user resumes it, saves it or deletes it. */
    var recovered by mutableStateOf<Workout.Recovered?>(null)
        private set

    /**
     * Continue of a recovered navigation found no route file and went on as a plain recording: told once by the
     * screens ([takeRecoveredWithoutRoute]), cleared when read or when the workout ends.
     */
    var recoveredWithoutRoute by mutableStateOf(false)
        private set

    /**
     * The recovered navigation's line as it was kept (latitude and longitude pairs), drawn from Continue until its
     * route is built again at the first position; null otherwise (S11: watchOS builds it at once from the last known
     * position).
     */
    var recoveredLine by mutableStateOf<FloatArray?>(null)
        private set

    /** Whether Continue went on without the route ([recoveredWithoutRoute]); read once, then cleared. */
    fun takeRecoveredWithoutRoute(): Boolean = recoveredWithoutRoute.also { recoveredWithoutRoute = false }

    /** The message of a build that failed, a string resource. */
    var errorMessage by mutableStateOf<Int?>(null)

    /** Places chosen now become the next destination after the finish (the overview's "Add destination"). */
    var isAppending by mutableStateOf(false)

    /** A workout began or ended, a navigation's or its own: it goes on in the background while it runs. */
    var onActiveChanged: ((Boolean) -> Unit)? = null

    /** A navigation or a workout waits for the location access: the app's note asks for it, then it is tried again. */
    var onLocationNeeded: ((retry: () -> Unit) -> Unit)? = null
    var isActive = false
        private set(value) {
            if (field == value) return
            field = value
            onActiveChanged?.invoke(value)
        }

    /** A workout ended with something done: held for the health data until its summary is left. */
    var onWorkoutDone: ((WearWorkout) -> Unit)? = null

    /** A workout's summary is left, kept or deleted. */
    var onSummaryLeft: ((id: Long, isDeleted: Boolean) -> Unit)? = null

    /** The marks of the route's points and the route changed: the map's marks follow. */
    var onPointsChanged: (() -> Unit)? = null

    val canAddStop: Boolean get() = phase == Phase.PREVIEW && destination != null && !isFollowingTrack
    val canAppendDestination: Boolean get() = canAddStop

    /** A place does not change the route being followed: only its stops can be taken out, to skip them. */
    val canChangeRoute: Boolean get() = phase != Phase.NAVIGATING
    val canStart: Boolean get() = phase == Phase.PREVIEW && type.isNavigable
    val canSwap: Boolean
        get() = startPoint != null && destination != null && phase == Phase.PREVIEW && !isFollowingTrack

    /** A trail, a track or a round trip can go the other way. */
    val canReverse: Boolean get() = phase == Phase.PREVIEW && (isFollowingTrack || isLoop)

    // The finish where it starts, through stops.
    private val isLoop: Boolean
        get() {
            val finish = destination ?: return false
            val start = planningStart ?: return false
            return stops.size > 1 && metersBetween(start.first, start.second, finish.lat, finish.lon) < SAME_START_M
        }

    /** A start chosen by the user, or the user's position. */
    private val planningStart: Pair<Double, Double>?
        get() = startPoint?.let { it.lat to it.lon } ?: model.myPosition()

    /**
     * Where the way to the next place chosen comes from: the finish while destinations are added, else the start chosen
     * or the user; null while it is not known.
     */
    val wayFrom: Pair<Double, Double>?
        get() = if (isAppending) destination?.let { it.lat to it.lon } else planningStart

    /** 3, 2, 1 before a recording or a navigation the user starts. */
    val countdown = StartCountdown(app, taps)

    /** The guidance begins, from the user: to a start chosen on the map by the approach. */
    fun start() {
        if (canStart && canLocate(::start)) countdown.run(type, workout.isRunning) { start(isByUser = true) }
    }

    /** The user cancelled the wait of Go, or left the planned route's screen: the next position does not start it. */
    fun cancelWaitingForPosition() = positionWait.end()

    // [isByUser]: Go; else a route that starts once built, or the position waited for.
    private fun start(isByUser: Boolean) {
        val data = route
        if (!canStart || data == null || !canLocate { start(isByUser) }) return
        // Not from the last known position of long ago (the core's bound): the next position starts it, as on watchOS.
        val position = model.lastLocation
        val age = position?.let { (SystemClock.elapsedRealtimeNanos() - it.elapsedRealtimeNanos) / NANOS_PER_S } ?: -1.0
        if (!RouterNative.nativeIsPositionFreshForStart(age)) {
            positionWait.begin(isAfterGo = isByUser)
            return
        }
        positionWait.end()
        startPoint = null
        failedResume = null
        isAppending = false
        missingMaps = null
        startMeters = data.distanceMeters
        // A route taken on the way goes on with it. With an approach, the workout begins at the route's start unless
        // the user takes the approach in.
        if (!workout.isRunning) {
            val waitsForRoute = data.approach.distanceMeters > 0 && !includesApproachInWorkout
            workout.begin(type, isFree = false, waitsForRoute, model.lastLocation, destination?.name.orEmpty())
        }
        phase = Phase.NAVIGATING
        onNextStart?.invoke()
        onNextStart = null
        keepFollowed(data)
        approachPosition.clear()
        if (isOnApproachOnly) model.lastLocation?.let { approachPosition.keep(it.latitude, it.longitude) }
        onPointsChanged?.invoke()
        model.setNavigating(true, isBicycle = type == RouteType.BICYCLE)
        updateActive()
        guide.start()
    }

    /**
     * What the STEM button starts, as the Ultra's Action button on watchOS: the kind last chosen in the recording menu,
     * a walk before any (wearable::workout_session::GetStartKind).
     */
    val startKind: WorkoutKind
        get() = WorkoutKind.of(SessionNative.nativeStartKind(prefs.getInt(KEY_CHOSEN_KIND, -1)))

    /** A walk or a ride without a route; its start is kept to go back there. */
    fun startWorkout(kind: WorkoutKind, isMenuChoice: Boolean = false) {
        if (workout.isRunning) return
        if (isMenuChoice) prefs.edit().putInt(KEY_CHOSEN_KIND, kind.code).apply()
        if (!canLocate { startWorkout(kind) }) return
        countdown.run(kind.type, isOutingRunning = false) {
            cancel()
            keepType(kind.type)
            workout.begin(kind.type, isFree = true, waitsForRoute = false, at = model.lastLocation, name = "")
            updateActive()
            model.showMyPosition()
        }
    }

    /**
     * The finish is reached, the route gone: told with the way done, or, false, the workout goes on from the mark the
     * way back led to.
     */
    fun didArrive(): Boolean {
        val endsOuting = workout.endsAtArrival(destination?.backMark, outingName)
        // Measured along the positions; a short way between two of them by the route.
        if (endsOuting) endWorkout(true, startMeters, route?.elevation?.ascent) else cancel()
        return endsOuting
    }

    /** The user ends the navigation or the workout on the way: told what was done, if anything. */
    fun stop() {
        val left = guide.state?.takeIf { !it.isOnApproach }?.routeMetersLeft
        val elevation = route?.elevation
        val ascent = if (left == null || elevation == null) null else elevation.ascent - elevation.ascentLeft(left)
        endWorkout(isReached = false, routeMeters = null, routeAscent = ascent?.coerceAtLeast(0.0))
    }

    private fun endWorkout(isReached: Boolean, routeMeters: Double?, routeAscent: Double?) {
        recoveredWithoutRoute = false
        dropRecoveredRoute()
        resumingRoute = null
        failedResume = null
        isRetryingResume = false
        val summary = workout.summary(isReached, outingName, routeMeters, routeAscent)
        if (summary != null) {
            // Its journal goes once the summary is on the disk: a kill before saves it again at the next launch.
            workout.history.save(summary, workout::deleteJournal)
            arrival = summary
            onWorkoutDone?.invoke(workout.forHealth(summary))
        }
        workout.end(keepsJournal = summary != null)
        cancel()
        followedFile.delete()
    }

    /** The summary of a workout is left, kept or deleted: its health data goes or is deleted (F30). */
    fun summaryLeft(id: Long, isDeleted: Boolean) {
        onSummaryLeft?.invoke(id, isDeleted)
    }

    /** At the launch: a workout the killed app left is asked about; one killed while it was saved is saved. */
    fun checkRecovery() {
        val left = workout.recover() ?: return
        if (left.isEnded) {
            saveRecovered()
        } else {
            recovered = left
        }
    }

    /** The recovered workout goes on, with its route from where the user is. */
    fun resumeRecovered() {
        // Without the location access the positions would never come: asked first, then going on.
        if (!canLocate(::resumeRecovered)) return
        val wasNavigation = recovered?.isNavigation == true
        recovered = null
        workout.resume()
        // Killed on the approach the journal has no position: the last one kept there, with the way to the route.
        val last = if (workout.waitsForRoute) approachPosition.last else workout.way.last
        last?.let { (lat, lon) -> model.followFrom(lat, lon) }
        updateActive()
        pendingRoute = FollowedRoute.read(followedFile)?.takeIf { it.type.isNavigable }
        recoveredWithoutRoute = isWithoutRoute(wasNavigation, pendingRoute != null)
        recoveredLine = pendingRoute?.latLons
        pendingRoute?.let {
            val approach = if (workout.waitsForRoute) it.entry.approach else FloatArray(0)
            renderer.setRoute(it.latLons, approach, it.entry.parts)
        }
        pendingRoute?.let { route -> if (model.myPosition() != null) resumeRoute(route) }
    }

    // The workout is over: the next position does not take its route up again.
    private fun dropRecoveredRoute() {
        pendingRoute = null
        approachPosition.clear()
        if (recoveredLine == null) return
        // The kept position is no longer the user's.
        model.setWorkoutMark(null)
        recoveredLine = null
        if (route == null) renderer.setRoute(FloatArray(0), FloatArray(0))
    }

    /** Saved as it was at the kill, sent to the phone's Health Connect as any workout is. */
    fun saveRecovered() {
        recovered = null
        workout.sensorsLeftOver()
        endWorkout(isReached = false, routeMeters = null, routeAscent = null)
    }

    /** Not kept: nor its journal, its route or its exercise of Health Services. */
    fun deleteRecovered() {
        recovered = null
        recoveredWithoutRoute = false
        dropRecoveredRoute()
        failedResume = null
        workout.sensorsLeftOver()
        workout.end()
        followedFile.delete()
    }

    /** The user pauses or resumes the workout (Workout.setPausedByUser); the guidance goes on. */
    fun setPausedByUser(paused: Boolean) = workout.setPausedByUser(paused)

    private fun resumeRoute(route: FollowedRoute) {
        pendingRoute = null
        val user = model.myPosition() ?: return
        resumingRoute = route
        keepType(route.type)
        startPoint = null
        val passed = workout.passedMeters ?: 0.0
        val back = route.resumeWayBack(passed, user.first, user.second)
        // The core's decision (wearable::GetResumeCourse), with the stops not passed yet (review 2 P1-6).
        val course = route.resumeCourse(workout.waitsForRoute, passed, user.first, user.second)
        if (back != null) {
            build(route.finish, emptyList(), Course.OfWayBack(back))
        } else if (course.byRoads) {
            course.start?.let { (lat, lon) -> startPoint = Point("", lat, lon) }
            build(route.finish, route.stops)
        } else {
            build(route.finish, route.stops, course.course)
        }
        startsWhenBuilt = phase == Phase.BUILDING
    }

    // The line followed now and its stops left, for a recovered navigation; its progress starts anew with it.
    private fun keepFollowed(data: RouteData) {
        if (phase != Phase.NAVIGATING) return
        writeFollowed(data)
        workout.progress(0.0)
    }

    private fun writeFollowed(data: RouteData) {
        val name = destination?.name.orEmpty()
        val entry = FollowedRoute.Entry(entersAtNearest, data, destination)
        FollowedRoute(type, name, data.line, stops, course == Course.Roads, entry).write(followedFile)
    }

    // Without the user's positions neither guidance nor a workout's way can go on, and without the location access
    // the foreground service would make the system throw from API 34.
    private fun canLocate(retry: () -> Unit): Boolean {
        if (NavigationService.hasLocationAccess(app) && LocationLack.isSwitchedOn(app)) return true
        onLocationNeeded?.invoke(retry)
        return false
    }

    private fun updateActive() {
        isActive = workout.isRunning
    }

    /** The first stop is behind, or the route on without some of them is there. */
    fun goOnThrough(rest: List<Point>) {
        stops = rest
        onPointsChanged?.invoke()
        // Not told again after a recovery; the progress along the line stays.
        route?.let(::writeFollowed)
    }

    /** The approach is done: the route begins. */
    fun didReachRouteStart() {
        // The way to the route's start is not its part (as watchOS without "approach in workout").
        workout.didReachRouteStart(model.lastLocation)
        route?.let { renderer.setRoute(it.line, FloatArray(0), it.parts(course.routeName(destination))) }
    }

    /** The route or its approach built again from the user on the way. */
    fun didRebuild(data: RouteData) {
        route = data
        renderer.setRoute(data.line, data.approach.line, data.parts(course.routeName(destination)))
        keepFollowed(data)
    }

    /** The maps on the watch changed: the router routes over them; a route that waited for them is built. */
    fun mapsChanged(countryMaps: List<String>) {
        router.countries = countryMaps
        val missing = missingMaps ?: return
        val left = missing.ids.filterNot { it in countryMaps }
        missingMaps = if (left.isEmpty()) null else missing.copy(ids = left)
        if (left.isEmpty() && (if (missing.blocksRoute) phase == Phase.IDLE else phase == Phase.PREVIEW)) {
            retryBuild?.invoke()
        }
    }

    /** "Route to": the place becomes the finish; stops stay while they can be added. */
    fun routeTo(name: String, lat: Double, lon: Double) = routeTo(Point(name, lat, lon))

    fun routeTo(finish: Point) {
        if (!canChangeRoute) return
        if (planningStart == null) {
            waitingDestination = finish
            onPointsChanged?.invoke()
            return
        }
        build(finish.copy(trail = null), if (canAddStop) stops else emptyList())
    }

    // The finish that waited for the start; of a trail its point nearest from there.
    private fun buildWaiting(waiting: Point) = trailGoal.findFinish(waiting, planningStart) { finish ->
        if (waitingDestination?.id != waiting.id || phase != Phase.IDLE) return@findFinish
        if (finish != null) return@findFinish build(finish, emptyList())
        waitingDestination = null
        trailGoal.tellOnTrail()
        onPointsChanged?.invoke()
    }

    /** Guidance along a trail, from the tapped point of it or from its end nearer to the user. */
    fun follow(trail: Trail, type: RouteType, entry: Pair<Double, Double>?, isReversed: Boolean = false) {
        if (!canChangeRoute) return
        startPoint = null
        keepType(type)
        // The finish is known once the route is built.
        build(Point(trail.name, 0.0, 0.0), emptyList(), Course.OfTrail(trail, entry, isReversed), isNewWay = true)
    }

    /** A round trip through its points back to the start: the user's position, or the point it was looked for from. */
    fun follow(loop: Loop, request: LoopRequest, name: String) {
        if (!canChangeRoute) return
        val user = model.myPosition()
        val isFromUser = user != null && metersBetween(user.first, user.second, request.lat, request.lon) < SAME_START_M
        startPoint = if (isFromUser) null else Point(name, request.lat, request.lon)
        keepType(request.type)
        val via =
            loop.names.mapIndexed { i, pointName ->
                Point(pointName, loop.points[i * 2].toDouble(), loop.points[i * 2 + 1].toDouble())
            }
        build(Point(name, request.lat, request.lon), via, isNewWay = true)
    }

    /** Along the way of an earlier workout, from its end nearer to the user. */
    fun follow(way: WorkoutSummary, name: String) {
        if (way.track.isShown) follow(way.track.latLons, way.followedType, name)
    }

    /** Along a line of latitude and longitude pairs, a track, from its end nearer to the user. */
    fun follow(line: FloatArray, type: RouteType, name: String) {
        val user = model.myPosition()
        if (!canChangeRoute || line.size < 4) return

        fun metersTo(i: Int) =
            user?.let { metersBetween(it.first, it.second, line[i].toDouble(), line[i + 1].toDouble()) } ?: 0.0
        startPoint = null
        keepType(type)
        val isReversed = metersTo(line.size - 2) < metersTo(0)
        build(Point(name, 0.0, 0.0), emptyList(), Course.OfTrack(if (isReversed) reversed(line) else line), true)
    }

    /**
     * The phone's route taken over by the watch, followed from the watch or gone on with when the phone is lost: on
     * forward from the user's point on it, with no approach, started once built with no second tap (wearos F28),
     * recorded from then as a walk or a ride by its kind (wearable::phone_route::GetHandOverLine; [metersLeft]: what
     * the phone had left of it, when known).
     */
    fun takeOver(line: FloatArray, type: RouteType, name: String, metersLeft: Double?) {
        if (!canChangeRoute || line.size < 4) return
        val user = model.myPosition()
        startPoint = null
        keepType(type)
        val rest = user?.let { RouterNative.nativeHandOverLine(line, metersLeft ?: -1.0, it.first, it.second) } ?: line
        build(Point(name, 0.0, 0.0), emptyList(), Course.OfTrack(rest, hasApproach = false))
        startsWhenBuilt = phase == Phase.BUILDING
    }

    /** Building a route that starts once built (a recovery, the phone's route): what was shown before stays. */
    val isStartingAtOnce: Boolean get() = phase == Phase.BUILDING && startsWhenBuilt

    /** Once, when the next navigation starts: the phone's route then goes from the map. */
    var onNextStart: (() -> Unit)? = null

    /**
     * Back to a mark or to where the outing began, followed at once: along the walked track or by the roads
     * (wearable::GetWayBack). The workout goes on, and ends at the start, not at a mark ([Workout.endsAtArrival]).
     */
    fun goBack(choice: BackChoice, name: String) =
        goBack(choice, name, if (phase == Phase.NAVIGATING) outingName else "")

    private fun goBack(choice: BackChoice, name: String, outingName: String) {
        val back = workout.wayBack(choice) ?: return
        startPoint = null
        keepType(workout.type)
        val course = if (back.line.isEmpty()) Course.Roads else Course.OfWayBack(back)
        build(Point(name, back.lat, back.lon, outingName = outingName, backMark = choice.mark), emptyList(), course)
        startsWhenBuilt = phase == Phase.BUILDING
        retryBuild = { goBack(choice, name, outingName) }
    }

    /** The trail, the track or the round trip the other way. */
    fun reverse() {
        val finish = destination ?: return
        if (!canReverse) return
        when (val current = course) {
            is Course.OfTrail -> build(finish, emptyList(), current.copy(isReversed = !current.isReversed))

            is Course.OfTrack ->
                build(finish, emptyList(), Course.OfTrack(reversed(current.latLons), fromStart = current.fromStart))

            Course.Roads -> build(finish, stops.reversed())

            // Started once built, never planned.
            is Course.OfWayBack -> Unit
        }
    }

    /** The trail or track entered at its start rather than at its nearest point. */
    fun followFromStart() {
        val finish = destination ?: return
        if (phase != Phase.PREVIEW || !entersAtNearest) return
        when (val current = course) {
            is Course.OfTrail -> build(finish, emptyList(), current.copy(fromStart = true))
            is Course.OfTrack -> build(finish, emptyList(), Course.OfTrack(current.latLons, current.hasApproach, true))
            is Course.OfWayBack, Course.Roads -> Unit
        }
    }

    fun keepType(newType: RouteType) {
        type = newType
        prefs.edit().putInt(KEY_TYPE, newType.code).apply()
    }

    /** "Route from": the place becomes the start; the finish waiting for it is built to. */
    fun routeFrom(name: String, lat: Double, lon: Double) = setStart(Point(name, lat, lon))

    /** A chosen start, or null for the user's position again. */
    fun setStart(point: Point?) {
        if (!canChangeRoute) return
        startPoint = point
        val waiting = waitingDestination
        val current = destination
        when {
            current == null && waiting != null -> buildWaiting(waiting)
            current != null && phase != Phase.IDLE && !isFollowingTrack -> build(current, stops)
            else -> onPointsChanged?.invoke()
        }
    }

    /** The stop goes into the middle of the way, where it lengthens it least: the core's rule. */
    fun addStop(name: String, lat: Double, lon: Double) {
        val finish = destination ?: return
        if (!canAddStop) return
        val start = planningStart ?: return
        val way = listOf(start) + stops.map { it.lat to it.lon } + (finish.lat to finish.lon)
        val index = WearMapNative.nativeStopIndex(way.flatMap { it.toList() }.toDoubleArray(), lat, lon)
        build(finish, stops.toMutableList().apply { add(index, Point(name, lat, lon)) })
    }

    /** The place becomes the finish, the old finish the last stop, as the phone's "Add destination". */
    fun appendDestination(name: String, lat: Double, lon: Double) {
        val finish = destination ?: return
        if (!canAppendDestination) return
        isAppending = false
        build(Point(name, lat, lon), stops + finish)
    }

    fun removeStop(stop: Point) {
        val finish = destination?.takeIf { canRemoveStop } ?: return
        if (phase == Phase.NAVIGATING && guide.leaveOut(stop)) return
        build(finish, stops.filter { it.id != stop.id })
    }

    /** A stop earlier (-1) or later (+1) on the way. */
    fun moveStop(stop: Point, offset: Int) {
        val finish = destination ?: return
        val index = stops.indexOfFirst { it.id == stop.id }
        val other = index + offset
        if (index < 0 || other !in stops.indices) return
        val moved = stops.toMutableList()
        moved[index] = moved[other].also { moved[other] = moved[index] }
        build(finish, moved)
    }

    /** The last stop becomes the finish; without stops the route goes. */
    fun removeFinish() {
        if (stops.isEmpty()) {
            cancel()
        } else {
            build(stops.last(), stops.dropLast(1))
        }
    }

    fun changeType(newType: RouteType) {
        if (newType == type) return
        keepType(newType)
        val finish = destination ?: return
        if (phase != Phase.IDLE) build(finish, stops, course)
    }

    /** The chosen start and the finish change places, the stops reversed. */
    fun swapStartAndFinish() {
        val start = startPoint ?: return
        val finish = destination ?: return
        if (!canSwap) return
        startPoint = finish.copy(id = UUID.randomUUID())
        build(start.copy(id = UUID.randomUUID()), stops.reversed())
    }

    /** Drops the route; a workout goes on until it is stopped. */
    fun cancel() {
        onNextStart = null
        dropRoute()
        plan.leave()
        // The route is no longer followed: a recovery does not take it again.
        followedFile.delete()
        updateActive()
        missingMaps = null
        startPoint = null
        waitingDestination = null
        isAppending = false
        retryBuild = null
        onPointsChanged?.invoke()
    }

    /** No more points are asked for: the added ones stay, half a route goes. */
    fun stopAsking() {
        if (isAppending) isAppending = false else cancel()
    }

    fun dismissMissingMaps() {
        missingMaps = null
    }

    /** [onRouterGone] runs once the router no longer reads the map's data, on its thread. */
    fun release(onRouterGone: () -> Unit) {
        // Released only without a workout running, or with one recovered and not answered for yet.
        countdown.cancel()
        workout.release()
        workout.seaLevel?.close()
        dropRoute()
        router.release(onRouterGone)
    }

    // `isNewWay`: chosen from a list or by its card, not a change of the route planned.
    private fun build(finish: Point, via: List<Point>, by: Course = Course.Roads, isNewWay: Boolean = false) {
        val start = planningStart
        if (start == null) {
            errorMessage = R.string.current_location_unknown_error_title
            return
        }
        retryBuild = { build(finish, via, by, isNewWay) }
        val wasNavigating = phase == Phase.NAVIGATING
        isShownWhole = showsWhole(isNewWay, isMapSeen, phase, isShownWhole)
        dropRoute()
        waitingDestination = null
        startsWhenBuilt = wasNavigating
        destination = finish
        stops = via
        course = by
        phase = Phase.BUILDING
        onPointsChanged?.invoke()
        val number = ++buildNumber
        val buildType = type
        val points = listOf(start) + via.map { it.lat to it.lon } + (finish.lat to finish.lon)
        if (plannedFinish != null && isShownWhole) plan.show(points) else plan.end()
        val user = if (startPoint != null) model.myPosition() else null
        router.run({ router ->
            when (by) {
                Course.Roads -> buildOnThread(router, buildType, points, user)
                else -> followOnThread(router, buildType, by, start)
            }
        }) { result ->
            if (number == buildNumber && phase == Phase.BUILDING) {
                didBuild(result ?: BuildResult(RouteResult.ERROR, null, emptyList()))
            }
        }
    }

    private fun didBuild(result: BuildResult) {
        val data = result.route
        val resumed = resumingRoute
        resumingRoute = null
        if (isRetryingResume) {
            isRetryingResume = false
            guide.didRetry(result.code == RouteResult.SUCCESS && data != null)
        }
        if (result.code != RouteResult.SUCCESS || data == null) {
            if (resumed != null && workout.isRunning && result.code != RouteResult.CANCELLED) failedResume = resumed
            phase = Phase.IDLE
            updateActive()
            destination = null
            plan.leave()
            if (result.code == RouteResult.NEED_MORE_MAPS && result.missing.isNotEmpty()) {
                missingMaps = MissingMaps(result.missing, blocksRoute = true)
            } else if (result.code != RouteResult.CANCELLED) {
                errorMessage = result.code.messageKey
            }
            onPointsChanged?.invoke()
            return
        }
        // The finish where the route ends, on the road.
        val line = data.line
        destination = destination?.copy(lat = line[line.size - 2].toDouble(), lon = line[line.size - 1].toDouble())
        route = data
        plan.end()
        // Its route drawn instead from here.
        recoveredLine = null
        entersAtNearest = result.entersAtNearest || resumed?.entry?.isNearest == true
        missingMaps = if (result.missing.isEmpty()) null else MissingMaps(result.missing, blocksRoute = false)
        phase = Phase.PREVIEW
        renderer.setRoute(data.line, data.approach.line, data.parts(course.routeName(destination)))
        arrivalSeconds = data.arrivalSeconds
        checkDaylight()
        if (startsWhenBuilt) {
            start(isByUser = false)
            return
        }
        model.showBuilt(data, isShownWhole)
        onPointsChanged?.invoke()
    }

    /**
     * As Navigator.checkDaylight: an arrival after the sunset or in the dark, by [arrivalSeconds] (the way left at the
     * user's pace with the rests, the approach included).
     */
    fun checkDaylight() {
        val finish = destination
        if (type == RouteType.RULER || finish == null) {
            daylight = null
            return
        }
        daylight = daylightAt(finish, arrivalSeconds)
    }

    private fun dropRoute() {
        ++buildNumber
        startsWhenBuilt = false
        guide.reset()
        model.setNavigating(false)
        router.cancel()
        router.clear()
        if (route != null) renderer.setRoute(FloatArray(0), FloatArray(0))
        route = null
        entersAtNearest = false
        daylight = null
        arrivalSeconds = 0.0
        positionWait.end()
        destination = null
        stops = emptyList()
        course = Course.Roads
        phase = Phase.IDLE
    }
}

/** The end of the route to choose while the other is chosen, or the next destination while they are added. */
internal val Navigator.wantedPoint: Navigator.PointKind?
    get() =
        when {
            waitingDestination != null -> Navigator.PointKind.START
            isAppending && canAppendDestination -> Navigator.PointKind.FINISH
            startPoint != null && destination == null && phase == Navigator.Phase.IDLE -> Navigator.PointKind.FINISH
            else -> null
        }

/**
 * The finish of a route by the roads while it is built. A trail, a track and a recovered line are on the map already.
 */
internal val Navigator.plannedFinish: Navigator.Point?
    get() =
        destination.takeIf {
            phase == Navigator.Phase.BUILDING && !isFollowingTrack && recoveredLine == null
        }

/** The points of a route being built on the map, as MapModel.setPlanned on watchOS. */
private class PlanOnMap(private val model: MapModel) {
    // The map followed the user before: without a route it does again.
    private var followsAfter = false

    /** One move of the map: the line comes where the points are. */
    fun show(points: List<Pair<Double, Double>>) {
        followsAfter = model.isFollowing || followsAfter
        model.showAll(points.flatMap { (lat, lon) -> listOf(lat.toFloat(), lon.toFloat()) }.toFloatArray())
    }

    fun end() {
        followsAfter = false
    }

    /** No route to come. */
    fun leave() {
        // Unless the user moved the map.
        if (followsAfter && model.fit.isShowing) model.showMyPosition()
        end()
    }
}

/** Of a stop, as on the map. */
internal fun Navigator.letterOf(stop: UUID): String =
    stops.indexOfFirst { it.id == stop }.takeIf { it >= 0 }?.let(::stopLetter).orEmpty()

/** Planning, or navigating, to skip one: the core's rule. */
internal val Navigator.canRemoveStop: Boolean
    get() =
        WearMapNative.nativeMayRemoveStop(
            isRoutePlanned = phase == Navigator.Phase.PREVIEW,
            isRouteFollowed = phase == Navigator.Phase.NAVIGATING,
            isAlongTrack = isFollowingTrack,
        )

/** The route's point nearest to a point of the map within the radius: to remove it, as the phone's marks. */
internal fun Navigator.routePoint(
    lat: Double,
    lon: Double,
    radiusMeters: Double,
): Pair<Navigator.Point, Navigator.PointKind>? {
    if (isFollowingTrack) return null
    val candidates =
        buildList {
            stops.forEach { add(it to Navigator.PointKind.STOP) }
            startPoint?.let { add(it to Navigator.PointKind.START) }
            if (phase == Navigator.Phase.PREVIEW) destination?.let { add(it to Navigator.PointKind.FINISH) }
        }
    return candidates
        .map { it to metersBetween(lat, lon, it.first.lat, it.first.lon) }
        .filter { it.second <= radiusMeters }
        .minByOrNull { it.second }
        ?.first
}

// The light at the finish, reached this long from now; null by day.
private fun daylightAt(finish: Navigator.Point, arrivalSeconds: Double): Navigator.Daylight? {
    val now = System.currentTimeMillis()
    val arrival = now + (arrivalSeconds * MS_PER_S).toLong()
    val values =
        RouterNative.nativeArrivalLight(finish.lat, finish.lon, now / MS_PER_S_LONG, arrival / MS_PER_S_LONG)
    val light = Navigator.Light.entries[values[0].toInt()]
    return if (light == Navigator.Light.DAY) null else Navigator.Daylight(light, values[1] * MS_PER_S_LONG)
}

private const val PREFS = "route"
private const val KEY_TYPE = "type"
private const val KEY_CHOSEN_KIND = "chosenKind"
private const val KEY_APPROACH_IN_WORKOUT = "approachInWorkout"
private const val FOLLOWED_FILE = "workout.route"
private const val SAME_START_M = 30.0
private const val STOP_LETTERS = "BCDEFGHIJKLMNOPQRSTUVWXYZ"
private const val MS_PER_S = 1000.0
private const val MS_PER_S_LONG = 1000L
private const val NANOS_PER_S = 1e9

// wearable::daylight::Light.

private fun metersBetween(lat1: Double, lon1: Double, lat2: Double, lon2: Double): Double {
    val result = FloatArray(1)
    Location.distanceBetween(lat1, lon1, lat2, lon2, result)
    return result[0].toDouble()
}

/** A recovered navigation whose route file is gone goes on as a plain recording: the screens tell so. */
internal fun isWithoutRoute(wasNavigation: Boolean, hasRouteFile: Boolean): Boolean = wasNavigation && !hasRouteFile

/**
 * " +1" after an arrival's time when it is after today on the watch's clock (wearable::daylight::GetDaysAfter), as
 * Navigator.arrivalDayMark on watchOS; empty today.
 */
internal fun arrivalDayMark(nowMillis: Long, arrivalMillis: Long): String {
    val zone = TimeZone.getDefault()
    val days =
        RouterNative.nativeDaysAfter(
            nowMillis / MS_PER_S_LONG,
            (zone.getOffset(nowMillis) / MS_PER_S_LONG).toInt(),
            arrivalMillis / MS_PER_S_LONG,
            (zone.getOffset(arrivalMillis) / MS_PER_S_LONG).toInt(),
        )
    return if (days > 0) " +$days" else ""
}

/** A stop's letter as the phone's route marks: B, C… after the start's A, then numbers. */
internal fun stopLetter(index: Int): String = STOP_LETTERS.getOrNull(index)?.toString() ?: (index + 2).toString()

/**
 * Whether the map shows the route about to be built whole: a new one, or one changed in a list (a bookmark for its
 * finish, its points): that may be far from what the map shows. One changed on the map (a point added, moved or taken
 * out) leaves it as the user looks at it. Changed again while it is built ([phase] before), it is as it was to be
 * ([wasToBe]). As Navigator.showsWhole on watchOS.
 */
internal fun showsWhole(isNewWay: Boolean, isMapSeen: Boolean, phase: Navigator.Phase, wasToBe: Boolean) = when {
    isNewWay || phase == Navigator.Phase.IDLE -> true

    // Followed at once.
    phase == Navigator.Phase.NAVIGATING -> false

    !isMapSeen -> true

    phase == Navigator.Phase.BUILDING -> wasToBe

    else -> false
}

private fun MapModel.showBuilt(route: RouteData, isWhole: Boolean) =
    if (isWhole) showAll(route.approach.line + route.line) else fit.dropFit()
