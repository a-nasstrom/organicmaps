package app.organicmaps.wear

import android.app.Application
import android.app.Notification
import android.app.NotificationManager
import android.content.Intent
import android.net.Uri
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.route.NavigationTask
import app.organicmaps.wear.route.RouteType
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** The phone's navigation as a task of the system: when it is there, and what ends it. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class PhoneTaskTest {
    private val app = ApplicationProvider.getApplicationContext<Application>()
    private val manager = app.getSystemService(NotificationManager::class.java)
    private val now = System.currentTimeMillis()
    private val shown: Notification?
        get() = manager.activeNotifications.find { it.id == PhoneTask.NOTIFICATION_ID }?.notification

    private fun isDue(isPhoneGuiding: Boolean = true, hasOwnOuting: Boolean = false, silentMillis: Long = 0) =
        PhoneTask.isDue(isPhoneGuiding, hasOwnOuting, seenAtMillis = now - silentMillis, nowMillis = now)

    private fun show(seenAt: Long = now) = PhoneTask.show(app, SENT, RouteType.PEDESTRIAN, seenAt)

    private fun hear(
        mode: WearNavigationMode? = WearNavigationMode.NAVIGATION,
        id: Long = SENT,
        silentMillis: Long = 0,
    ) = PhoneTask.heard(app, mode, id, now - silentMillis)

    @Test
    fun itIsThereOnlyWhileThePhoneGuidesAlone() {
        assertTrue(isDue())
        // Hidden on the watch, or the phone does not navigate.
        assertFalse(isDue(isPhoneGuiding = false))
        assertFalse(isDue(hasOwnOuting = true))
        // A phone out of reach for a while keeps it, one silent for an hour does not.
        assertTrue(isDue(silentMillis = WearNavigationData.PHONE_LOST_MS * 2))
        assertFalse(isDue(silentMillis = WearNavigationData.SEND_CURRENT_MS))
    }

    @Test
    fun itLastsAnHourFromThePhonesLastWord() {
        val hour = WearNavigationData.SEND_CURRENT_MS
        assertEquals(hour, PhoneTask.lastsMillis(now, now))
        assertEquals(hour - 600_000, PhoneTask.lastsMillis(now - 600_000, now))
        // The phone's clock is ahead of the watch's.
        assertEquals(hour, PhoneTask.lastsMillis(now + 600_000, now))
    }

    @Test
    fun itIsOngoingBesidesTheWatchsOwnAndTellsNoTurn() {
        assertNotEquals(NavigationTask.NOTIFICATION_ID, PhoneTask.NOTIFICATION_ID)
        show()
        val notification = shown!!
        assertTrue(notification.flags and Notification.FLAG_ONGOING_EVENT != 0)
        assertEquals(
            app.getString(R.string.watch_route_from_phone),
            notification.extras.getCharSequence(Notification.EXTRA_TITLE).toString(),
        )
        assertTrue(notification.timeoutAfter in 1..WearNavigationData.SEND_CURRENT_MS)
        PhoneTask.cancel(app)
        assertNull(shown)
    }

    @Test
    fun thePhonesWordMakesItLast() {
        show(seenAt = now - 50 * 60_000)
        val old = shown!!.timeoutAfter
        // Shown again without a word of the phone, it is left as it is.
        show()
        assertEquals(old, shown!!.timeoutAfter)
        hear()
        assertTrue(shown!!.timeoutAfter > old)
        assertTrue(shown!!.flags and Notification.FLAG_ONGOING_EVENT != 0)
        // Still known as of the same send.
        hear()
        assertNotNull(shown)
    }

    @Test
    fun itGoesWithThePhonesNavigation() {
        show()
        // Unreadable, as from another version: nothing is known.
        hear(mode = null)
        assertNotNull(shown)
        hear(mode = WearNavigationMode.NORMAL)
        assertNull(shown)
        show()
        // Another route is sent: it arrives as the app is opened.
        hear(id = SENT + 1)
        assertNull(shown)
        show()
        hear(silentMillis = WearNavigationData.SEND_CURRENT_MS)
        assertNull(shown)
    }

    @Test
    fun thePhonesWordAloneShowsNothing() {
        hear()
        assertNull(shown)
    }

    /** The system starts the service for the phone's navigation state alone. */
    @Test
    fun theServiceIsToldOfTheStateOnly() {
        fun services(path: String) = app.packageManager
            .queryIntentServices(
                Intent("com.google.android.gms.wearable.DATA_CHANGED", Uri.parse("wear://phone$path"))
                    .setPackage(app.packageName),
                0,
            ).map { it.serviceInfo.name }
        assertEquals(listOf(PhoneStateService::class.java.name), services(WearNavigationData.PATH_NAVIGATION_STATE))
        assertTrue(services("/organicmaps/bookmarks/item/1").isEmpty())
    }

    private companion object {
        const val SENT = 1_798_800_000_000L
    }
}
