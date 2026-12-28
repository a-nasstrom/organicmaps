package app.organicmaps.wear.map

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class MapSettingsTest {
    private val context = ApplicationProvider.getApplicationContext<Context>()

    @Test
    fun theOutdoorsStyleAndTheTerrainAreOnUntilTheUserChooses() {
        val fresh = MapSettings.load(context)
        assertTrue(fresh.outdoors)
        assertTrue(fresh.terrain)
        assertFalse(fresh.hikingTrails)
        assertFalse(fresh.cyclingTrails)
    }

    @Test
    fun whatTheUserChoseStays() {
        // Each turned off alone, and left off when another setting is changed later.
        for (chosen in listOf(MapSettings(outdoors = false), MapSettings(terrain = false))) {
            MapSettings.save(context, chosen)
            assertEquals(chosen.outdoors, MapSettings.load(context).outdoors)
            assertEquals(chosen.terrain, MapSettings.load(context).terrain)
            MapSettings.save(context, MapSettings.load(context).copy(largeFont = true))
            assertEquals(chosen.outdoors, MapSettings.load(context).outdoors)
            assertEquals(chosen.terrain, MapSettings.load(context).terrain)
        }
    }
}
