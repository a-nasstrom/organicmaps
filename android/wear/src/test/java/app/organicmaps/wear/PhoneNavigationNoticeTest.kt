package app.organicmaps.wear

import android.app.NotificationManager
import android.content.Context
import androidx.test.core.app.ApplicationProvider
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class PhoneNavigationNoticeTest {
    private val context: Context = ApplicationProvider.getApplicationContext()
    private val manager = shadowOf(context.getSystemService(NotificationManager::class.java))

    @After
    fun tearDown() {
        PhoneNavigationNotice.isAppInFront = false
    }

    @Test
    fun thePhoneStartingIsToldOnceAndGoesWithIt() {
        PhoneNavigationNotice.update(context, isNavigating = true)
        assertEquals(1, manager.size())
        val notification = manager.allNotifications.single()
        assertEquals(context.getString(R.string.show), notification.actions.single().title)
        assertTrue(notification.contentIntent != null)

        // The phone's route changed while it navigates: nothing new.
        PhoneNavigationNotice.cancel(context)
        PhoneNavigationNotice.update(context, isNavigating = true)
        assertEquals(0, manager.size())

        // Ended on the phone: the notification goes; a new navigation is told again.
        PhoneNavigationNotice.update(context, isNavigating = false)
        assertEquals(0, manager.size())
        PhoneNavigationNotice.update(context, isNavigating = true)
        assertEquals(1, manager.size())
        PhoneNavigationNotice.update(context, isNavigating = false)
        assertEquals(0, manager.size())
    }

    @Test
    fun theAppInFrontShowsTheRouteItself() {
        PhoneNavigationNotice.isAppInFront = true
        PhoneNavigationNotice.update(context, isNavigating = true)
        assertEquals(0, manager.size())
    }
}
