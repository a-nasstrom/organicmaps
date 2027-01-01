package app.organicmaps.wear.ui

import android.net.Uri
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.graphics.layer.GraphicsLayer
import androidx.compose.ui.graphics.layer.drawLayer
import androidx.compose.ui.graphics.rememberGraphicsLayer
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.Density
import androidx.navigation.NavGraphBuilder
import androidx.navigation.NavHostController
import androidx.navigation.NavType
import androidx.navigation.navArgument
import androidx.wear.compose.foundation.LocalReduceMotion
import androidx.wear.compose.material3.AppScaffold
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.navigation.SwipeDismissableNavHost
import androidx.wear.compose.navigation.composable
import androidx.wear.compose.navigation.rememberSwipeDismissableNavController
import app.organicmaps.wear.R
import app.organicmaps.wear.map.Appearance
import app.organicmaps.wear.map.Palette
import app.organicmaps.wear.route.LocationLack
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteEnd
import app.organicmaps.wear.route.letterOf
import app.organicmaps.wear.route.showWhole
import kotlinx.coroutines.flow.filterNotNull
import kotlinx.coroutines.flow.first

/** The app's screens: the map first, the place, its menu, the layers, the settings and the maps, as on watchOS. */
@Composable
internal fun WearApp(state: AppState) {
    ScaledToWatch {
        MaterialTheme {
            val reducesMotion = LocalReduceMotion.current
            SideEffect { state.model.flights.areAtOnce = reducesMotion }
            val mapCover = remember { MapCover(state.model::setMapCovered) }
            CompositionLocalProvider(
                LocalMainActions provides state.mainActions,
                LocalMapCover provides mapCover,
                LocalPalette provides Palette.of(state.view),
                LocalMapView provides state.view,
                LocalMovesOn provides (state.ambient == null && !reducesMotion),
            ) {
                Screens(state)
                // Over whatever screen was open: raising the wrist shows it again.
                state.ambient?.let { AlwaysOnScreen(state.navigator, it) }
            }
        }
    }
}

/**
 * The screens drawn in proportion to the watch: on a watch narrower than the 227 dp one everything is smaller by the
 * same share, text included, as watchOS draws the 40 mm watch smaller than the 45 mm one. Material 3 for Wear OS
 * keeps its sizes in dp, so that its buttons and text take much more of a small round screen.
 */
@Composable
internal fun ScaledToWatch(content: @Composable () -> Unit) {
    val density = LocalDensity.current
    val scale = (LocalConfiguration.current.screenWidthDp / REFERENCE_WIDTH_DP).coerceAtMost(1f)
    InDensity(Density(density.density * scale, density.fontScale), content = content)
}

@Composable
private fun Screens(state: AppState) {
    AppScaffold {
        if (AccessNotes(state)) return@AppScaffold
        val navController = rememberSwipeDismissableNavController()
        var isMapOnTop by remember { mutableStateOf(true) }
        // The compass and the frames wait while a list is over the map.
        LaunchedEffect(navController) {
            var wasOnPlan = true
            navController.currentBackStackEntryFlow.collect {
                isMapOnTop = it.destination.route == Screen.MAP
                // The planned route's map and overview left for another screen: its Go does not start behind it. A
                // recovered or handed over route waits on.
                val isOnPlan = isMapOnTop || it.destination.route == Screen.ROUTE
                if (wasOnPlan && !isOnPlan && state.navigator.isWaitingAfterGo) {
                    state.navigator.cancelWaitingForPosition()
                }
                wasOnPlan = isOnPlan
                // At the arrival the map stays until the summary over it is drawn, not a black one.
                if (it.destination.route == Screen.SUMMARY) awaitNextScreen()
                state.model.setMapShown(isMapOnTop)
                if (isMapOnTop) state.mapShown()
                // A place's page is of one on the map.
                state.navigator.isMapSeen = isMapOnTop || it.destination.route == Screen.PLACE
            }
        }
        val context = LocalContext.current
        val history = remember { SearchHistory(context) }
        val outingPage = rememberGraphicsLayer()
        SwipeDismissableNavHost(navController = navController, startDestination = Screen.MAP) {
            mapScreens(state, navController) { isMapOnTop }
            mapsScreens(state, navController)
            searchScreens(state, history, navController)
            trailScreens(state, navController)
            routeScreens(state, navController, outingPage)
            workoutScreens(state, navController)
            bookmarkScreens(state, navController)
            settingsScreens(state, navController)
        }
        SummaryAtEnd(state, navController, outingPage)
        RouteAlerts(state, navController)
        if (state.ambient == null) BackAtStartDialog(state.navigator)
        RecoveryDialog(state)
        if (state.ambient == null) StartCountdownScreen(state.navigator.countdown)
        if (state.ambient == null) RebuildFailureDialog(state.navigator)
        StopDialog(state, navController)
        PhoneDialogs(state)
        CancelDownloadDialog(state.maps)
        // Accepting the phone's route over another screen leads back to the map.
        LaunchedEffect(state.mapRequests) {
            if (state.mapRequests > 0) navController.popBackStack(Screen.MAP, inclusive = false)
        }
        // A recording may begin by a button of the watch over any screen (AppSession.recordOrMark): its map is seen.
        val isRunning = state.navigator.workout.isRunning
        LaunchedEffect(isRunning) {
            if (isRunning) navController.popBackStack(Screen.MAP, inclusive = false)
        }
        AskedScreens(state, navController)
    }
}

