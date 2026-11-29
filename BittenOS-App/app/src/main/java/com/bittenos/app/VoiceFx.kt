package com.bittenos.app

import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.pow
import kotlin.math.sin

/**
 * Boost and clean-up for the voice, run on every sample on its way into the ring, before playback.
 *
 * Nothing here looks ahead, so it adds no delay at all - which rules out the FFT noise removers
 * that wait for a block of audio before they can say what the noise is. What it does instead:
 *  - a high-pass, which takes out rumble, fan hum, handling thumps and breath pops below the voice;
 *  - a gate that learns the level of the steady background and turns it down between words, and
 *    opens fast enough that the start of a word is not lost;
 *  - the boost;
 *  - a limiter last, so a big boost cannot clip into a crackle when someone shouts.
 *
 * The settings are read live from the companion, so moving a slider never restarts the audio.
 */
class VoiceFx(private val rate: Int, private val phoneMic: Boolean) {
    enum class Clean(val label: String) { Off("Off"), Light("Light"), Strong("Strong") }

    companion object {
        /** Boost in dB, one for each source: the phone's mic is much quieter than the mask's */
        @Volatile var boostDbPhone = 12f
        @Volatile var boostDbMask = 0f
        @Volatile var clean = Clean.Light
        const val MAX_BOOST_DB = 30f
    }

    // high-pass biquad, rebuilt when the clean-up level changes its corner
    private var b0 = 1f; private var b1 = 0f; private var b2 = 0f; private var a1 = 0f; private var a2 = 0f
    private var x1 = 0f; private var x2 = 0f; private var y1 = 0f; private var y2 = 0f
    private var builtFor: Clean? = null

    private fun ms(t: Float) = (1 - exp(-1.0 / (t / 1000.0 * rate))).toFloat()   // one-pole coefficient for a time constant
    private val envAtt = ms(3f); private val envRel = ms(40f)
    private val floorDown = ms(60f)
    //Rising, the floor creeps up at 4 dB a second at most. A time constant would let one shout
    //drag it halfway up to the shout, and the next sentence would then sit under the gate.
    private val floorUp = 10.0.pow(4.0 / 20 / rate).toFloat()
    private val gateOpen = ms(2f); private val gateClose = ms(150f)
    private val holdSamples = rate / 8                                          // 125 ms before a gate starts closing
    private val limRel = exp(-1.0 / (0.12 * rate)).toFloat()

    private var env = 0f
    private var floor = 0.002f
    private var gate = 1f
    private var hold = 0
    private var limPeak = 0f
    private var boost = 1f
    private var boostDbWas = Float.NaN

    private fun build(c: Clean) {
        builtFor = c
        if (c == Clean.Off) return
        val f = if (c == Clean.Strong) 150.0 else 100.0
        val w = 2 * PI * f / rate
        val q = 0.7071
        val alpha = sin(w) / (2 * q)
        val cw = cos(w)
        val a0 = 1 + alpha
        b0 = ((1 + cw) / 2 / a0).toFloat(); b1 = (-(1 + cw) / a0).toFloat(); b2 = b0
        a1 = (-2 * cw / a0).toFloat(); a2 = ((1 - alpha) / a0).toFloat()
        x1 = 0f; x2 = 0f; y1 = 0f; y2 = 0f
    }

    /** Called once per packet or mic read, so a setting change lands within 10 ms */
    fun refresh() {
        val c = clean
        if (c != builtFor) build(c)
        val db = if (phoneMic) boostDbPhone else boostDbMask
        if (db != boostDbWas) { boostDbWas = db; boost = 10f.pow(db / 20f) }
    }

    fun process(x: Float): Float {
        val c = builtFor ?: Clean.Off
        var y = x
        if (c != Clean.Off) {
            val h = b0 * y + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
            x2 = x1; x1 = y; y2 = y1; y1 = h
            y = h
            // the gate: env follows the voice, floor follows the quietest it has been lately
            val a = abs(y)
            env += (a - env) * (if (a > env) envAtt else envRel)
            if (env < floor) floor += (env - floor) * floorDown else floor *= floorUp
            if (floor < 0.0005f) floor = 0.0005f
            val open = env > floor * (if (c == Clean.Strong) 3.2f else 2.4f)
            if (open) hold = holdSamples else if (hold > 0) hold--
            val shut = if (c == Clean.Strong) 0.08f else 0.35f    // about -22 dB or -9 dB between words
            val want = if (open || hold > 0) 1f else shut
            gate += (want - gate) * (if (want > gate) gateOpen else gateClose)
            y *= gate
        }
        y *= boost
        val p = abs(y)
        limPeak = if (p > limPeak) p else limPeak * limRel
        if (limPeak > 0.9f) y *= 0.9f / limPeak
        return y
    }
}
