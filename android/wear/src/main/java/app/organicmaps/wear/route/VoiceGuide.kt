package app.organicmaps.wear.route

import android.content.Context
import android.media.AudioAttributes
import android.media.AudioFocusRequest
import android.media.AudioManager
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.speech.tts.TextToSpeech
import android.speech.tts.UtteranceProgressListener
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import java.util.Locale

/**
 * The spoken instructions in the phone's words (wearable::VoiceNotices), as VoiceGuide in the watchOS app: through
 * headphones or the watch's speaker, other audio ducked meanwhile. The system's speech takes seconds to start, so it is
 * warmed up as a navigation begins and kept a while after it. Main thread.
 */
internal class VoiceGuide(private val context: Context, private val isEnabled: () -> Boolean) {
    /** The last instruction said, to hear it again; also with the voice off. */
    var lastText by mutableStateOf<String?>(null)
        private set

    /** The language of the words is settled: the app's, or English when the watch has no voice for it. */
    var onLocale: ((String) -> Unit)? = null

    private val audio = context.getSystemService(AudioManager::class.java)
    private val main = Handler(Looper.getMainLooper())
    private val attributes =
        AudioAttributes
            .Builder()
            .setUsage(AudioAttributes.USAGE_ASSISTANCE_NAVIGATION_GUIDANCE)
            .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH)
            .build()
    private val focus =
        AudioFocusRequest
            .Builder(AudioManager.AUDIOFOCUS_GAIN_TRANSIENT_MAY_DUCK)
            .setAudioAttributes(attributes)
            .build()
    private val release = Runnable { release() }

    private var speech: TextToSpeech? = null
    private var isReady = false
    private var locale = ENGLISH

    // Said while the speech was starting: still worth hearing for a few seconds.
    private var waiting: Pair<String, Long>? = null

    fun warmUp() {
        main.removeCallbacks(release)
        if (speech != null) return
        locale = voiceLocale(Locale.getDefault(), localesOfWords())
        onLocale?.invoke(locale)
        if (!isEnabled()) return
        speech = TextToSpeech(context) { status -> main.post { didStart(status) } }
    }

    fun say(text: String) {
        if (text.isEmpty()) return
        lastText = text
        Log.i(TAG, "Voice (${if (isEnabled()) "on" else "off"}): $text")
        if (isEnabled()) speak(text)
    }

    fun repeatLast() {
        lastText?.let(::speak)
    }

    /** Muted: at once. */
    fun silence() {
        waiting = null
        speech?.stop()
        audio?.abandonAudioFocusRequest(focus)
    }

    /** The navigation ended: nothing to repeat; the speech goes in a while, not at each planning anew. */
    fun reset() {
        if (speech == null && lastText == null) return
        silence()
        lastText = null
        main.removeCallbacks(release)
        main.postDelayed(release, KEPT_MS)
    }

    private fun speak(text: String) {
        val engine = speech
        if (engine == null || !isReady) {
            waiting = text to SystemClock.elapsedRealtime()
            if (engine == null) speech = TextToSpeech(context) { status -> main.post { didStart(status) } }
            return
        }
        audio?.requestAudioFocus(focus)
        // A newer instruction replaces one still being said.
        engine.speak(text, TextToSpeech.QUEUE_FLUSH, null, text)
    }

    private fun didStart(status: Int) {
        val engine = speech ?: return
        if (status != TextToSpeech.SUCCESS) {
            Log.w(TAG, "No speech on this watch: $status")
            return
        }
        engine.setAudioAttributes(attributes)
        engine.setOnUtteranceProgressListener(
            object : UtteranceProgressListener() {
                override fun onStart(id: String) = Unit

                override fun onDone(id: String) = ended()

                @Deprecated("Called by the system's base class")
                override fun onError(id: String) = ended()
            },
        )
        val hasVoice = engine.setLanguage(Locale.forLanguageTag(locale)) >= TextToSpeech.LANG_AVAILABLE
        if (!hasVoice) {
            // English words in an English voice rather than silence, or other words in it.
            Log.w(TAG, "No voice for $locale")
            waiting = null
            locale = ENGLISH
            engine.setLanguage(Locale.ENGLISH)
            onLocale?.invoke(locale)
        }
        isReady = true
        waiting?.let { (text, since) -> if (SystemClock.elapsedRealtime() - since < WORTH_SAYING_MS) speak(text) }
        waiting = null
    }

    // On the speech's thread.
    private fun ended() {
        main.post { if (speech?.isSpeaking != true) audio?.abandonAudioFocusRequest(focus) }
    }

    private fun release() {
        speech?.shutdown()
        speech = null
        isReady = false
    }

    // "en.json" for "en" in data/sound-strings.
    private fun localesOfWords(): Set<String> = context.assets
        .list(WORDS_DIR)
        .orEmpty()
        .map { it.removeSuffix(".json") }
        .toSet()

    companion object {
        private const val TAG = "VoiceGuide"
        private const val WORDS_DIR = "sound-strings"
        private const val ENGLISH = "en"
        private const val WORTH_SAYING_MS = 8000L
        private const val KEPT_MS = 60_000L

        /**
         * The words' locale for the app's language: its script or region when there is one (zh-Hant, pt-BR), else the
         * language; English when there is none.
         */
        fun voiceLocale(locale: Locale, available: Set<String>): String {
            // Android's old codes come as the new ones in a tag: "he" for "iw".
            val language = locale.toLanguageTag().substringBefore('-')
            val script = locale.script.ifEmpty { chineseScript(language, locale.country) }
            return listOf("$language-$script", "$language-${locale.country}", language, OTHER_CODES[language])
                .firstOrNull { it in available } ?: ENGLISH
        }

        // A region tells the script of Chinese when the locale does not.
        private fun chineseScript(language: String, country: String): String = when {
            language != "zh" -> ""
            country in setOf("TW", "HK", "MO") -> "Hant"
            else -> "Hans"
        }

        private val OTHER_CODES = mapOf("no" to "nb", "nn" to "nb")
    }
}