// The summary opens before the outing's end is drawn: what is on the screen, the map or the outing's page, stays while
// it is laid out. Dimmed, the arrival is told by the screen with the wrist down (AlwaysOnScreen).
@Composable
private fun SummaryAtEnd(state: AppState, navController: NavHostController, outingPage: GraphicsLayer) {
    var isPageKept by remember { mutableStateOf(false) }
    if (isPageKept) Canvas(Modifier.fillMaxSize()) { drawLayer(outingPage) }
    LaunchedEffect(navController) {
        snapshotFlow { state.navigator.arrival?.id?.takeIf { state.ambient == null } }.filterNotNull().collect {
            isPageKept = navController.currentDestination?.route == Screen.NAVIGATION
            navController.navigate(Screen.summary(it)) { popUpTo(Screen.MAP) }
            awaitNextScreen()
            isPageKept = false
        }
    }
}

// It stays after its answer until the next screen is drawn: laid out meanwhile, the summary left the watch black.
@Composable
private fun StopDialog(state: AppState, navController: NavHostController) {
    val navigator = state.navigator
    val isRunning = navigator.workout.isRunning
    LaunchedEffect(isRunning) {
        if (isRunning) return@LaunchedEffect
        awaitNextScreen()
        state.stopQuestion = null
    }
    val question = state.stopQuestion
    ConfirmDialog(question != null, question?.let { stringResource(it) }.orEmpty(), { state.stopQuestion = null }) {
        // Tapped twice, it does not take the summary away.
        if (navigator.workout.isRunning) {
            navigator.stop()
            navController.popBackStack(Screen.MAP, inclusive = false)
        }
    }
}

// Opened by what is done on the map.
@Composable
private fun AskedScreens(state: AppState, navController: NavHostController) {
    // A long tap on a region zoomed out opens the maps of its country.
    val country = state.openDownload
    LaunchedEffect(country) {
        if (country != null) {
            state.openDownload = null
            navController.navigate(Screen.download(country))
        }
    }
    LaunchedEffect(state.opensLoops) {
        if (state.opensLoops) {
            state.opensLoops = false
            navController.navigate(Screen.LOOP) { popUpTo(Screen.MAP) }
        }
    }
    LaunchedEffect(state.opensRoute) {
        if (state.opensRoute) {
            state.opensRoute = false
            navController.navigate(Screen.ROUTE) { popUpTo(Screen.MAP) }
        }
    }
}

// The map, its place and its menu.
private fun NavGraphBuilder.mapScreens(state: AppState, navController: NavHostController, isMapOnTop: () -> Boolean) {
    composable(Screen.MAP) {
        val links =
            MapLinks(
                menu = { navController.navigate(Screen.MENU) },
                search = { navController.navigate(Screen.SEARCH) },
                place = { navController.navigate(Screen.PLACE) },
                maps = { navController.navigate(Screen.MAPS) },
                route = {
                    val phase = state.navigator.phase
                    val hasPlan = phase == Navigator.Phase.BUILDING || phase == Navigator.Phase.PREVIEW
                    navController.navigate(if (hasPlan) Screen.ROUTE else Screen.NAVIGATION)
                },
                shownWay = {
                    val way = state.trails.way
                    state.openTrail = state.trails.preview?.trail
                    navController.navigate(if (way != null) Screen.summary(way.id) else Screen.TRAIL)
                },
            )
        MapDirection { MapScreen(state, isOnTop = isMapOnTop(), links) }
    }
    composable(Screen.PLACE) {
        state.selection?.let { PlaceScreen(state, it) { navController.popBackStack(Screen.MAP, inclusive = false) } }
    }
    composable(Screen.MENU) { MainMenu(state, navController) }
    composable(Screen.LAYERS) { LayersScreen(state) { navController.navigate(Screen.MAPS) } }
}

