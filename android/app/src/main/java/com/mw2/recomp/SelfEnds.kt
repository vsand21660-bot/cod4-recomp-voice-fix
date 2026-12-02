package com.mw2.recomp

import android.content.Context
import android.os.Process
import java.io.File
import kotlin.math.abs

/**
 * The app's own ends of its own processes, written down before they happen.
 *
 * The game and the driver test are ended with Process.killProcess (the game
 * after the runtime was asked to stop, the test when it is over), which
 * Android records as "killed by a signal, signal 9". A log reader took that
 * for the system killing the game for memory: every one of the "signal 9"
 * ends in three players' logs (Discord C0127, C0130, C0132) was the app
 * closing the run. The line written here, in a file all the app's processes
 * share, is what "How the last runs ended" (DeviceInfo.exits) reads back to
 * say "ended by the app itself".
 */
object SelfEnds {
    private const val FILE = "self-ends.txt"
    private const val KEEP = 24

    /**
     * How far apart (ms) a marker and the system's record of the end may be:
     * the kill follows the marker by milliseconds, and a process number is
     * not met again within a minute.
     */
    const val WINDOW_MS = 60_000L

    class End(val pid: Int, val at: Long, val why: String)

    fun line(pid: Int, at: Long, why: String): String =
        "$pid\t$at\t${why.replace('\n', ' ').replace('\t', ' ')}"

    fun parse(text: String): List<End> = text.lineSequence().mapNotNull { line ->
        val parts = line.split('\t', limit = 3)
        val pid = parts.getOrNull(0)?.toIntOrNull()
        val at = parts.getOrNull(1)?.toLongOrNull()
        if (parts.size != 3 || pid == null || at == null) null else End(pid, at, parts[2])
    }.toList()

    /** The marker of the end of process [pid] that the system recorded at [recordedAt], or null: it ended some other way. */
    fun find(ends: List<End>, pid: Int, recordedAt: Long): End? =
        ends.lastOrNull { it.pid == pid && abs(recordedAt - it.at) <= WINDOW_MS }

    private fun file(context: Context) = File(context.applicationContext.filesDir, FILE)

    fun read(context: Context): List<End> = try {
        parse(file(context).readText())
    } catch (_: Throwable) {
        emptyList()
    }

    /** Writes the marker of [pid]'s end, whole and at once. Never throws: the end it is for must still happen. */
    fun note(context: Context, pid: Int, why: String) {
        try {
            val file = file(context)
            file.appendText(line(pid, System.currentTimeMillis(), why) + "\n")
            if (file.length() > 4096) {
                file.writeText(parse(file.readText()).takeLast(KEEP).joinToString("") { line(it.pid, it.at, it.why) + "\n" })
            }
        } catch (_: Throwable) {
        }
    }

    /** Ends this process, with a marker that says why. */
    fun end(context: Context, why: String) {
        note(context, Process.myPid(), why)
        Process.killProcess(Process.myPid())
    }
}
