package com.mw2.recomp

import android.content.Context
import java.io.File

/**
 * A debug build's extra switches: `options.txt` in the app's external folder,
 * one `MW2_NAME=value` a line, given to the runtime as its switches are
 * (`NativeBridge.nativeSetOption`). `adb shell "echo MW2_TRACE_NET=1 >
 * /sdcard/Android/data/<package>/files/options.txt"` turns a trace on without
 * a rebuild. Read by a run (GameActivity.applyOptions) and by the driver
 * self-test's process (DriverTestService), whose `MW2_TEST_REFUSE_DEVICE=1`
 * stands in for a phone without descriptor indexing, to see the first-screen
 * check's screen (GraphicsPreflight) on a phone that has everything. The
 * runtime must be loaded already.
 */
object DebugOptions {
    fun apply(context: Context) {
        if (!BuildConfig.DEBUG) return
        val options = File(context.getExternalFilesDir(null) ?: context.filesDir, "options.txt")
        if (!options.isFile) return
        options.readLines().map { it.trim() }.forEach { line ->
            val at = line.indexOf('=')
            if (at > 0 && line.startsWith("MW2_")) {
                NativeBridge.nativeSetOption(line.substring(0, at), line.substring(at + 1))
            }
        }
    }
}