/** The main menu, as MenuScreen in ListScreens.swift. */
@Composable
private fun MainMenu(state: AppState, navController: NavHostController) {
    val myPosition = stringResource(R.string.core_my_position)
    val iAmHere = stringResource(R.string.share_my_position)
    val go = { screen: String -> { navController.navigate(screen) } }
    val toMap: () -> Unit = { navController.popBackStack(Screen.MAP, inclusive = false) }
    val updateMaps = stringResource(R.string.downloader_update_maps).takeUnless { state.maps.updates.isEmpty }
    val navigator = state.navigator
    // The core's entries in its order, the same as on watchOS (wearable::screen::GetMenu).
    val entries =
        ScreenLists.menu(
            isActive = navigator.phase != Navigator.Phase.IDLE || navigator.workout.isRunning,
            hasPhoneRoute = state.phoneRoute.route != null,
            isPhoneGuiding = state.isPhoneGuiding,
            isRecording = navigator.workout.isRunning,
            hasPosition = state.model.myPosition() != null,
            hasDirection = state.direction.isSet,
        )
    val links = MenuLinks(go, toMap, updateMaps)
    MenuScreen(entries.mapNotNull { menuItem(it, state, links, myPosition, iAmHere) })
}

/** The menu's rows wanted during an outing, after its cards. */
@Composable
private fun outingMenu(state: AppState, navController: NavHostController): List<MenuRow> {
    val myPosition = stringResource(R.string.core_my_position)
    val iAmHere = stringResource(R.string.share_my_position)
    // The position is no state of Compose's: looked at again as the outing's values come.
    val hasPosition by remember {
        derivedStateOf {
            state.navigator.workout.values
            state.model.myPosition() != null
        }
    }
    val links =
        MenuLinks(
            go = { screen -> { navController.navigate(screen) } },
            toMap = { navController.popBackStack(Screen.MAP, inclusive = false) },
            updateMaps = null,
        )
    val canSkip = state.navigator.guide.stopToSkip != null
    return ScreenLists.outingMenu(state.isPhoneGuiding, hasPosition, state.direction.isSet, canSkip).mapNotNull {
        menuItem(it, state, links, myPosition, iAmHere)
    }
}

/** Where the menu's rows lead. */
private class MenuLinks(val go: (String) -> () -> Unit, val toMap: () -> Unit, val updateMaps: String?)

