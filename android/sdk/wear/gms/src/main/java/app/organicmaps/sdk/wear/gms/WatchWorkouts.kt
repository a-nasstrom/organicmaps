package app.organicmaps.sdk.wear.gms

import android.content.Context
import android.content.pm.PackageManager
import android.health.connect.HealthConnectException
import android.health.connect.HealthConnectManager
import android.health.connect.InsertRecordsResponse
import android.net.Uri
import android.os.Build
import android.os.OutcomeReceiver
import android.util.Log
import androidx.annotation.RequiresApi
import app.organicmaps.wear.protocol.WearHealthData
import app.organicmaps.wear.protocol.WearWorkout
import app.organicmaps.wear.protocol.gms.WearWorkoutDataMapCodec
import com.google.android.gms.tasks.Tasks
import com.google.android.gms.wearable.DataClient
import com.google.android.gms.wearable.DataItem
import com.google.android.gms.wearable.DataMap
import com.google.android.gms.wearable.DataMapItem
import com.google.android.gms.wearable.PutDataMapRequest
import com.google.android.gms.wearable.PutDataRequest
import com.google.android.gms.wearable.Wearable
import java.io.IOException
import java.util.concurrent.CompletableFuture
import java.util.concurrent.ExecutionException

/**
 * The workouts the watch sent, written to Health Connect: those that came while the user had not allowed it wait in the
 * Data Layer. The platform's own Health Connect, Android 14 and later: no library for the older ones. Not on the main
 * thread.
 */
internal object WatchWorkouts {
    private const val TAG = "WatchWorkouts"

    fun isAllowed(context: Context): Boolean = Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE &&
        isGranted(context, HealthRecords.PERMISSIONS.first())

    /** Writes all that waits, each once. */
    @Synchronized
    fun saveAll(context: Context) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.UPSIDE_DOWN_CAKE || !isAllowed(context)) return
        val client = Wearable.getDataClient(context)
        handleAll(client, { save(context, client, it) }, { delete(context, client, it) })
    }

    /**
     * The workouts, then the deletions, each on its own: one that fails or is refused keeps none of the others, and no
     * deletion.
     */
    internal fun handleAll(client: DataClient, save: (DataItem) -> Unit, delete: (DataItem) -> Unit) {
        forEach(client, WearHealthData.PATH_WORKOUTS, "A workout is not written", save)
        forEach(client, WearHealthData.PATH_DELETED, "A workout is not deleted", delete)
    }

    private fun forEach(client: DataClient, path: String, failure: String, action: (DataItem) -> Unit) {
        // With the slash: PATH_WORKOUTS alone is a prefix of PATH_DELETED too.
        val uri = Uri.Builder().scheme(PutDataRequest.WEAR_URI_SCHEME).path("$path/").build()
        trying(failure) {
            val items = Tasks.await(client.getDataItems(uri, DataClient.FILTER_PREFIX))
            try {
                for (item in items) trying(failure) { action(item) }
            } finally {
                items.release()
            }
        }
    }

    /** The watch turns the setting off when the user refuses. */
    fun tellAccess(context: Context, isAllowed: Boolean) {
        val request = PutDataMapRequest.create(WearHealthData.PATH_ACCESS)
        request.dataMap.putInt(WearHealthData.KEY_VERSION, WearHealthData.VERSION)
        request.dataMap.putBoolean(WearHealthData.KEY_ALLOWED, isAllowed)
        request.dataMap.putLong(WearHealthData.KEY_ANSWERED_AT, System.currentTimeMillis())
        Wearable.getDataClient(context).putDataItem(request.asPutDataRequest().setUrgent())
    }

    @RequiresApi(Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
    private fun save(context: Context, client: DataClient, item: DataItem) {
        val asset = DataMapItem.fromDataItem(item).dataMap.getAsset(WearHealthData.KEY_WORKOUT) ?: return
        val bytes = Tasks.await(client.getFdForAsset(asset)).inputStream?.use { it.readBytes() } ?: return
        // Of a newer watch: it waits for a newer phone.
        val workout = WearWorkoutDataMapCodec.decode(DataMap.fromByteArray(bytes)) ?: return
        insert(context, workout)
        Tasks.await(client.deleteDataItems(item.uri))
        Log.i(TAG, "A workout of the watch is written")
    }

    // Deleted on the watch: what was written of it goes, what was not is not found, either is done.
    @RequiresApi(Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
    private fun delete(context: Context, client: DataClient, item: DataItem) {
        val start = DataMapItem.fromDataItem(item).dataMap.getLong(WearHealthData.KEY_START, -1)
        val filters = if (start >= 0) HealthRecords.idFilters(start) { isGranted(context, it) } else emptyList()
        if (filters.isNotEmpty()) {
            val done = CompletableFuture<Unit>()
            context.getSystemService(HealthConnectManager::class.java).deleteRecords(
                filters,
                Runnable::run,
                object : OutcomeReceiver<Void, HealthConnectException> {
                    override fun onResult(result: Void?) {
                        done.complete(Unit)
                    }

                    override fun onError(error: HealthConnectException) {
                        done.completeExceptionally(error)
                    }
                },
            )
            done.get()
        }
        Tasks.await(client.deleteDataItems(item.uri))
        Log.i(TAG, "A workout deleted on the watch is deleted")
    }

    private inline fun trying(failure: String, action: () -> Unit) {
        try {
            action()
        } catch (e: ExecutionException) {
            Log.w(TAG, failure, e)
        } catch (e: IOException) {
            Log.w(TAG, failure, e)
        } catch (e: IllegalArgumentException) {
            // Health Connect refuses a record's values.
            Log.w(TAG, failure, e)
        }
    }

    // Throws ExecutionException when it is not written.
    @RequiresApi(Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
    private fun insert(context: Context, workout: WearWorkout) {
        val done = CompletableFuture<Unit>()
        context.getSystemService(HealthConnectManager::class.java).insertRecords(
            HealthRecords.of(workout) { isGranted(context, it) },
            Runnable::run,
            object : OutcomeReceiver<InsertRecordsResponse, HealthConnectException> {
                override fun onResult(result: InsertRecordsResponse) {
                    done.complete(Unit)
                }

                override fun onError(error: HealthConnectException) {
                    done.completeExceptionally(error)
                }
            },
        )
        done.get()
    }

    @RequiresApi(Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
    private fun isGranted(context: Context, permission: String) =
        context.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED
}
