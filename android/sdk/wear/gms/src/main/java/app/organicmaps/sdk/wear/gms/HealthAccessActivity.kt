package app.organicmaps.sdk.wear.gms

import android.app.Activity
import android.content.ActivityNotFoundException
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.util.Log
import kotlin.concurrent.thread

/**
 * Opened by the watch to ask for Health Connect, where its workouts are written; answered, the watch is told. Health
 * Connect itself opens it for the app's privacy policy.
 */
class HealthAccessActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (savedInstanceState == null) OpenedPage.tell(this, intent.data)
        if (intent.action == Intent.ACTION_VIEW_PERMISSION_USAGE) {
            showPrivacyPolicy()
            finish()
        } else if (Build.VERSION.SDK_INT < Build.VERSION_CODES.UPSIDE_DOWN_CAKE || WatchWorkouts.isAllowed(this)) {
            answer()
        } else if (savedInstanceState == null) {
            requestPermissions(HealthRecords.PERMISSIONS, REQUEST)
        }
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        answer()
    }

    private fun answer() {
        val context = applicationContext
        WatchWorkouts.tellAccess(context, WatchWorkouts.isAllowed(context))
        thread(name = "WatchWorkouts") { WatchWorkouts.saveAll(context) }
        finish()
    }

    private fun showPrivacyPolicy() {
        try {
            startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(PRIVACY_URL)))
        } catch (e: ActivityNotFoundException) {
            Log.w("HealthAccess", "No browser", e)
        }
    }

    private companion object {
        const val REQUEST = 1
        const val PRIVACY_URL = "https://organicmaps.app/privacy/"
    }
}