@Suppress("CyclomaticComplexMethod")
@Composable
private fun menuItem(
    entry: ScreenLists.MenuEntry,
    state: AppState,
    links: MenuLinks,
    myPosition: String,
    iAmHere: String,
): MenuRow? {
    val go = links.go
    return when (entry) {
        ScreenLists.MenuEntry.STOP,
        ScreenLists.MenuEntry.PHONE_ROUTE,
        ScreenLists.MenuEntry.GO_ON_WITH_WATCH,
        ScreenLists.MenuEntry.STOP_PHONE,
        -> firstMenuItem(entry, state, links)

        ScreenLists.MenuEntry.START_GROUP -> MenuHeader(stringResource(R.string.watch_menu_start))

        ScreenLists.MenuEntry.RECORD ->
            MenuItem(R.drawable.ic_record, R.string.start_track_recording, onClick = go(Screen.START_WORKOUT))

        ScreenLists.MenuEntry.ROUND_TRIP ->
            MenuItem(R.drawable.ic_loop, R.string.watch_loop_title, onClick = go(Screen.LOOP))

        ScreenLists.MenuEntry.PLACE_GROUP -> MenuHeader(stringResource(R.string.watch_route_to_place))

        ScreenLists.MenuEntry.SEARCH -> MenuItem(R.drawable.ic_search, R.string.search, onClick = go(Screen.SEARCH))

        ScreenLists.MenuEntry.SKIP_STOP -> skipStopItem(state.navigator, links.toMap)

        ScreenLists.MenuEntry.PICK_POINT ->
            MenuItem(R.drawable.ic_pick_point, R.string.core_placepage_unknown_place) {
                state.startPicking()
                links.toMap()
            }

        ScreenLists.MenuEntry.CLEAR_DIRECTION ->
            MenuItem(R.drawable.ic_direction, R.string.watch_clear_direction) {
                state.direction.clear()
                links.toMap()
            }

        ScreenLists.MenuEntry.BOOKMARKS ->
            MenuItem(R.drawable.ic_bookmarks, R.string.bookmarks_and_tracks, onClick = go(Screen.BOOKMARKS))

        ScreenLists.MenuEntry.TRAILS ->
            MenuItem(R.drawable.ic_hiking, R.string.watch_trails_nearby, onClick = go(Screen.TRAILS))

        ScreenLists.MenuEntry.MORE_GROUP -> MenuHeader(stringResource(R.string.watch_menu_more))

        ScreenLists.MenuEntry.HISTORY -> MenuItem(
            R.drawable.ic_history,
            R.string.history,
            onClick = go(Screen.WORKOUTS),
        )

        // As the phone's badge of the downloader: maps or terrain to update.
        ScreenLists.MenuEntry.MAPS ->
            MenuItem(R.drawable.ic_download, R.string.watch_maps, links.updateMaps, onClick = go(Screen.MAPS))

        ScreenLists.MenuEntry.LAYERS -> MenuItem(
            R.drawable.ic_layers,
            R.string.layers_title,
            onClick = go(Screen.LAYERS),
        )

        // As the phone's, through its share sheet.
        ScreenLists.MenuEntry.SHARE_LOCATION ->
            MenuItem(R.drawable.ic_share, R.string.share_my_location) {
                // Where the user is by now, not as the list was opened.
                state.model.myPosition()?.let { (lat, lon) -> state.share(lat, lon, myPosition, iAmHere) }
            }

        ScreenLists.MenuEntry.SETTINGS -> MenuItem(
            R.drawable.ic_settings,
            R.string.settings,
            onClick = go(Screen.SETTINGS),
        )
    }
}

private fun skipStopItem(navigator: Navigator, toMap: () -> Unit): MenuItem {
    val letter = navigator.guide.stopToSkip?.let { navigator.letterOf(it.id) }.orEmpty()
    return MenuItem(R.drawable.ic_skip_stop, R.string.watch_skip_stop, named = letter) {
        navigator.guide.skipStop()
        toMap()
    }
}

/** While the phone navigates: nothing of it is over the map. */
@Composable
private fun phoneMenuItem(entry: ScreenLists.MenuEntry, state: AppState, toMap: () -> Unit): MenuItem {
    val name = stringResource(R.string.watch_route_from_phone)
    if (entry == ScreenLists.MenuEntry.GO_ON_WITH_WATCH) {
        return MenuItem(state.phoneRoute.type.icon, R.string.watch_go_on_with_watch) {
            state.followPhoneRoute(name)
            toMap()
        }
    }
    return MenuItem(R.drawable.ic_close, R.string.navigation_stop_button, name, isStop = true) {
        state.closePhoneRoute()
        toMap()
    }
}

/**
 * The menu's first row, as the watchOS menu's: stopping what goes on, with where it leads (a route not started yet is
 * only dropped); else the phone's route, with what is left of it.
 */
@Composable
private fun firstMenuItem(entry: ScreenLists.MenuEntry, state: AppState, links: MenuLinks): MenuItem? {
    if (entry == ScreenLists.MenuEntry.GO_ON_WITH_WATCH || entry == ScreenLists.MenuEntry.STOP_PHONE) {
        // The phone looks for its route again: no line to go on along.
        if (entry == ScreenLists.MenuEntry.GO_ON_WITH_WATCH && state.phoneRoute.route == null) return null
        return phoneMenuItem(entry, state, links.toMap)
    }
    val navigator = state.navigator
    val isRunning = navigator.workout.isRunning
    val destination = navigator.destination?.name?.ifEmpty { null }
    return when {
        navigator.phase != Navigator.Phase.IDLE || isRunning -> {
            // One word for all that runs; the question after it says what stops.
            val title = if (isRunning) R.string.navigation_stop_button else R.string.watch_cancel_route
            MenuItem(R.drawable.ic_close, title, destination, isStop = true) {
                if (isRunning) state.stopOuting() else navigator.cancel()
                if (state.stopQuestion == null) links.toMap()
            }
        }

        state.phoneRoute.route != null -> {
            val left = state.phoneRoute.details?.metersLeft?.let(PlaceTexts::distance)
            MenuItem(R.drawable.ic_phone, R.string.watch_route_from_phone, left) {
                state.showPhoneRoute()
                links.toMap()
            }
        }

        else -> null
    }
}

