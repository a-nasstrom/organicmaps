package app.organicmaps.wear.route

import android.annotation.SuppressLint
import android.content.Context
import android.location.Location
import android.location.altitude.AltitudeConverter
import android.os.Build
import android.util.Log
import java.util.concurrent.Executor
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors

/**
 * The height above the sea of a position, as watchOS gives it: the providers may leave it out (review 8 follow-up), and
 * Location.altitude is above the WGS84 ellipsoid, some 47 m higher in central Europe. From API 34 the platform's
 * converter fills it, off the main thread as its documentation asks (it may read the geoid's data from the disk); the
 * positions come back on the main thread in their order, with the ellipsoid's height when it cannot.
 */
internal class SeaLevel(
    private val convert: (Location) -> Unit,
    private val background: Executor,
    private val main: Executor,
    private val sdk: Int = Build.VERSION.SDK_INT,
) {
    @SuppressLint("NewApi") // Checked by `sdk`, the platform's: a parameter for the tests.
    fun fill(location: Location, then: (Location) -> Unit) {
        if (sdk < Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            then(location)
            return
        }
        // A copy: the app reads its own position on the main thread meanwhile.
        val copy = Location(location)
        background.execute {
            // Without a height above the ellipsoid there is nothing to convert (run report W8: a trace for each such
            // position, from the test provider or a network fix).
            if (copy.hasAltitude() && !copy.hasMslAltitude()) {
                runCatching { convert(copy) }.onFailure { Log.w(TAG, "No height above the sea: ${it.message}") }
            }
            main.execute { then(copy) }
        }
    }

    /** Its thread ends with its navigator (review 8, follow-up 2). */
    fun close() {
        (background as? ExecutorService)?.shutdown()
    }

    companion object {
        private const val TAG = "SeaLevel"

        @SuppressLint("NewApi") // The converter is made and called from API 34 only (fill).
        fun of(context: Context, background: Executor = Executors.newSingleThreadExecutor()): SeaLevel {
            val converter by lazy { AltitudeConverter() }
            return SeaLevel({ converter.addMslAltitudeToLocation(context, it) }, background, context.mainExecutor)
        }
    }
}
