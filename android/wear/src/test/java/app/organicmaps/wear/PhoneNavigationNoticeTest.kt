package app.organicmaps.wear

import android.app.NotificationManager
import android.content.Context
import androidx.test.core.app.ApplicationProvider
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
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
        PhoneNavigationNotice.inFront = null
    }

    @Test
    fun thePhoneStartingIsToldOnceAndGoesWithIt() {
        PhoneNavigationNotice.update(context, key = NAVIGATION)
        assertEquals(1, manager.size())
        val notification = manager.allNotifications.single()
        assertEquals(context.getString(R.string.show), notification.actions.single().title)
        assertTrue(notification.contentIntent != null)

        // The phone's route changed while it navigates: nothing new.
        PhoneNavigationNotice.cancel(context)
        PhoneNavigationNotice.update(context, key = NAVIGATION)
        assertEquals(0, manager.size())

        // Out of reach for a while: not a new start.
        PhoneNavigationNotice.update(context, key = null)
        PhoneNavigationNotice.update(context, key = NAVIGATION)
        assertEquals(0, manager.size())

        // Ended on the phone: the notification goes; the next navigation is told.
        PhoneNavigationNotice.update(context, key = 0L)
        assertEquals(0, manager.size())
        PhoneNavigationNotice.update(context, key = NAVIGATION + 1)
        assertEquals(1, manager.size())
        PhoneNavigationNotice.update(context, key = 0L)
        assertEquals(0, manager.size())
    }

    @Test
    fun theAppInFrontShowsTheRouteItself() {
        PhoneNavigationNotice.inFront = { true }
        PhoneNavigationNotice.update(context, key = NAVIGATION)
        assertEquals(0, manager.size())
    }

    @Test
    fun theAppInFrontBusyWithSomethingElseLeavesItToTheNotification() {
        var asked = 0
        PhoneNavigationNotice.inFront = {
            ++asked
            false
        }
        PhoneNavigationNotice.update(context, key = NAVIGATION)
        assertEquals(1, asked)
        assertEquals(1, manager.size())
        // Told once, also to the app.
        PhoneNavigationNotice.update(context, key = NAVIGATION)
        assertEquals(1, asked)
    }

    @Test
    fun aHideHoldsUntilThatNavigationEnds() {
        PhoneNavigationNotice.update(context, key = NAVIGATION)
        PhoneNavigationNotice.hide(context, NAVIGATION)
        assertTrue(PhoneNavigationNotice.isHidden(context, NAVIGATION))
        // Out of reach for a while.
        PhoneNavigationNotice.update(context, key = null)
        assertTrue(PhoneNavigationNotice.isHidden(context, NAVIGATION))
        assertFalse(PhoneNavigationNotice.isHidden(context, NAVIGATION + 1))
        PhoneNavigationNotice.update(context, key = 0L)
        assertFalse(PhoneNavigationNotice.isHidden(context, NAVIGATION))
    }

    private companion object {
        const val NAVIGATION = 1_734_700_000_000L
    }
}
