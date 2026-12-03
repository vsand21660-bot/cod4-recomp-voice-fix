package com.mw2.recomp

import android.app.ActivityManager
import android.app.Service
import android.content.Context
import android.content.Intent
import android.graphics.PixelFormat
import android.media.ImageReader
import android.os.Handler
import android.os.HandlerThread
import android.os.IBinder
import android.os.Process
import android.os.SystemClock
import java.io.File
import kotlin.concurrent.thread

/**
 * Whether a driver can run the renderer, found out before the game is
 * started on it (runtime/gpu/vulkan/selftest.cpp): the device made as a run
 * makes it, one frame drawn off screen with shaders built as the renderer's
 * are, and its pixels compared with what they must be.
 *
 * In a process of its own (":drivertest", [DriverTestService]): a driver is
 * opened once in a process's life, and one that crashes or hangs takes that
 * process and not the launcher. The process writes each step to a file as
 * it starts it, so one that died has said how far it got.
 */
object DriverSelfTest {

    /** What a test said. [device] and the rest are the Vulkan driver's own account of itself, "" where it never got that far. */
    data class Result(
        val passed: Boolean,
        /** In English, as the log is: why it failed, or "". */
        val reason: String,
        val device: String = "",
        val vendorId: String = "",
        val deviceId: String = "",
        val driverName: String = "",
        val driverInfo: String = "",
        val api: String = "",
        val opened: String = "",
        /** The same frame drawn other ways after a textured draw failed (selftest.cpp, Variant), each "name ok" or "name FAILED (what)". */
        val variants: String = "",
        /**
         * The way the renderer draws on this driver instead of its usual one (selftest.cpp, Form), or "": the
         * frame drawn as the renderer usually draws failed ([usual] says how) and drawn this way it passed, so
         * the test passed. The game is told it (GameActivity.applyDriver, MW2_DRIVER_FORM).
         */
        val form: String = "",
        /** Why the frame drawn the usual way failed, where [form] saved the test; else "". */
        val usual: String = "",
        /**
         * On Arm's own driver, what a cutout drawn after a pipeline bind left of its depth, with the depth
         * tests left as they were and set again (selftest.cpp, the report's `bind=`): each "kept" or
         * "lost" with the two pixels read. "" where the test did not ask. The renderer sets them again
         * on every Mali (bind_state.h); "lost" on the first is Arm's erratum 3809538.
         */
        val bind: String = "",
        /**
         * Why the swapchain stage failed (selftest.cpp, MakeSwapchain) after the frame was drawn right, or "": the
         * driver would not make a swapchain on the window the test made, or died or hung in doing it. A driver
         * the player chose or the catalog offers fails on it ([passed] false); the phone's own does not ([settle]).
         */
        val swapchainFailure: String = "",
    ) {
        /** One line for the log and a shared report. */
        fun line(): String = buildString {
            append(
                when {
                    !passed -> "FAILED: $reason"
                    form.isNotEmpty() -> "passed drawn the $form way (the usual way it failed: $usual)"
                    else -> "passed"
                },
            )
            if (passed && swapchainFailure.isNotEmpty()) {
                append("; the swapchain stage failed ($swapchainFailure), not held against the phone's own driver: the game starts")
            }
            // Which of the other ways came out right names what the driver gets wrong.
            if (variants.isNotEmpty()) append("; the frame drawn other ways: $variants")
            if (bind.isNotEmpty()) append("; the depth tests after a pipeline bind (a cutout's discard): $bind")
            if (device.isNotEmpty()) append("; $device (vendor $vendorId device $deviceId), $driverName $driverInfo, Vulkan $api")
        }
    }

    /**
     * What a driver's result comes to for the game. The test's window is an ImageReader's, not the game's
     * SurfaceView, so a phone's own driver that drew the frame right and would not make a swapchain on it
     * is not stopped from starting the game, which has the real surface: the failure stays in the log and the
     * report. A driver the player chose or the catalog offers has no such standing: the same failure fails it.
     */
    fun settle(result: Result, phonesOwnDriver: Boolean): Result =
        if (phonesOwnDriver && !result.passed && result.swapchainFailure.isNotEmpty()) result.copy(passed = true, reason = "") else result