// The maps on the watch and the catalog.
private fun NavGraphBuilder.mapsScreens(state: AppState, navController: NavHostController) {
    composable(Screen.MAPS) {
        MapsScreen(
            state,
            onDownload = { navController.navigate(Screen.download(null)) },
            onPhone = { navController.navigate(Screen.PHONE_MAPS) },
        )
    }
    composable(Screen.PHONE_MAPS) { PhoneMapsScreen(state) }
    composable(Screen.DOWNLOAD, arguments = listOf(navArgument(Screen.ID) { type = NavType.StringType })) { entry ->
        val id = entry.arguments?.getString(Screen.ID)?.takeIf { it != Screen.ROOT }
        DownloadScreen(state, id) { navController.navigate(Screen.download(it)) }
    }
}

// The search and what it finds: a found place is shown on the map.
private fun NavGraphBuilder.searchScreens(state: AppState, history: SearchHistory, navController: NavHostController) {
    composable(Screen.SEARCH) {
        SearchScreen(state, history) { query, isCategory ->
            navController.navigate(Screen.searchResults(query, isCategory))
        }
    }
    val arguments =
        listOf(
            navArgument(Screen.QUERY) { type = NavType.StringType },
            navArgument(Screen.CATEGORY) { type = NavType.BoolType },
        )
    composable(Screen.SEARCH_RESULTS, arguments = arguments) { entry ->
        val query = entry.arguments?.getString(Screen.QUERY).orEmpty()
        val isCategory = entry.arguments?.getBoolean(Screen.CATEGORY) ?: false
        SearchResultsScreen(state, query, isCategory) { found ->
            state.show(found)
            navController.popBackStack(Screen.MAP, inclusive = false)
        }
    }
}

// The trails around and a round trip.
private fun NavGraphBuilder.trailScreens(state: AppState, navController: NavHostController) {
    val toMap: () -> Unit = { navController.popBackStack(Screen.MAP, inclusive = false) }
    composable(Screen.TRAILS) {
        TrailsScreen(state) { trail ->
            state.open(trail)
            toMap()
        }
    }
    composable(Screen.TRAIL) { state.openTrail?.let { TrailScreen(state, it, toMap) } }
    composable(Screen.LOOP) {
        LoopScreen(
            state,
            LoopLinks(
                map = toMap,
                wish = { navController.navigate(Screen.wish(it)) },
                start = { navController.navigate(Screen.end(RouteEnd.LOOP_START)) },
                planned = { navController.navigate(Screen.ROUTE) },
            ),
        )
    }
    composable(Screen.WISH, arguments = listOf(navArgument(Screen.ID) { type = NavType.IntType })) { entry ->
        val wish = LoopWish.entries[entry.arguments?.getInt(Screen.ID) ?: 0]
        LoopWishScreen(state, wish, back = { navController.popBackStack(Screen.LOOP, inclusive = false) }, toMap)
    }
}

