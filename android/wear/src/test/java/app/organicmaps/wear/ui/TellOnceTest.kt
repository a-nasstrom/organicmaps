package app.organicmaps.wear.ui

import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.snapshots.Snapshot
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Test

/** A notice told once for a while, as "The route could not be restored" (review 7 P1-2). */
class TellOnceTest {
    @Test
    fun clearingTheFlagDoesNotCutTheTimeShort() = runBlocking {
        val flag = mutableStateOf(true)
        val shown = mutableListOf<Boolean>()
        val telling =
            launch {
                tellOnce(
                    isSet = { flag.value },
                    take = { flag.value.also { flag.value = false } },
                    millis = 100,
                ) { shown += it }
            }
        delay(20)
        // The cleared flag is seen while the notice is up, as Compose's frames would tell it.
        Snapshot.sendApplyNotifications()
        delay(20)
        assertEquals(listOf(true), shown)
        delay(200)
        assertEquals(listOf(true, false), shown)

        // Set again later: told again.
        flag.value = true
        Snapshot.sendApplyNotifications()
        delay(300)
        assertEquals(listOf(true, false, true, false), shown)
        telling.cancel()
    }
}