    /**
     * The verdict in a report file. A file without a result line is a
     * process that died or hung ([ended]: it is known to be gone): the last
     * step it began is where.
     */
    fun parse(report: String, ended: Boolean): Result {
        val values = HashMap<String, String>()
        val variants = ArrayList<String>()
        var stage = ""
        for (line in report.lineSequence()) {
            val at = line.indexOf('=')
            if (at <= 0) continue
            val key = line.substring(0, at)
            val value = line.substring(at + 1)
            if (key == "stage") stage = value else if (key == "variant") variants.add(value) else values[key] = value
        }
        val result = values["result"]
        val reason = when {
            result == "pass" -> ""
            result != null -> result.removePrefix("fail:").ifEmpty { "unknown" }
            // The frame itself failed and one of its variants died or hung: the frame's reason stays the reason.
            values["base"] != null -> "${values["base"]!!.removePrefix("fail:")}; then the driver ${if (ended) "crashed" else "hung"} at ${stageName(stage)}"
            stage.isEmpty() -> if (ended) "the test's process ended before it began" else "the test did not start"
            else -> "the driver ${if (ended) "crashed" else "hung"} at ${stageName(stage)}"
        }
        // The frame was drawn right ("drawing=pass") and the swapchain stage after it failed, or died or hung.
        val swapchainFailure = when {
            values["drawing"] != "pass" -> ""
            values["swapchain"]?.startsWith("fail:") == true -> values["swapchain"]!!.removePrefix("fail:").ifEmpty { "unknown" }
            result == null && stage == "swapchain" -> "the driver ${if (ended) "crashed" else "hung"} at ${stageName(stage)}"
            else -> ""
        }
        val passed = result == "pass"
        // A form is only ever the reason a test passed: written before a result line, it is nothing without one.
        val form = if (passed) values["form"].orEmpty() else ""
        return Result(
            passed = passed,
            reason = reason,
            device = values["device"].orEmpty(),
            vendorId = values["vendor"].orEmpty(),
            deviceId = values["deviceId"].orEmpty(),
            driverName = values["driverName"].orEmpty(),
            driverInfo = values["driverInfo"].orEmpty(),
            api = values["api"].orEmpty(),
            opened = values["driver"].orEmpty(),
            variants = variants.joinToString(", "),
            form = form,
            usual = if (form.isEmpty()) "" else values["base"].orEmpty().removePrefix("fail:"),
            bind = values["bind"].orEmpty(),
            swapchainFailure = swapchainFailure,
        )
    }

    private fun stageName(stage: String): String = when (stage) {
        "open" -> "loading"
        "instance" -> "vkCreateInstance"
        "device" -> "making the device"
        "shaders" -> "the shaders"
        "pipelines" -> "compiling the pipelines"
        "draw" -> "drawing the test frame"
        "variants" -> "the frame drawn other ways"
        "compare" -> "reading the frame back"
        "swapchain" -> "making a swapchain for the screen"
        else -> stage
    }

    private const val TIMEOUT_MS = 25_000L
    private val lock = Any()

    /** How the reason of a test that never ran begins: it says nothing of the driver. */
    const val NOT_STARTED = "the test could not be started"

    private fun reportFile(context: Context) = File(context.filesDir, "driver-selftest.txt")

