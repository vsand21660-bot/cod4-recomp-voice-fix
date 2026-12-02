package com.mw2.recomp

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import kotlin.math.PI
import kotlin.math.exp
import kotlin.math.min
import kotlin.math.sin

/**
 * The short sound an achievement makes (Settings, Achievement sound): two
 * soft bell-like notes, a fifth apart, that the app makes from sine waves
 * itself. It is nobody's recording, and not the console's.
 */
object AchievementChime {
    const val RATE = 44_100

    /** A, then the E over it, in Hz. */
    private val NOTES = doubleArrayOf(880.0, 1318.5)

    /** Seconds from one note's start to the next's, and how long the last rings. */
    private const val STEP = 0.13
    private const val RING = 0.45

    /** The loudest sample as a share of full scale: a cue, not an alarm. */
    private const val PEAK = 0.35

    /** The chime as 16-bit mono. Every note rises over 8 ms and dies away smoothly, so there is no click at either end. */
    fun samples(rate: Int = RATE): ShortArray {
        val length = ((STEP * (NOTES.size - 1) + RING) * rate).toInt()
        val mix = DoubleArray(length)
        NOTES.forEachIndexed { index, hz ->
            val start = (index * STEP * rate).toInt()
            for (n in 0 until length - start) {
                val t = n.toDouble() / rate
                val attack = min(1.0, t / 0.008)
                // The note's second partial, a little of it, gives the bell its ring.
                val tone = sin(2 * PI * hz * t) + 0.25 * sin(2 * PI * hz * 2.0 * t)
                mix[start + n] += tone * attack * exp(-t * 7.0)
            }
        }
        val loudest = mix.maxOf { kotlin.math.abs(it) }.coerceAtLeast(1e-9)
        // The tail is a fade of its own over the last 20 ms: exp() has not quite reached nothing.
        val fade = (0.02 * rate).toInt()
        return ShortArray(length) { n ->
            val tail = min(1.0, (length - 1 - n).toDouble() / fade)
            (mix[n] / loudest * PEAK * tail * Short.MAX_VALUE).toInt().toShort()
        }
    }

    /** Plays it once, in the background; nothing happens where the device has no sound output to open. */
    fun play() {
        try {
            val data = samples()
            val track = AudioTrack.Builder()
                .setAudioAttributes(
                    AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_GAME)
                        .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                        .build(),
                )
                .setAudioFormat(
                    AudioFormat.Builder()
                        .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                        .setSampleRate(RATE)
                        .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                        .build(),
                )
                .setBufferSizeInBytes(data.size * 2)
                .setTransferMode(AudioTrack.MODE_STATIC)
                .build()
            track.write(data, 0, data.size)
            track.setNotificationMarkerPosition(data.size - 1)
            track.setPlaybackPositionUpdateListener(object : AudioTrack.OnPlaybackPositionUpdateListener {
                override fun onMarkerReached(t: AudioTrack) {
                    android.util.Log.i("achievement", "chime played to its end")
                    t.release()
                }
                override fun onPeriodicNotification(t: AudioTrack) = Unit
            })
            track.play()
            android.util.Log.i("achievement", "chime started: ${data.size} samples at $RATE Hz, track state ${track.playState}")
        } catch (failure: Throwable) {
            // No sound is no reason to lose the popup.
            android.util.Log.w("achievement", "the chime did not play", failure)
        }
    }
}
