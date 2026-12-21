package app.organicmaps.wear.route

import android.location.Location
import android.os.Build
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/**
 * Review 8 P2: Location.altitude is above the WGS84 ellipsoid, some 47 m above the sea in central Europe; watchOS gives
 * the height above the sea. The barometer's offset takes the GPS's height without terrain: the sea's when the platform
 * tells it (API 34), else the ellipsoid's as before.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class WorkoutHeightTest {
    private fun location(withMsl: Boolean) = Location("gps").apply {
        altitude = 547.0
        verticalAccuracyMeters = 6f
        if (withMsl) {
            mslAltitudeMeters = 500.0
            mslAltitudeAccuracyMeters = 4f
        }
    }

    @Test
    fun heightAboveTheSeaWhenTold() {
        assertEquals(500.0 to 4.0, Workout.gpsHeight(location(withMsl = true), Build.VERSION_CODES.UPSIDE_DOWN_CAKE))
        assertEquals(547.0 to 6.0, Workout.gpsHeight(location(withMsl = false), Build.VERSION_CODES.UPSIDE_DOWN_CAKE))
        assertEquals(547.0 to 6.0, Workout.gpsHeight(location(withMsl = true), Build.VERSION_CODES.TIRAMISU))
    }

    @Test
    fun noHeightNotKnown() {
        val (height, accuracy) = Workout.gpsHeight(Location("gps"), Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
        assertTrue(height.isNaN() && accuracy.isNaN())
    }
}