    /**
     * Tests [driver], or the phone's own driver for null. Blocks for as long
     * as the test takes, a few seconds, and [TIMEOUT_MS] at the most: not
     * for the main thread. One test at a time.
     */
    fun run(context: Context, driver: DriverStore.Driver?): Result = synchronized(lock) {
        val app = context.applicationContext
        val report = reportFile(app)
        endProcess(app)
        report.delete()
        val intent = Intent(app, DriverTestService::class.java)
            .putExtra(DriverTestService.DIRECTORY, driver?.directory?.absolutePath.orEmpty())
            .putExtra(DriverTestService.LIBRARY, driver?.library.orEmpty())
            .putExtra(DriverTestService.REPORT, report.absolutePath)
        try {
            app.startService(intent)
        } catch (error: Exception) {
            // The app is not in front (Android 8 on): asked again when it is.
            return Result(false, "$NOT_STARTED (${error.message})")
        }
        val began = SystemClock.elapsedRealtime()
        var seen = false
        var ended = false
        while (SystemClock.elapsedRealtime() - began < TIMEOUT_MS) {
            Thread.sleep(100)
            val text = read(report)
            if (text.contains("\nresult=") || text.startsWith("result=")) break
            val alive = processId(app) != null
            seen = seen || alive
            // Gone without a verdict, after it was seen or should long have been.
            if (!alive && (seen || SystemClock.elapsedRealtime() - began > 5_000)) {
                ended = true
                break
            }
        }
        // What the process wrote in its last moment.
        if (ended) Thread.sleep(150)
        val result = settle(parse(read(report), ended), phonesOwnDriver = driver == null)
        endProcess(app)
        result
    }

    private fun read(file: File): String = try {
        file.readText()
    } catch (_: Exception) {
        ""
    }

    private fun processId(context: Context): Int? {
        val name = context.packageName + DriverTestService.PROCESS
        return context.getSystemService(ActivityManager::class.java).runningAppProcesses
            ?.firstOrNull { it.processName == name }?.pid
    }

    /** The test's process, ended: the next test opens its driver in a new one. */
    private fun endProcess(context: Context) {
        try {
            context.stopService(Intent(context, DriverTestService::class.java))
        } catch (_: Exception) {
        }
        processId(context)?.let { SelfEnds.note(context, it, "the app ended its driver test"); Process.killProcess(it) }
    }
}

/**
 * The self-test's process: loads the runtime, selects the driver it was
 * handed, runs the test, and ends itself. It shows nothing and keeps
 * nothing; what it found is in the report file.
 */
class DriverTestService : Service() {

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val directory = intent?.getStringExtra(DIRECTORY).orEmpty()
        val library = intent?.getStringExtra(LIBRARY).orEmpty()
        val report = intent?.getStringExtra(REPORT).orEmpty()
        // One test in a process's life.
        if (report.isEmpty() || started) return START_NOT_STICKY
        started = true
        thread(name = "driver-selftest") {
            // A window the compositor takes frames from, as the game's surface is: the driver must make a swapchain
            // on it (selftest.cpp), or it draws and shows nothing. Frames presented to it are taken and dropped.
            var reader: ImageReader? = null
            var drain: HandlerThread? = null
            try {
                try {
                    reader = ImageReader.newInstance(256, 256, PixelFormat.RGBA_8888, 3)
                    drain = HandlerThread("driver-selftest-window").also { it.start() }
                    reader.setOnImageAvailableListener({ source ->
                        try {
                            source.acquireLatestImage()?.close()
                        } catch (_: Exception) {
                        }
                    }, Handler(drain.looper))
                } catch (_: Throwable) {
                    // No window: the swapchain is not tried, as before.
                    reader?.close()
                    reader = null
                }
                if (!NativeBridge.launcher(this)) {
                    File(report).writeText("result=fail:the runtime would not load (${NativeBridge.loadError()})\n")
                } else {
                    // A debug build's options.txt (MW2_TEST_REFUSE_DEVICE=1: a phone without descriptor indexing).
                    DebugOptions.apply(this)
                    NativeBridge.nativeSelectDriver(directory, library)
                    NativeBridge.nativeDriverSelfTest(report, reader?.surface)
                }
            } catch (error: Throwable) {
                try {
                    File(report).appendText("result=fail:${error.message ?: error.toString()}\n")
                } catch (_: Throwable) {
                }
            }
            SelfEnds.end(this, "the driver test was over")
        }
        return START_NOT_STICKY
    }

    companion object {
        const val PROCESS = ":drivertest"
        const val DIRECTORY = "directory"
        const val LIBRARY = "library"
        const val REPORT = "report"

        @Volatile
        private var started = false
    }
}
