package app.organicmaps.wear.route

import android.Manifest
import android.app.Application
import android.content.pm.ServiceInfo
import android.os.Build
import androidx.test.core.app.ApplicationProvider
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mock
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class NavigationServiceTest {
    private val location = ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION
    private val health = ServiceInfo.FOREGROUND_SERVICE_TYPE_HEALTH
    private val api34 = Build.VERSION_CODES.UPSIDE_DOWN_CAKE

    @Test
    fun locationTypeOnlyWithItsAccess() {
        assertEquals(location, NavigationService.types(hasLocation = true, measures = false, sdk = api34))
        assertEquals(0, NavigationService.types(hasLocation = false, measures = false, sdk = api34))
    }

    @Test
    fun healthTypeOnlyWhenMeasuredFromApi34() {
        assertEquals(location or health, NavigationService.types(hasLocation = true, measures = true, sdk = api34))
        assertEquals(health, NavigationService.types(hasLocation = false, measures = true, sdk = api34))
        assertEquals(location, NavigationService.types(hasLocation = true, measures = true, sdk = api34 - 1))
    }

    @Test
    fun eitherLocationGrantCounts() {
        val app = ApplicationProvider.getApplicationContext<Application>()
        assertFalse(NavigationService.hasLocationAccess(app))
        shadowOf(app).grantPermissions(Manifest.permission.ACCESS_COARSE_LOCATION)
        assertTrue(NavigationService.hasLocationAccess(app))
        shadowOf(app).denyPermissions(Manifest.permission.ACCESS_COARSE_LOCATION)
        shadowOf(app).grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        assertTrue(NavigationService.hasLocationAccess(app))
    }

    /** No foreground service without the location access: its type would make the system throw from API 34. */
    @Test
    fun taskDoesNotStartTheServiceWithoutLocationAccess() {
        val app = ApplicationProvider.getApplicationContext<Application>()
        NavigationTask(app, mock(Navigator::class.java)).start()
        assertNull(shadowOf(app).nextStartedService)
        shadowOf(app).grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        NavigationTask(app, mock(Navigator::class.java)).start()
        assertEquals(NavigationService::class.java.name, shadowOf(app).nextStartedService.component?.className)
    }
}
