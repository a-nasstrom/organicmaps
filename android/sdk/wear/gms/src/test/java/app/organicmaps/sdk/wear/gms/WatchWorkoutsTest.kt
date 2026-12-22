package app.organicmaps.sdk.wear.gms

import android.net.Uri
import app.organicmaps.wear.protocol.WearHealthData
import com.google.android.gms.tasks.Tasks
import com.google.android.gms.wearable.DataClient
import com.google.android.gms.wearable.DataItem
import com.google.android.gms.wearable.DataItemBuffer
import java.io.IOException
import java.util.concurrent.ExecutionException
import java.util.concurrent.Executors
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.ArgumentMatchers.any
import org.mockito.ArgumentMatchers.eq
import org.mockito.Mockito.mock
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner

@RunWith(RobolectricTestRunner::class)
class WatchWorkoutsTest {
    private val saved = mutableListOf<String>()
    private val deleted = mutableListOf<String>()

    private fun handleAll(paths: List<String>, save: (String) -> Unit = {}, delete: (String) -> Unit = {}) {
        val items =
            paths.map { path ->
                mock(DataItem::class.java).also { `when`(it.uri).thenReturn(Uri.parse("wear://watch$path")) }
            }
        val client = mock(DataClient::class.java)
        `when`(client.getDataItems(any(Uri::class.java), eq(DataClient.FILTER_PREFIX))).thenAnswer { call ->
            val prefix = call.getArgument<Uri>(0).path.orEmpty()
            val found = items.filter { it.uri.path.orEmpty().startsWith(prefix) }.toMutableList()
            val buffer = mock(DataItemBuffer::class.java)
            `when`(buffer.iterator()).thenReturn(found.iterator())
            Tasks.forResult(buffer)
        }
        // Not on the main thread, as the service.
        val executor = Executors.newSingleThreadExecutor()
        try {
            executor
                .submit {
                    WatchWorkouts.handleAll(
                        client,
                        { item -> item.uri.lastPathSegment!!.let { save(it).also { _ -> saved += it } } },
                        { item -> item.uri.lastPathSegment!!.let { delete(it).also { _ -> deleted += it } } },
                    )
                }.get()
        } finally {
            executor.shutdown()
        }
    }

    @Test
    fun aDeletionIsToldFromAWorkout() {
        handleAll(listOf("${WearHealthData.PATH_WORKOUTS}/1", "${WearHealthData.PATH_DELETED}/2"))
        assertEquals(listOf("1"), saved)
        assertEquals(listOf("2"), deleted)
    }

    @Test
    fun aWorkoutThatIsNotWrittenKeepsNoDeletion() {
        val failures =
            listOf(ExecutionException(IOException()), IOException(), IllegalArgumentException("Out of the range"))
        for (failure in failures) {
            saved.clear()
            deleted.clear()
            handleAll(
                listOf(
                    "${WearHealthData.PATH_WORKOUTS}/1",
                    "${WearHealthData.PATH_WORKOUTS}/2",
                    "${WearHealthData.PATH_DELETED}/3",
                    "${WearHealthData.PATH_DELETED}/4",
                ),
                save = { if (it == "1") throw failure },
                delete = { if (it == "3") throw failure },
            )
            assertEquals(listOf("2"), saved)
            assertEquals(listOf("4"), deleted)
        }
    }
}
