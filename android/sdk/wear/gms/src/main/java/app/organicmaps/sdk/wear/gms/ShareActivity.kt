package app.organicmaps.sdk.wear.gms

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import app.organicmaps.wear.protocol.WearBookmarks

/** Opened by the watch (WearBookmarks.SHARE_URI): the phone's share sheet with the watch's text, a place's link. */
class ShareActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val text = intent.data?.getQueryParameter(WearBookmarks.KEY_TEXT)
        if (savedInstanceState == null && !text.isNullOrEmpty()) {
            val send = Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text)
            startActivity(Intent.createChooser(send, null))
            OpenedPage.tell(this, intent.data)
        }
        finish()
    }
}
