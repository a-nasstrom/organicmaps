package app.organicmaps.wear

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.util.Log
import androidx.wear.remote.interactions.RemoteActivityHelper
import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearPages
import com.google.android.gms.wearable.CapabilityClient
import com.google.android.gms.wearable.MessageClient
import com.google.android.gms.wearable.Wearable
import java.util.UUID
import java.util.concurrent.CancellationException
import java.util.concurrent.ExecutionException

/** The phone with the app, when it can be reached now: pages opened on it and requests it answers. Main thread. */
internal class PhoneLink(private val context: Context) {
    private val main = Handler(Looper.getMainLooper())

    /**
     * Opens the page on the phone; told whether it opened. The page says so itself (WearPages), as the system's answer
     * may be a failure while it did open (wearos P2-5); an older phone that says nothing is judged by the system's.
     */
    fun open(uri: Uri, onOpen: (Boolean) -> Unit) {
        val token = UUID.randomUUID().toString()
        val messages = Wearable.getMessageClient(context)
        var listener: MessageClient.OnMessageReceivedListener? = null
        val done = inTime({ isOpen: Boolean ->
            listener?.let(messages::removeListener)
            onOpen(isOpen)
        }, false)
        listener =
            MessageClient.OnMessageReceivedListener { event ->
                if (event.path == WearPages.PATH_OPENED && WearPages.isOpened(event.data, token)) done(true)
            }.also(messages::addListener)
        val asked = uri.buildUpon().appendQueryParameter(WearPages.KEY_OPENED, token).build()
        withPhone(done) { phone ->
            start(asked, phone) { isOpen ->
                // The page's own word may still come.
                if (isOpen) done(true) else main.postDelayed({ done(false) }, OPENED_MILLIS)
            }
        }
    }

    /** The phone's answer, null when it is away or cannot answer within `timeoutMillis`. */
    fun request(path: String, data: ByteArray, timeoutMillis: Long = ANSWER_MILLIS, onAnswer: (ByteArray?) -> Unit) {
        val done = inTime(onAnswer, null, timeoutMillis)
        withPhone({ done(null) }) { phone ->
            Wearable
                .getMessageClient(context)
                .sendRequest(phone, path, data)
                .addOnSuccessListener(context.mainExecutor) { done(it) }
                .addOnFailureListener(context.mainExecutor) {
                    Log.w(TAG, "The phone does not answer $path", it)
                    done(null)
                }
        }
    }

    private fun start(uri: Uri, phone: String, onOpen: (Boolean) -> Unit) {
        val intent = Intent(Intent.ACTION_VIEW, uri).addCategory(Intent.CATEGORY_BROWSABLE)
        val started = RemoteActivityHelper(context).startRemoteActivity(intent, phone)
        started.addListener({
            val isOpen =
                try {
                    started.get()
                    true
                } catch (e: ExecutionException) {
                    Log.w(TAG, "The phone does not open $uri", e)
                    false
                } catch (e: CancellationException) {
                    Log.w(TAG, "The phone does not open $uri", e)
                    false
                }
            onOpen(isOpen)
        }, context.mainExecutor)
    }

    private fun withPhone(onAway: (Boolean) -> Unit, onPhone: (String) -> Unit) {
        Wearable
            .getCapabilityClient(context)
            .getCapability(WearNavigationData.CAPABILITY_PHONE_APP, CapabilityClient.FILTER_REACHABLE)
            .addOnSuccessListener(context.mainExecutor) { capability ->
                val phone = NavigationStateSource.selectCompanion(capability.nodes)
                if (phone == null) onAway(false) else onPhone(phone.id)
            }.addOnFailureListener(context.mainExecutor) { onAway(false) }
    }

    // The first result only, the fallback if none comes in time: Play services may never answer on a watch without
    // its phone.
    private fun <T> inTime(onResult: (T) -> Unit, fallback: T, timeoutMillis: Long = ANSWER_MILLIS): (T) -> Unit {
        var isDone = false
        val done = { result: T ->
            if (!isDone) {
                isDone = true
                onResult(result)
            }
        }
        main.postDelayed({ done(fallback) }, timeoutMillis)
        return done
    }

    private companion object {
        const val TAG = "PhoneLink"

        // A phone the watch wakes starts the app's core first: some seconds.
        const val ANSWER_MILLIS = 15_000L

        // The page's own word after the system said it failed: a message, a second or two.
        const val OPENED_MILLIS = 5_000L
    }
}
