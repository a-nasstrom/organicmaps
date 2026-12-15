package app.organicmaps.wear.ui

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.map.MapSettings

/** What the screens show and change; the activity keeps it, the map model tells it about the position button. */
internal class AppState(
    val model: MapModel,
    val renderer: MapRenderer,
    initialSettings: MapSettings,
    val version: String,
    private val onSettingsChanged: (MapSettings) -> Unit,
    private val onLocationAnswer: (Boolean) -> Unit,
) {
    var settings by mutableStateOf(initialSettings)
        private set

    /** With the wrist down (Always On) the map and its buttons are not drawn, as on watchOS. */
    var isAmbient by mutableStateOf(false)

    /** The app's note before the system asks for the location. */
    var isAskingLocation by mutableStateOf(false)

    var north by mutableFloatStateOf(0f)
        private set
    var isFollowing by mutableStateOf(false)
        private set
    var isDarkMap by mutableStateOf(false)
        private set

    fun change(newSettings: MapSettings) {
        settings = newSettings
        onSettingsChanged(newSettings)
    }

    fun answerLocation(allow: Boolean) {
        isAskingLocation = false
        onLocationAnswer(allow)
    }

    /** The model's position button and map changed. */
    fun refresh() {
        north = model.northOnScreen.toFloat()
        isFollowing = model.isFollowing
        isDarkMap = model.isDarkMap
    }
}
