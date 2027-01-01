package app.organicmaps.wear

import app.organicmaps.wear.protocol.gms.WearNavigationDataMapCodec
import com.google.android.gms.wearable.DataEvent
import com.google.android.gms.wearable.DataEventBuffer
import com.google.android.gms.wearable.DataMapItem
import com.google.android.gms.wearable.WearableListenerService

/**
 * The phone's navigation state while [PhoneRoute] does not listen: told by the system also when the app does not run.
 * Only for [PhoneTask]: no core, no session, and a route sent meanwhile still arrives when the app is opened.
 */
class PhoneStateService : WearableListenerService() {
    override fun onDataChanged(events: DataEventBuffer) {
        events.filter { it.type == DataEvent.TYPE_CHANGED }.forEach {
            val map = DataMapItem.fromDataItem(it.dataItem).dataMap
            PhoneTask.heard(
                this,
                WearNavigationDataMapCodec.decode(map),
                WearNavigationDataMapCodec.decodeNavigationId(map),
                WearNavigationDataMapCodec.decodeSeenAt(map),
            )
        }
    }
}
