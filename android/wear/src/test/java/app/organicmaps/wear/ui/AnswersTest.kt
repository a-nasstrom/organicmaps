package app.organicmaps.wear.ui

import android.app.Application
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.shadows.ShadowLooper

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], application = Application::class)
class AnswersTest {
    /** The dialog fades out after its answer: the name asked about is still on it. */
    @Test
    fun whatWasAskedAboutStaysAfterTheAnswer() {
        var asked by mutableStateOf<String?>(null)
        var told: String? = null
        Robolectric.buildActivity(ComponentActivity::class.java).setup().get().setContent { told = lastAsked(asked) }

        fun toldOf(next: String?): String? {
            asked = next
            ShadowLooper.idleMainLooper()
            return told
        }
        assertEquals(null, toldOf(null))
        assertEquals("Mark", toldOf("Mark"))
        assertEquals("Mark", toldOf(null))
        assertEquals("Track", toldOf("Track"))
        assertEquals("Track", toldOf(null))
    }
}