// The planned route's overview, the roads to avoid and the maps a route needs.
private fun NavGraphBuilder.routeScreens(
    state: AppState,
    navController: NavHostController,
    outingPage: GraphicsLayer,
) {
    val toMap: () -> Unit = { navController.popBackStack(Screen.MAP, inclusive = false) }
    composable(Screen.ROUTE) {
        RouteOverviewScreen(
            state,
            onMap = {
                state.navigator.showWhole()
                toMap()
            },
            onEnd = { navController.navigate(Screen.end(it)) },
            // Not from the list of the found round trips, opened as one of them is dropped.
            onClose = { if (navController.currentDestination?.route == Screen.ROUTE) toMap() },
        )
    }
    composable(Screen.END, arguments = listOf(navArgument(Screen.ID) { type = NavType.IntType })) { entry ->
        val end = RouteEnd.entries[entry.arguments?.getInt(Screen.ID) ?: 0]
        val from = if (end.isOfLoop) Screen.LOOP else Screen.ROUTE
        val links =
            RouteEndLinks(
                back = { navController.popBackStack(from, inclusive = false) },
                map = toMap,
                search = { navController.navigate(Screen.SEARCH) },
                marks = { navController.navigate(Screen.BOOKMARKS) },
            )
        RouteEndScreen(state, end, links)
    }
    composable(Screen.NAVIGATION) {
        // Its last picture, for the frames between the outing's end and the summary.
        val kept =
            Modifier.drawWithContent {
                if (state.navigator.workout.isRunning) outingPage.record { this@drawWithContent.drawContent() }
                drawLayer(outingPage)
            }
        Box(kept.fillMaxSize()) {
            NavigationScreen(
                state,
                onAhead = { navController.navigate(Screen.AHEAD) },
                onField = { navController.navigate(Screen.field(it.ordinal)) },
                menu = outingMenu(state, navController),
            ) { navController.popBackStack(Screen.MAP, inclusive = false) }
        }
    }
    composable(Screen.START_WORKOUT) {
        StartWorkoutScreen { kind ->
            state.navigator.startWorkout(kind, isChosen = true)
            navController.popBackStack(Screen.MAP, inclusive = false)
        }
    }
    composable(Screen.FIELD, arguments = listOf(navArgument(Screen.ID) { type = NavType.IntType })) { entry ->
        val metric = Metric.entries[entry.arguments?.getInt(Screen.ID) ?: 0]
        MetricChoicesScreen(state, metric) { navController.popBackStack() }
    }
    composable(Screen.AHEAD) {
        AheadScreen(state, onShow = toMap, onClose = toMap)
    }
    composable(Screen.ROUTE_OPTIONS) { RouteOptionsScreen(state.navigator) }
    composable(Screen.MISSING_MAPS) {
        MissingMapsScreen(state) { navController.popBackStack(Screen.MAP, inclusive = false) }
    }
}

// The lists, a list, a bookmark and a track.
private fun NavGraphBuilder.bookmarkScreens(state: AppState, navController: NavHostController) {
    val toMap: () -> Unit = { navController.popBackStack(Screen.MAP, inclusive = false) }
    val links =
        BookmarkLinks(
            collection = { navController.navigate(Screen.collection(it)) },
            bookmark = { id, index -> navController.navigate(Screen.bookmark(id, index)) },
            track = { id, index -> navController.navigate(Screen.track(id, index)) },
            phone = { navController.navigate(Screen.PHONE_BOOKMARKS) },
            map = toMap,
        )
    val list = listOf(navArgument(Screen.ID) { type = NavType.LongType })
    val item = list + navArgument(Screen.INDEX) { type = NavType.IntType }
    composable(Screen.BOOKMARKS) { BookmarksScreen(state, links) }
    composable(Screen.COLLECTION, arguments = list) { entry ->
        CollectionScreen(state, entry.arguments?.getLong(Screen.ID) ?: 0, links)
    }
    composable(Screen.BOOKMARK, arguments = item) { entry ->
        val arguments = entry.arguments
        BookmarkScreen(state, arguments?.getLong(Screen.ID) ?: 0, arguments?.getInt(Screen.INDEX) ?: 0, toMap) {
            navController.popBackStack()
        }
    }
    composable(Screen.TRACK, arguments = item) { entry ->
        val arguments = entry.arguments
        TrackScreen(state, arguments?.getLong(Screen.ID) ?: 0, arguments?.getInt(Screen.INDEX) ?: 0, toMap) {
            navController.popBackStack()
        }
    }
    composable(Screen.PHONE_BOOKMARKS) { PhoneBookmarksScreen(state) }
}

// The last workouts and one of them, also as it ends.
private fun NavGraphBuilder.workoutScreens(state: AppState, navController: NavHostController) {
    composable(Screen.WORKOUTS) {
        WorkoutsScreen(state) { navController.navigate(Screen.summary(it.id)) }
    }
    composable(Screen.SUMMARY, arguments = listOf(navArgument(Screen.ID) { type = NavType.LongType })) { entry ->
        val history = state.navigator.workout.history
        val summary = history.find(entry.arguments?.getLong(Screen.ID) ?: 0) ?: return@composable
        // Seen: it is not told again; a short one kept goes to the health data now.
        DisposableEffect(summary.id) {
            onDispose {
                state.navigator.arrival = null
                state.isRecoverySaved = false
                state.navigator.summaryLeft(summary.id, isDeleted = false)
            }
        }
        WorkoutSummaryScreen(
            state,
            summary,
            SummaryActions(
                onMap = {
                    state.trails.show(summary)
                    navController.popBackStack(Screen.MAP, inclusive = false)
                },
                onDelete = {
                    state.navigator.summaryLeft(summary.id, isDeleted = true)
                    if (state.trails.way?.id == summary.id) state.trails.show(null)
                    navController.popBackStack()
                    history.delete(summary)
                },
                onDone = { navController.popBackStack() },
            ),
        )
    }
}

