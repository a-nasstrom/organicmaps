package app.organicmaps.wear.map

import android.content.Context
import android.hardware.GeomagneticField
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.location.Location

/**
 * The watch's compass for the map: where it looks, degrees clockwise from the true north, as the watchOS app takes
 * trueHeading. Each reading goes to [onHeading] while it runs, raw: the core smooths them (wearable::PositionHeading).
 * The rotation vector fuses the magnetometer with the gyroscope and the accelerometer, some 16 readings a second; the
 * readings the system calls unreliable (an uncalibrated magnetometer) are not passed, as watchOS gives no valid
 * heading then (a negative headingAccuracy).
 */
internal class Compass(
    context: Context,
    private val location: () -> Location?,
    private val onHeading: (Double) -> Unit,
) {
    private val sensors = context.getSystemService(SensorManager::class.java)
    private val rotationSensor: Sensor? = sensors?.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR)
    private val rotationMatrix = FloatArray(MATRIX_SIZE)
    private val orientation = FloatArray(ORIENTATION_SIZE)

    var isRunning = false
        private set

    val isAvailable: Boolean get() = rotationSensor != null

    private val listener =
        object : SensorEventListener {
            override fun onSensorChanged(event: SensorEvent) = didUpdate(event)

            override fun onAccuracyChanged(sensor: Sensor, accuracy: Int) = Unit
        }

    /** Runs or stops by what is wanted; true when it stopped now. */
    fun run(wanted: Boolean): Boolean {
        if (wanted && !isRunning) {
            sensors?.registerListener(listener, rotationSensor, SensorManager.SENSOR_DELAY_UI)
            isRunning = true
        } else if (!wanted && isRunning) {
            sensors?.unregisterListener(listener)
            isRunning = false
            return true
        }
        return false
    }

    private fun didUpdate(event: SensorEvent) {
        if (!isRunning || event.accuracy == SensorManager.SENSOR_STATUS_UNRELIABLE) return
        SensorManager.getRotationMatrixFromVector(rotationMatrix, event.values)
        SensorManager.getOrientation(rotationMatrix, orientation)
        var degrees = Math.toDegrees(orientation[0].toDouble())
        // True north, as the watchOS app takes trueHeading.
        location()?.let {
            val field = GeomagneticField(it.latitude.toFloat(), it.longitude.toFloat(), it.altitude.toFloat(), it.time)
            degrees += field.declination
        }
        onHeading(degrees.mod(FULL_TURN))
    }

    private companion object {
        const val MATRIX_SIZE = 9
        const val ORIENTATION_SIZE = 3
        const val FULL_TURN = 360.0
    }
}
