package app.organicmaps.sdk.wear.gms

import com.google.android.gms.wearable.DataEventBuffer
import com.google.android.gms.wearable.WearableListenerService

/** Started by the Data Layer when the watch sends a workout, also with the app closed. */
class WatchWorkoutService : WearableListenerService() {
    // On the service's own thread.
    override fun onDataChanged(events: DataEventBuffer) = WatchWorkouts.saveAll(this)
}