// A build's failure in an alert, as watchOS; the maps a route needs on their screen, opened once.
@Composable
private fun RouteAlerts(state: AppState, navController: NavHostController) {
    val navigator = state.navigator
    MessageDialog(navigator.errorMessage) { navigator.errorMessage = null }
    val blocking = navigator.missingMaps?.takeIf { it.blocksRoute }
    LaunchedEffect(blocking?.ids) {
        if (blocking == null) return@LaunchedEffect
        navController.navigate(Screen.MISSING_MAPS)
        navController.currentBackStackEntryFlow.first { it.destination.route != Screen.MISSING_MAPS }
        navigator.dismissMissingMaps()
    }
}

// The app's note before the system asks for an access; false when none is due.
@Composable
private fun AccessNotes(state: AppState): Boolean {
    when {
        // The workout a killed app left is asked about first.
        state.navigator.recovery.asked != null -> return false

        state.isAskingLocation -> {
            // Refused for good, or the location is switched off: Continue opens the settings, the app's or the watch's.
            val (title, text) =
                when (state.locationLack) {
                    LocationLack.REFUSED -> R.string.watch_location_off_title to R.string.watch_location_off_text

                    LocationLack.SWITCHED_OFF ->
                        R.string.watch_location_switched_off_title to R.string.watch_location_switched_off_text

                    else -> LOCATION_TITLE to LOCATION_TEXT
                }
            AccessNoteScreen(
                title = stringResource(title),
                text = stringResource(text),
                onAnswer = state::answerLocation,
            )
        }

        state.isAskingSensors -> {
            AccessNoteScreen(
                title = stringResource(R.string.watch_health_access_title),
                text = stringResource(R.string.watch_sensors_access_text),
                icon = R.drawable.ic_heart_filled,
                onAnswer = state::answerSensors,
            )
        }

        else -> return false
    }
    return true
}

// The question of Stop while the phone navigates, and the phone's answers.
@Composable
private fun PhoneDialogs(state: AppState) {
    val holdsPhoneRoute = state.holdsPhoneRoute
    LaunchedEffect(holdsPhoneRoute) { if (!holdsPhoneRoute) state.phoneRouteLetIn() }
    PhoneStopDialog(state)
    PhoneRouteOfferDialog(state)
    MessageDialog(state.phoneMessage) { state.phoneMessage = null }
}

@Composable
private fun MessageDialog(message: Int?, onDismiss: () -> Unit) {
    AnswerDialog(
        message,
        question = { QuestionText(stringResource(it)) },
        onDismiss = onDismiss,
        answer = { MainAnswer(R.string.ok, onDismiss) },
    )
}

private fun NavGraphBuilder.settingsScreens(state: AppState, navController: NavHostController) {
    composable(Screen.SETTINGS) {
        SettingsScreen(
            state,
            SettingsLinks { choice ->
                navController.navigate(
                    when (choice) {
                        SettingChoice.ROUTE_OPTIONS -> Screen.ROUTE_OPTIONS
                        SettingChoice.GPS_MODE -> Screen.GPS_MODE
                        SettingChoice.MAX_HEART_RATE -> Screen.MAX_HEART_RATE
                        SettingChoice.NAMES -> Screen.NAMES
                        SettingChoice.APPEARANCE -> Screen.APPEARANCE
                        SettingChoice.UNITS -> Screen.UNITS
                        SettingChoice.BACK_LEADS -> Screen.BACK_LEADS
                        SettingChoice.PANEL -> Screen.PANEL
                    },
                )
            },
        )
    }
    composable(Screen.GPS_MODE) { GpsModeScreen(state) { navController.popBackStack() } }
    composable(Screen.NAMES) { NamePlacementScreen(state) { navController.popBackStack() } }
    composable(Screen.MAX_HEART_RATE) { MaxHeartRateScreen(state) { navController.popBackStack() } }
    composable(Screen.APPEARANCE) { AppearanceScreen(state) { navController.popBackStack() } }
    composable(Screen.BACK_LEADS) { BackLeadsScreen(state) { navController.popBackStack() } }
    composable(Screen.PANEL) { PanelFormScreen(state) { navController.popBackStack() } }
    composable(Screen.UNITS) { UnitsScreen(state) { navController.popBackStack() } }
}

