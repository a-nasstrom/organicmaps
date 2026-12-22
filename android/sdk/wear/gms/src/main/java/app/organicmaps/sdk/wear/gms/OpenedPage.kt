package app.organicmaps.sdk.wear.gms

import android.content.Context
import android.net.Uri
import android.util.Log
import app.organicmaps.wear.protocol.WearPages
import com.google.android.gms.wearable.Wearable

/** A page the watch opened tells it that it is open (WearPages); a page an older watch opened is told nothing. */
internal object OpenedPage {
    /** What the page sends back, null when the watch asked for nothing. */
    fun answer(uri: Uri?): ByteArray? =
        uri?.getQueryParameter(WearPages.KEY_OPENED)?.takeIf { it.isNotEmpty() }?.let(WearPages::opened)

    // To every watch: only the one with the token waits for it.
    fun tell(context: Context, uri: Uri?) {
        val answer = answer(uri) ?: return
        val app = context.applicationContext
        val messages = Wearable.getMessageClient(app)
        Wearable.getNodeClient(app).connectedNodes.addOnSuccessListener { nodes ->
            nodes.forEach { node ->
                messages.sendMessage(node.id, WearPages.PATH_OPENED, answer).addOnFailureListener {
                    Log.w(TAG, "The watch is not told that its page opened", it)
                }
            }
        }
    }

    private const val TAG = "OpenedPage"
}
