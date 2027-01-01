package app.organicmaps.wear.route

import android.content.SharedPreferences
import android.location.Location
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.map.MapRenderer
import java.io.File

/**
 * A workout and its route over a kill of the app: the route followed is kept while it is ([FollowedRoute]); at the next
 * launch the user is asked about the workout left, which goes on with its route from where the user is, is saved or is
 * deleted. Main thread.
 */
internal class RouteRecovery(
    private val navigator: Navigator,
    private val renderer: MapRenderer,
    prefs: SharedPreferences,
) {
    private val model = navigator.model
    private val workout = navigator.workout
    private val followedFile = File(navigator.app.filesDir, FOLLOWED_FILE)
    private val approachPosition = ApproachPosition(prefs)

    /** A workout the killed app left, paused until the user resumes it, saves it or deletes it. */
    var asked by mutableStateOf<Workout.Recovered?>(null)
        private set

    /**
     * Continue of a recovered navigation found no route file and went on as a plain recording: told once by the
     * screens ([takeWithoutRoute]), cleared when read or when the workout ends.
     */
    var wentOnWithoutRoute by mutableStateOf(false)
        private set

    /**
     * The recovered navigation's line as it was kept (latitude and longitude pairs), drawn from Continue until its
     * route is built again at the first position; null otherwise (S11: watchOS builds it at once from the last known
     * position).
     */
    var line by mutableStateOf<FloatArray?>(null)
        private set

    // The route of a recovered workout, taken again once the user's position is known.
    private var pendingRoute by mutableStateOf<FollowedRoute?>(null)

    /** Continue waits for the first position to take the recovered route up: "Waiting for GPS…", not a recording. */
    val isWaiting: Boolean get() = pendingRoute != null

    // The recovered route being built again, and one whose build failed: tried again by the rebuilds' pauses
    // (wearable::RouteRebuild) while the workout goes on, as a route lost off it (review 5, P2-6).
    private var resumingRoute: FollowedRoute? = null
    private var failedRoute: FollowedRoute? = null
    private var isRetrying = false

    // The start of the route followed is not reached yet.
    private var isOnApproach = false

    /** The start of the route being built again was marked on the map ([Navigator.wasStartMarked]). */
    val isStartMarked: Boolean get() = resumingRoute?.entry?.isStartMarked == true

    /** Whether Continue went on without the route ([wentOnWithoutRoute]); read once, then cleared. */
    fun takeWithoutRoute(): Boolean = wentOnWithoutRoute.also { wentOnWithoutRoute = false }

    /** At the launch: a workout the killed app left is asked about; one killed while it was saved is saved. */
    fun check() {
        val left = workout.recover() ?: return
        if (left.isEnded) {
            save()
        } else {
            asked = left
        }
    }

    /** The recovered workout goes on, with its route from where the user is. */
    fun resume() {
        // Without the location access the positions would never come: asked first, then going on.
        if (!navigator.canLocate(::resume)) return
        val wasNavigation = asked?.isNavigation == true
        asked = null
        workout.resume()
        // Killed on the approach the journal has no position: the last one kept there, with the way to the route.
        val last = if (workout.waitsForRoute) approachPosition.last else workout.way.last
        last?.let { (lat, lon) -> model.followFrom(lat, lon) }
        navigator.updateActive()
        pendingRoute = FollowedRoute.read(followedFile)?.takeIf { it.type.isNavigable }
        wentOnWithoutRoute = isWithoutRoute(wasNavigation, pendingRoute != null)
        line = pendingRoute?.latLons
        pendingRoute?.let {
            val approach = if (isLeftOnApproach(it)) it.entry.approach else FloatArray(0)
            renderer.setRoute(it.latLons, approach, it.entry.parts)
        }
        if (model.myPosition() != null) takePending()
    }

    /** Saved as it was at the kill, sent to the phone's Health Connect as any workout is. */
    fun save() {
        asked = null
        workout.sensorsLeftOver()
        navigator.endWorkout(isReached = false, routeMeters = null, routeAscent = null)
    }

    /** Not kept: nor its journal, its route or its exercise of Health Services. */
    fun delete() {
        asked = null
        end()
        workout.sensorsLeftOver()
        workout.end()
        forgetFollowed()
    }

    /** A position came: the route waiting for it is built again. */
    fun takePending() {
        pendingRoute?.let(::build)
    }

    /** The build that failed is tried again, by the rebuilds' pauses. */
    fun retry(location: Location) {
        val route = failedRoute ?: return
        if (workout.isRunning && navigator.phase == Navigator.Phase.IDLE && navigator.guide.retriesResume(location)) {
            failedRoute = null
            isRetrying = true
            build(route)
        }
    }

    // A file of an older version does not tell: then only a workout that waits for the start does.
    private fun isLeftOnApproach(route: FollowedRoute) = route.entry.isOnApproach || workout.waitsForRoute

    private fun build(route: FollowedRoute) {
        pendingRoute = null
        val user = model.myPosition() ?: return
        resumingRoute = route
        navigator.keepType(route.type)
        navigator.startPoint = null
        val passed = workout.passedMeters ?: 0.0
        val back = route.resumeWayBack(passed, user.first, user.second)
        // The core's decision (wearable::GetResumeCourse), with the stops not passed yet (review 2 P1-6).
        val course = route.resumeCourse(isLeftOnApproach(route), passed, user.first, user.second)
        if (back != null) {
            navigator.build(route.finish, emptyList(), Course.OfWayBack(back))
        } else if (course.byRoads) {
            course.start?.let { (lat, lon) -> navigator.startPoint = Navigator.Point("", lat, lon) }
            navigator.build(route.finish, route.stops, knownRoads = route.entry.knownRoads)
        } else {
            navigator.build(route.finish, route.stops, course.course)
        }
        navigator.startWhenBuilt()
    }

    /** Any route's build is done: the recovered one it was of, if it was. */
    fun didBuild(result: BuildResult): FollowedRoute? {
        val isBuilt = result.code == RouteResult.SUCCESS && result.route != null
        val resumed = resumingRoute
        resumingRoute = null
        if (isRetrying) {
            isRetrying = false
            navigator.guide.didRetry(isBuilt)
        }
        if (isBuilt) {
            // Its route drawn instead from here.
            line = null
        } else if (resumed != null && workout.isRunning && result.code != RouteResult.CANCELLED) {
            failedRoute = resumed
        }
        return resumed
    }

    /** The guidance along a route begins. */
    fun didStart(data: RouteData) {
        failedRoute = null
        isOnApproach = data.approach.distanceMeters > 0
        keepFollowed(data)
        approachPosition.clear()
        model.lastLocation?.let(::keepOnApproach)
    }

    /** The start reached or the line joined: a recovery does not lead back to the start. */
    fun didReachRouteStart(data: RouteData) {
        isOnApproach = false
        writeFollowed(data)
    }

    /** On the way to the route's start with the workout waiting for it: the journal has no position. */
    fun keepOnApproach(location: Location) {
        if (navigator.phase == Navigator.Phase.NAVIGATING && workout.waitsForRoute) {
            approachPosition.keep(location.latitude, location.longitude)
        }
    }

    /** The line followed now and its stops left; its progress starts anew with it. */
    fun keepFollowed(data: RouteData) {
        if (navigator.phase != Navigator.Phase.NAVIGATING) return
        writeFollowed(data)
        workout.progress(0.0)
    }

    /** As [keepFollowed], the progress along the line stays. */
    fun writeFollowed(data: RouteData) {
        val finish = navigator.destination
        val entry = FollowedRoute.Entry(navigator, data, isOnApproach)
        val isRoads = !navigator.isFollowingTrack
        FollowedRoute(navigator.type, finish?.name.orEmpty(), data.line, navigator.stops, isRoads, entry)
            .write(followedFile)
    }

    /** The route is no longer followed: a recovery does not take it again. */
    fun forgetFollowed() {
        followedFile.delete()
    }

    /** The workout is over: the next position does not take its route up again. */
    fun end() {
        wentOnWithoutRoute = false
        resumingRoute = null
        failedRoute = null
        isRetrying = false
        pendingRoute = null
        approachPosition.clear()
        if (line == null) return
        // The kept position is no longer the user's.
        model.setWorkoutMark(null)
        line = null
        if (navigator.route == null) renderer.setRoute(FloatArray(0), FloatArray(0))
    }

    private companion object {
        const val FOLLOWED_FILE = "workout.route"
    }
}

/** A recovered navigation whose route file is gone goes on as a plain recording: the screens tell so. */
internal fun isWithoutRoute(wasNavigation: Boolean, hasRouteFile: Boolean): Boolean = wasNavigation && !hasRouteFile