@Composable
private fun AppearanceScreen(state: AppState, onDone: () -> Unit) {
    ChoiceScreen(
        title = stringResource(R.string.pref_appearance_title),
        options = Appearance.entries.map { it.title() to it },
        selected = state.settings.appearance,
    ) { appearance ->
        state.change(state.settings.copy(appearance = appearance))
        onDone()
    }
}

@Composable
private fun UnitsScreen(state: AppState, onDone: () -> Unit) {
    ChoiceScreen(
        title = stringResource(R.string.measurement_units),
        options =
            listOf(
                stringResource(R.string.kilometres) to false,
                stringResource(R.string.miles) to true,
            ),
        selected = state.settings.imperialUnits,
    ) { imperial ->
        state.change(state.settings.copy(imperialUnits = imperial))
        onDone()
    }
}

// The large round watch (454 px at 320 dpi), drawn as Material 3 sizes it.
private const val REFERENCE_WIDTH_DP = 227f

// Until a screen that opens is drawn: its first frames are empty.
private suspend fun awaitNextScreen() = repeat(NEXT_SCREEN_FRAMES) { withFrameNanos {} }

private const val NEXT_SCREEN_FRAMES = 3

private object Screen {
    const val MAP = "map"
    const val PLACE = "place"
    const val MAPS = "maps"
    const val ROUTE = "route"
    const val NAVIGATION = "navigation"
    const val AHEAD = "ahead"
    const val START_WORKOUT = "start_workout"
    const val WORKOUTS = "workouts"
    const val BOOKMARKS = "bookmarks"
    const val PHONE_BOOKMARKS = "phone_bookmarks"
    const val PHONE_MAPS = "phone_maps"
    const val TRAILS = "trails"
    const val TRAIL = "trail"
    const val LOOP = "loop"
    const val ROUTE_OPTIONS = "route_options"
    const val MISSING_MAPS = "missing_maps"
    const val SEARCH = "search"
    const val QUERY = "query"
    const val CATEGORY = "category"
    const val SEARCH_RESULTS = "search/{$QUERY}/{$CATEGORY}"
    const val ID = "id"
    const val INDEX = "index"
    const val COLLECTION = "collection/{$ID}"
    const val BOOKMARK = "bookmark/{$ID}/{$INDEX}"
    const val TRACK = "track/{$ID}/{$INDEX}"
    const val ROOT = "-"
    const val DOWNLOAD = "download/{$ID}"
    const val FIELD = "field/{$ID}"
    const val END = "end/{$ID}"
    const val WISH = "wish/{$ID}"
    const val SUMMARY = "summary/{$ID}"
    const val MENU = "menu"
    const val LAYERS = "layers"
    const val SETTINGS = "settings"
    const val APPEARANCE = "appearance"
    const val GPS_MODE = "gps_mode"
    const val MAX_HEART_RATE = "max_heart_rate"
    const val NAMES = "names"
    const val UNITS = "units"
    const val BACK_LEADS = "backLeads"
    const val PANEL = "panel"

    /** What is found for a query; a category's is its name with a space. */
    fun searchResults(query: String, isCategory: Boolean) = "search/${Uri.encode(query)}/$isCategory"

    fun summary(id: Long) = "summary/$id"

    fun collection(id: Long) = "collection/$id"

    fun bookmark(id: Long, index: Int) = "bookmark/$id/$index"

    fun track(id: Long, index: Int) = "track/$id/$index"

    /** What may be wished of a round trip. */
    fun wish(wish: LoopWish) = "wish/${wish.ordinal}"

    /** What an end of the planned route, or the start of a round trip, may be. */
    fun end(end: RouteEnd) = "end/${end.ordinal}"

    /** What a field of the workout, a Metric's ordinal, shows instead. */
    fun field(metric: Int) = "field/$metric"

    /** The download screen of a group of the catalog, of the root for null. */
    fun download(id: String?) = "download/" + Uri.encode(id ?: ROOT)
}

private val LOCATION_TITLE = R.string.watch_location_access_title
private val LOCATION_TEXT = R.string.watch_location_access_text
