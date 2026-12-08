package com.bittenos.app

import android.content.Context
import android.content.Intent
import android.media.AudioFormat
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.ParcelFileDescriptor
import android.speech.RecognitionListener
import android.speech.RecognizerIntent
import android.speech.SpeechRecognizer
import java.io.OutputStream

/**
 * Turns the mask's mic into the words of a reply. The mask sends its mic as IMA ADPCM over
 * Bluetooth; it is unpacked here to 16 kHz PCM and poured into Android's own speech recogniser
 * through a pipe, instead of the phone's mic. That needs Android 13, the first to take audio from
 * an app like this.
 */
object Dictation {
    private val main = Handler(Looper.getMainLooper())
    private var rec: SpeechRecognizer? = null
    @Volatile private var out: OutputStream? = null
    private var readSide: ParcelFileDescriptor? = null

    fun start(ctx: Context) {
        cancel()
        if (Build.VERSION.SDK_INT < 33) { PhoneLink.send("F", "Speaking a reply needs Android 13 or newer"); return }
        if (!SpeechRecognizer.isRecognitionAvailable(ctx)) { PhoneLink.send("F", "This phone has no speech recognition"); return }
        val pipe = ParcelFileDescriptor.createPipe()
        readSide = pipe[0]
        out = ParcelFileDescriptor.AutoCloseOutputStream(pipe[1])
        // On the phone itself where it can be: works with no signal, and nothing leaves the phone
        val r = if (SpeechRecognizer.isOnDeviceRecognitionAvailable(ctx)) SpeechRecognizer.createOnDeviceSpeechRecognizer(ctx)
                else SpeechRecognizer.createSpeechRecognizer(ctx)
        rec = r
        r.setRecognitionListener(object : RecognitionListener {
            override fun onResults(b: Bundle?) {
                val said = b?.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION)?.firstOrNull().orEmpty()
                if (said.isBlank()) PhoneLink.send("F", "Didn't catch any words") else PhoneLink.send("S", MaskText.clean(said, 300))
                done()
            }
            override fun onError(error: Int) {
                PhoneLink.send("F", when (error) {
                    SpeechRecognizer.ERROR_NO_MATCH, SpeechRecognizer.ERROR_SPEECH_TIMEOUT -> "Didn't catch any words"
                    SpeechRecognizer.ERROR_NETWORK, SpeechRecognizer.ERROR_NETWORK_TIMEOUT -> "Speech needs signal on this phone"
                    SpeechRecognizer.ERROR_INSUFFICIENT_PERMISSIONS -> "Allow the microphone in the BittenOS app"
                    else -> "Speech recognition failed ($error)"
                })
                done()
            }
            override fun onReadyForSpeech(p: Bundle?) {}
            override fun onBeginningOfSpeech() {}
            override fun onRmsChanged(v: Float) {}
            override fun onBufferReceived(b: ByteArray?) {}
            override fun onEndOfSpeech() {}
            override fun onPartialResults(b: Bundle?) {}
            override fun onEvent(t: Int, b: Bundle?) {}
        })
        val i = Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).apply {
            putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
            putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE, pipe[0])
            putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_ENCODING, AudioFormat.ENCODING_PCM_16BIT)
            putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_SAMPLING_RATE, 16000)
            putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_CHANNEL_COUNT, 1)
            putExtra(RecognizerIntent.EXTRA_MAX_RESULTS, 1)
            // the button says when you've finished, not a pause for breath
            putExtra(RecognizerIntent.EXTRA_SPEECH_INPUT_COMPLETE_SILENCE_LENGTH_MILLIS, 20000L)
        }
        r.startListening(i)
    }

    /** One packet from the mask: sequence, the decoder's starting point, then two samples a byte */
    fun feed(p: ByteArray) {
        val o = out ?: return
        if (p.size < 5) return
        var pred = (p[1].toInt() and 0xFF) or (p[2].toInt() shl 8)     // signed 16-bit, little end first
        var idx = (p[3].toInt() and 0xFF).coerceIn(0, 88)
        val pcm = ByteArray((p.size - 4) * 4)
        var w = 0
        for (k in 4 until p.size) {
            val b = p[k].toInt() and 0xFF
            for (nib in intArrayOf(b and 0x0F, b shr 4)) {
                val step = STEP[idx]
                var d = step shr 3
                if (nib and 4 != 0) d += step
                if (nib and 2 != 0) d += step shr 1
                if (nib and 1 != 0) d += step shr 2
                pred = (if (nib and 8 != 0) pred - d else pred + d).coerceIn(-32768, 32767)
                idx = (idx + IDX[nib]).coerceIn(0, 88)
                pcm[w++] = pred.toByte(); pcm[w++] = (pred shr 8).toByte()
            }
        }
        runCatching { o.write(pcm) }.onFailure { out = null }
    }

    /** The wearer pressed the button: that was the whole reply */
    fun finish() {
        val o = out ?: return
        out = null
        runCatching { o.close() }          // the end of the audio, so the recogniser gives its answer
        main.post { rec?.stopListening() }
    }

    fun cancel() {
        out?.let { runCatching { it.close() } }
        out = null
        rec?.cancel()
        done()
    }

    /** Always on the main thread: the mask's messages are handled there, and so are the results */
    private fun done() {
        rec?.destroy(); rec = null
        readSide?.let { runCatching { it.close() } }; readSide = null
        PhoneLink.fast(false)
    }

    private val STEP = intArrayOf(7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,
        107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,
        1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,
        12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767)
    private val IDX = intArrayOf(-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8)
}
