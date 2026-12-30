package app.organicmaps.wear.map

import android.os.PowerManager
import app.organicmaps.wear.core.WearMapNative

/** The user's choice of the positions' accuracy while navigating (wearable::GpsMode, in its order). */
internal enum class GpsMode { AUTO, MAXIMUM, SAVING }

/** What the positions are for, from the cheapest (wearable::LocationAccuracy, in its order). */
internal enum class LocationAccuracy { OFF, COARSE, BROWSE, PRECISE }

/** What the app does now (wearable::PowerState). */
internal data class PowerState(
    /** The app is in front with the screen bright. */
    val isVisible: Boolean = false,
    /** The wrist is down and the screen dimmed with the app still shown. */
    val isAlwaysOn: Boolean = false,
    /** The map is on the screen, not a list over it. */
    val isMapShown: Boolean = true,
    /** A dialog is over the whole of the screen, the map or a list. */
    val isMapCovered: Boolean = false,
    /** A navigation runs: it needs the positions with the screen off too. */
    val isActive: Boolean = false,
    val isStationary: Boolean = false,
    val gpsMode: GpsMode = GpsMode.AUTO,
)

/** The sensors and the frames for it (wearable::PowerPlan). */
internal data class PowerPlan(
    val location: LocationAccuracy = LocationAccuracy.OFF,
    val distanceFilterMeters: Double = 0.0,
    val compass: Boolean = false,
    val headingFilterDegrees: Double = 0.0,
    val drawsMap: Boolean = true,
    val minFrameIntervalSeconds: Double = 0.0,
    /** Each position's accuracy for the circle, by a request of its own without the filter. */
    val followsAccuracy: Boolean = false,
    /** The map is behind a dialog: its last frame stays, the glides and the compass wait, the last look is kept. */
    val mapRests: Boolean = false,
) {
    companion object {
        fun of(state: PowerState, power: PowerManager?): PowerPlan {
            val values =
                WearMapNative.nativePowerPlan(
                    isVisible = state.isVisible,
                    isAlwaysOn = state.isAlwaysOn,
                    isMapShown = state.isMapShown,
                    isMapCovered = state.isMapCovered,
                    isActive = state.isActive,
                    isStationary = state.isStationary,
                    isLowPower = power?.isPowerSaveMode == true,
                    thermal = thermal(power),
                    gpsMode = state.gpsMode.ordinal,
                )
            return PowerPlan(
                location = LocationAccuracy.entries[values[0].toInt()],
                distanceFilterMeters = values[1],
                compass = values[3] != 0.0,
                headingFilterDegrees = values[4],
                drawsMap = values[5] != 0.0,
                minFrameIntervalSeconds = values[6],
                followsAccuracy = values[7] != 0.0,
                mapRests = values[8] != 0.0,
            )
        }

        // wearable::Thermal.
        private fun thermal(power: PowerManager?): Int =
            when (power?.currentThermalStatus ?: PowerManager.THERMAL_STATUS_NONE) {
                PowerManager.THERMAL_STATUS_NONE, PowerManager.THERMAL_STATUS_LIGHT -> 0
                PowerManager.THERMAL_STATUS_MODERATE -> 1
                PowerManager.THERMAL_STATUS_SEVERE -> 2
                else -> 3
            }
    }
}
