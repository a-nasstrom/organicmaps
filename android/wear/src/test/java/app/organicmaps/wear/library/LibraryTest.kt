package app.organicmaps.wear.library

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class LibraryTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val prefs = ApplicationProvider.getApplicationContext<Context>().getSharedPreferences("lists", 0)

    private fun library() = Library(folder.root, prefs, "My places")

    private val hike =
        Collection(
            0,
            "Hike",
            listOf(Bookmark("Hut", 42.5, 1.5, 0xFF0000FF.toInt()), Bookmark("", -1.0, 2.0, 0)),
            listOf(
                Track(
                    "Up",
                    0xFFFF9800.toInt(),
                    listOf(floatArrayOf(42f, 1f, 42.01f, 1f), floatArrayOf(43f, 1f, 43f, 1.01f)),
                ),
            ),
        )

    @Test
    fun aListIsReadAsItWasWritten() {
        assertEquals(hike.copy(id = 7), Collection.read(7, hike.write()))
        assertNull(Collection.read(7, ByteArray(0)))
    }

    @Test
    fun aTrackIsMeasuredAlongItsPartsNotAcrossTheGap() {
        val meters = hike.tracks.single().meters
        // About 1.11 km up and 0.82 km across, not the 110 km between the parts.
        assertEquals(1112.0 + 814.0, meters, 15.0)
        assertEquals(0.0, hike.tracks.single().metersFrom(43.0, 1.01)!!, 1.0)
    }

    @Test
    fun aListSentAgainReplacesTheOneOfItsNameAndListsAreKept() {
        val library = library()
        library.add(hike)
        val id = library.named("Hike")!!.id
        library.add(hike.copy(bookmarks = emptyList()))
        assertEquals(id, library.named("Hike")!!.id)
        assertTrue(library.named("Hike")!!.bookmarks.isEmpty())
        library.setVisible(id, false)
        // Read again, as the app's next start.
        val again = library()
        assertEquals(hike.copy(id = id, bookmarks = emptyList()), again.find(id)!!.collection)
        assertFalse(again.find(id)!!.isVisible)
        again.remove(id)
        assertNull(library().find(id))
    }

    @Test
    fun myPlacesHoldTheHeartsAndRecordingsAndComeFirst() {
        val library = library()
        library.add(hike.copy(name = "A list"))
        library.save("Spring", 1.0, 2.0)
        library.save("Spring again", 1.0, 2.0)
        library.saveTrack(listOf(floatArrayOf(1f, 2f, 1.1f, 2f)), "Walk")
        val places = library.entries.first().collection
        assertEquals(Library.MY_PLACES_ID, places.id)
        assertEquals(listOf("Spring"), places.bookmarks.map { it.name })
        assertEquals(listOf("Walk"), places.tracks.map { it.name })
        assertNull(library.named("My places"))
        assertEquals("Мои метки", Library(folder.root, prefs, "Мои метки").myPlaces.name)
        // About a centimeter away it is the same place.
        assertTrue(library.isSaved(1.0 + 1e-7, 2.0))
        library.unsave(1.0, 2.0)
        assertFalse(library.isSaved(1.0, 2.0))
        // Only the shown lists' bookmarks are ahead.
        library.setVisible(library.named("A list")!!.id, false)
        assertTrue(library.shownBookmarks.isEmpty())
    }

    @Test
    fun aHiddenListIsShownByWhatCameNotByWhatWent() {
        val library = library()
        library.save("Spring", 1.0, 2.0)
        library.save("Peak", 3.0, 4.0)
        library.saveTrack(listOf(floatArrayOf(1f, 2f, 1.1f, 2f)), "Walk")
        val id = Library.MY_PLACES_ID
        val removals = listOf<() -> Unit>(
            { library.unsave(1.0, 2.0) },
            { library.removeBookmark(id, 0) },
            { library.removeTrack(id, 0) },
        )
        for (remove in removals) {
            library.setVisible(id, false)
            remove()
            assertFalse(library.find(id)!!.isVisible)
            assertFalse(library().find(id)!!.isVisible)
        }
        assertTrue(library.myPlaces.bookmarks.isEmpty() && library.myPlaces.tracks.isEmpty())
        library.save("Spring", 1.0, 2.0)
        assertTrue(library.find(id)!!.isVisible)
        library.unsave(1.0, 2.0)
        assertTrue(library().find(id)!!.isVisible)
    }

    @Test
    fun myPlacesDeletedWhileHiddenAreShownWhenMadeAgain() {
        val library = library()
        library.save("Spring", 1.0, 2.0)
        library.setVisible(Library.MY_PLACES_ID, false)
        library.remove(Library.MY_PLACES_ID)
        library.save("Peak", 3.0, 4.0)
        assertTrue(library.find(Library.MY_PLACES_ID)!!.isVisible)
        assertTrue(library().find(Library.MY_PLACES_ID)!!.isVisible)
    }

    @Test
    fun listsGoByNumbersAndTheLettersOfTheLanguage() {
        val names = listOf("day 1", "Day 2", "Day 10", "Étape 3", "Etape 10", "Oslo", "Zeltweg", "Ёлка", "Жук")
        val library = library()
        for (name in names.reversed()) library.add(hike.copy(name = name))
        library.save("Spring", 1.0, 2.0)
        assertEquals(listOf("My places") + names, library.entries.map { it.collection.name })
        assertEquals(listOf("My places") + names, library().entries.map { it.collection.name })
    }

    /** Ö is an O with a mark in German and a letter after Z in Swedish. */
    @Test
    @Config(qualifiers = "sv")
    fun theOrderIsOfTheAppsLanguage() {
        val library = library()
        for (name in listOf("Öland", "Oslo", "Zeltweg")) library.add(hike.copy(name = name))
        assertEquals(listOf("Oslo", "Zeltweg", "Öland"), library.entries.map { it.collection.name })
    }

    /** Read from the tracks kept, their rounding too: not after a deletion, nor for another line. */
    @Test
    fun aRouteIsSavedWhileATrackOfItsLineIsThere() {
        val line = floatArrayOf(46.62f, 14.30f, 46.625013f, 14.305017f, 46.63f, 14.31f)
        val library = library()
        assertFalse(library.hasTrack(line))
        library.saveTrack(listOf(line.copyOfRange(0, 4), line.copyOfRange(2, 6)), "Of two parts")
        library.add(hike.copy(tracks = listOf(Track("Of the phone", 0, listOf(line)))))
        assertFalse(library.hasTrack(line))
        library.saveTrack(listOf(line), "Island - Lake")
        assertTrue(library.hasTrack(line.copyOf()))
        val again = library()
        assertTrue(again.hasTrack(line))
        assertFalse(again.hasTrack(floatArrayOf(46.63f, 14.31f, 46.625013f, 14.305017f, 46.62f, 14.30f)))
        assertFalse(again.hasTrack(line + floatArrayOf(46.64f, 14.32f)))
        assertFalse(again.hasTrack(line.copyOf().also { it[2] = 46.6251f }))
        // Built again.
        assertTrue(again.hasTrack(line.copyOf().also { it[5] = Math.nextUp(it[5]) }))
        again.removeTrack(Library.MY_PLACES_ID, 1)
        assertFalse(library().hasTrack(line))
    }

    @Test
    fun theOldHeartsBecomeMyPlaces() {
        File(folder.root, "my_places.json").writeText("""[{"name":"Peak","lat":42.6,"lon":1.6}]""")
        val library = library()
        assertTrue(library.isSaved(42.6, 1.6))
        assertFalse(File(folder.root, "my_places.json").exists())
        assertEquals(1, library().myPlaces.bookmarks.size)
    }

    // Beside its middle, far from both ends: the track is near.
    @Test
    fun aTrackIsAsFarAsItsNearestPoint() {
        val track = Track("Way", 0, listOf(floatArrayOf(43f, 1f, 43.1f, 1f), floatArrayOf(43.1f, 1.2f, 43f, 1.2f)))
        assertEquals(1112.0, track.metersFrom(43.11, 1.0)!!, 15.0)
        assertEquals(811.0, track.metersFrom(43.1, 1.21)!!, 15.0)
        assertEquals(null, Track("Empty", 0, emptyList()).metersFrom(43.0, 1.0))
    }
}
