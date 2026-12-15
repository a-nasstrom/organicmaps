package app.organicmaps.wear.ui

import android.net.Uri
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.res.stringResource
import androidx.navigation.NavType
import androidx.navigation.navArgument
import androidx.wear.compose.material3.AppScaffold
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.navigation.SwipeDismissableNavHost
import androidx.wear.compose.navigation.composable
import androidx.wear.compose.navigation.rememberSwipeDismissableNavController
import app.organicmaps.wear.R
import app.organicmaps.wear.map.Appearance

/** The app's screens: the map first, the place, its menu, the layers, the settings and the maps, as on watchOS. */
@Composable
internal fun WearApp(state: AppState) {
    MaterialTheme {
        AppScaffold {
            if (state.isAskingLocation) {
                AccessNoteScreen(
                    title = stringResource(R.string.watch_location_access_title),
                    text = stringResource(R.string.watch_location_access_text),
                    onAnswer = state::answerLocation,
                )
                return@AppScaffold
            }
            val navController = rememberSwipeDismissableNavController()
            SwipeDismissableNavHost(navController = navController, startDestination = Screen.MAP) {
                composable(Screen.MAP) {
                    MapScreen(
                        state,
                        onMenu = { navController.navigate(Screen.MENU) },
                        onPlace = { navController.navigate(Screen.PLACE) },
                        onMaps = { navController.navigate(Screen.MAPS) },
                    )
                }
                composable(Screen.MAPS) { MapsScreen(state) { navController.navigate(Screen.download(null)) } }
                composable(
                    Screen.DOWNLOAD,
                    arguments = listOf(navArgument(Screen.ID) { type = NavType.StringType }),
                ) { entry ->
                    val id = entry.arguments?.getString(Screen.ID)?.takeIf { it != Screen.ROOT }
                    DownloadScreen(state, id) { navController.navigate(Screen.download(it)) }
                }
                composable(Screen.PLACE) { state.selection?.let { PlaceScreen(state, it) } }
                composable(Screen.MENU) {
                    MenuScreen(
                        onLayers = { navController.navigate(Screen.LAYERS) },
                        onSettings = { navController.navigate(Screen.SETTINGS) },
                    )
                }
                composable(Screen.LAYERS) { LayersScreen(state) { navController.navigate(Screen.MAPS) } }
                composable(Screen.SETTINGS) {
                    SettingsScreen(
                        state,
                        onMaps = { navController.navigate(Screen.MAPS) },
                        onAppearance = { navController.navigate(Screen.APPEARANCE) },
                        onUnits = { navController.navigate(Screen.UNITS) },
                    )
                }
                composable(Screen.APPEARANCE) { AppearanceScreen(state) { navController.popBackStack() } }
                composable(Screen.UNITS) { UnitsScreen(state) { navController.popBackStack() } }
            }
            // A long tap on a region zoomed out opens the maps of its country.
            val country = state.openDownload
            LaunchedEffect(country) {
                if (country != null) {
                    state.openDownload = null
                    navController.navigate(Screen.download(country))
                }
            }
        }
    }
}

@Composable
private fun AppearanceScreen(state: AppState, onDone: () -> Unit) {
    ChoiceScreen(
        title = stringResource(R.string.pref_appearance_title),
        options =
            listOf(
                stringResource(R.string.auto) to Appearance.AUTO,
                stringResource(R.string.pref_appearance_light) to Appearance.LIGHT,
                stringResource(R.string.pref_appearance_dark) to Appearance.DARK,
            ),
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

private object Screen {
    const val MAP = "map"
    const val PLACE = "place"
    const val MAPS = "maps"
    const val ID = "id"
    const val ROOT = "-"
    const val DOWNLOAD = "download/{$ID}"
    const val MENU = "menu"
    const val LAYERS = "layers"
    const val SETTINGS = "settings"
    const val APPEARANCE = "appearance"
    const val UNITS = "units"

    /** The download screen of a group of the catalog, of the root for null. */
    fun download(id: String?) = "download/" + Uri.encode(id ?: ROOT)
}
