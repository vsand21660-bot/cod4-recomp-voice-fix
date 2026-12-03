package com.mw2.recomp

import android.content.Context
import android.os.Build

/**
 * The renderer's required features, checked on the phone's own graphics
 * driver when the app first opens, before the disc step.
 *
 * Seven or more players with a Mali-G52 or G76 (no descriptor indexing: the
 * log says `refused: it lacks descriptor indexing`) copied an 8.7 GB disc
 * image and built the game code before the app told them that the phone
 * cannot run the game (Discord C0226, C0208, C0213, C0215; aw#25, bo3#5,
 * mw3#44). The driver self-test (DriverSelfTest, selftest.cpp) already finds
 * that out in a few seconds: `vk::pipeline::CreateDevice` refuses a device
 * that lacks a required feature and names it, and the test's result line says
 * "this graphics chip or its driver lacks <feature>, which the renderer
 * needs". The launcher ran that test, but its answer went to a dialog behind
 * the guided setup.
 *
 * The screen is shown when, and only when:
 *  - no bundled or catalogue driver applies to the chip (DriverCatalog.ranked
 *    with the app's own choice only: Turnip on an Adreno 6xx or 7xx brings
 *    the descriptor indexing a 2019 stock driver lacks, so those phones never
 *    get it); and
 *  - the test of the phone's own driver gave a verdict, and it is a failure on
 *    a REQUIRED feature ([missingRequired]).
 * Not for a feature the renderer can do without (it falls back: BC textures
 * decoded, render passes for dynamic rendering, a smaller texture set), not
 * for a frame that came out wrong, and not for a test that said nothing of the
 * driver: its process ended from outside (the low-memory killer), never began,
 * timed out or could not be started. Those reasons never begin with "lacks":
 * the test's process writes that line only after the driver has answered, and
 * DriverSelfTest.parse turns every end without a result line into a "crashed",
 * "hung", "ended" or "did not start" reason (and, on selftest-no-verdict,
 * into a result with `verdict` false). The screen has Continue anyway: a wrong
 * verdict hard-blocks nothing.
 */
object GraphicsPreflight {

    /** The checks at one key that may give no verdict before the app stops asking at every start. */
    const val MAX_TRIES = 2

    /** The renderer's missing feature, and the phone's chip and driver as the screen names them. */
    data class Found(val missing: String, val chip: String, val driver: String) {
        /** For Prefs.graphicsCheckFound: one line, tab-separated (none of the three holds a tab or a newline). */
        fun encode(): String = listOf(missing, chip, driver).joinToString("\t") { it.replace('\t', ' ').replace('\n', ' ') }

        companion object {
            fun decode(text: String): Found? {
                val parts = text.split('\t')
                return if (parts.size == 3 && parts[0].isNotEmpty()) Found(parts[0], parts[1], parts[2]) else null
            }
        }
    }

    sealed class Decision {
        /** No screen: the phone can run the game as far as this check knows, or it does not know. */
        object None : Decision()

        /** The phone's own driver lacks a required feature and no other driver applies: [found] is told to the player. */
        class Screen(val found: Found) : Decision()
    }

    /** How the native renderer words a refusal: `"this graphics chip or its driver lacks %s, which the renderer needs"` (selftest.cpp, MakeDevice stage). */
    private const val LACKS = "this graphics chip or its driver lacks "
    private const val NEEDS = ", which the renderer needs"

    /**
     * The required feature a failed test's [reason] says the device lacks ("descriptor indexing", "Vulkan 1.1",
     * "room for every texture in one set"...: vk::pipeline::CreateDevice's list), or null where the reason is
     * about anything else.
     */
    fun missingRequired(reason: String): String? {
        if (!reason.startsWith(LACKS) || !reason.endsWith(NEEDS)) return null
        return reason.substring(LACKS.length, reason.length - NEEDS.length).trim().ifEmpty { null }
    }

    /** Whether the app has a driver of its own choosing for this chip and Android version: the catalogue's `auto` entries, the bundled Turnip among them. */
    fun catalogueApplies(catalog: DriverCatalog, gpu: Gpu, sdk: Int, game: String, glText: String): Boolean =
        catalog.ranked(gpu, sdk, game, glText, emptySet()).any { it.entry != null }

    /**
     * The decision. [own] is the result of the test of the phone's own driver, null where it was not made
     * because a catalogue driver applies ([catalogueApplies]); [glText] is what DeviceInfo.gpu says, the
     * chip's name where the test never got as far as naming the device.
     */
    fun decide(own: DriverSelfTest.Result?, catalogueApplies: Boolean, glText: String): Decision {
        if (catalogueApplies || own == null || own.passed) return Decision.None
        val missing = missingRequired(own.reason) ?: return Decision.None
        return Decision.Screen(Found(missing, chipOf(own, glText), driverOf(own, glText)))
    }

    /** "Mali-G52 MC2": the Vulkan device's name, else the OpenGL ES line's first part. */
    internal fun chipOf(own: DriverSelfTest.Result, glText: String): String =
        own.device.ifEmpty { glText.substringBefore(", OpenGL").trim() }.ifEmpty { "unknown" }

    /**
     * "Mali-G52 MC2 v1.r26p0, Vulkan 1.1.131": the Vulkan driver's own account without the build hash that follows its
     * version (the full line is in the log), else the OpenGL ES line cut short. A long line is three lines of a
     * landscape dialog, and the facts that matter are under them.
     */
    internal fun driverOf(own: DriverSelfTest.Result, glText: String): String {
        val info = own.driverInfo.substringBefore('-').substringBefore(" (").trim()
        val name = listOf(own.driverName, info).filter { it.isNotEmpty() }.joinToString(" ")
        val vulkan = if (own.api.isEmpty()) "" else "Vulkan ${own.api}"
        val text = listOf(name, vulkan).filter { it.isNotEmpty() }.joinToString(", ")
        val gl = glText.substringAfter(", OpenGL", "").let { if (it.isEmpty()) glText else "OpenGL$it" }.substringBefore(';').substringBefore('-').trim()
        return text.ifEmpty { gl }.ifEmpty { "unknown" }
    }

    /** What the check was made for: the app's build, the catalogue's version, the system's build and the chip (as DriverAuto's choice is). */
    fun key(catalogVersion: Int, fingerprint: String, glText: String): String =
        "${BuildConfig.VERSION_CODE}/${BuildConfig.BUILD_SHA}/$catalogVersion/$fingerprint/${glText.hashCode()}"

    /**
     * The decision already made for this phone, or null where the check is still to be made: it is made once for
     * a [key], and again at the next start only for a test that gave no verdict, [MAX_TRIES] times.
     */
    fun known(prefs: Prefs, key: String): Decision? {
        if (prefs.graphicsCheckKey != key) return null
        return Found.decode(prefs.graphicsCheckFound)?.let { Decision.Screen(it) } ?: Decision.None
    }

    /** Whether the player already took Continue anyway at [key]. */
    fun continued(prefs: Prefs, key: String): Boolean = prefs.graphicsCheckContinued == key

    /** Whether the player took Continue anyway at the key the check last settled at (no GL or catalogue read: for the main thread). */
    fun continuedAtLastCheck(prefs: Prefs): Boolean = prefs.graphicsCheckContinued.isNotEmpty() && prefs.graphicsCheckContinued == prefs.graphicsCheckKey

    /**
     * Whether the driver gate's dialog (MainActivity.gateOnDriver, a failed self-test of the driver in use) is left out:
     * the failure is a required feature missing, which the first screen already told the player, and they chose
     * Continue anyway. A wrong frame or any other failure still gets its dialog.
     */
    fun gateSpared(whyFailed: String, continued: Boolean): Boolean = continued && missingRequired(whyFailed) != null

    private fun tries(prefs: Prefs, key: String): Int {
        val (at, count) = prefs.graphicsCheckTried.split('\t').let { it.getOrElse(0) { "" } to it.getOrElse(1) { "0" } }
        return if (at == key) count.toIntOrNull() ?: 0 else 0
    }

    /**
     * Makes the check and writes down what it found: the test of the phone's own driver (not made where a
     * catalogue driver applies), and the verdict in the log. Blocks for a few seconds and at most for
     * DriverSelfTest's timeout; not for the main thread.
     */
    fun check(context: Context, prefs: Prefs): Decision {
        val app = context.applicationContext
        val catalog = DriverAuto.catalog(app)
        val text = DriverAuto.gpuText(app)
        val gpu = Gpu.parse(text)
        val key = key(catalog.version, Build.FINGERPRINT, text)
        val applies = catalogueApplies(catalog, gpu, Build.VERSION.SDK_INT, DriverCatalog.game, text)
        if (applies) {
            DriverAuto.log(app, "first-screen check: a bundled or catalogue driver applies to ${gpu.name.ifEmpty { "this chip" }}; the phone's own is not asked")
            settle(prefs, key, Decision.None)
            return Decision.None
        }
        // The same test, run and written down as the driver choice's (DriverAuto.test).
        val result = DriverAuto.test(app, prefs, null, DriverCatalog.SYSTEM)
        val decision = decide(result, applies, text)
        when {
            decision is Decision.Screen -> {
                DriverAuto.log(
                    app,
                    "first-screen check: UNSUPPORTED: the renderer needs ${decision.found.missing} and the phone's own driver lacks it " +
                        "(${decision.found.chip}; ${decision.found.driver}); no bundled or catalogue driver applies; the player is told, with Continue anyway",
                )
                settle(prefs, key, decision)
            }
            result.passed -> {
                DriverAuto.log(app, "first-screen check: the phone's own driver has every feature the renderer needs")
                settle(prefs, key, Decision.None)
            }
            else -> {
                // A frame that came out wrong, or a test that said nothing of the driver: no screen. The driver choice
                // (DriverAuto.run) deals with the first; the second is asked again at the next start, MAX_TRIES times
                // (a test that could not be started, the app being out of sight, is not a try).
                val notStarted = result.reason.startsWith(DriverSelfTest.NOT_STARTED)
                val tried = tries(prefs, key) + if (notStarted) 0 else 1
                prefs.graphicsCheckTried = "$key\t$tried"
                DriverAuto.log(
                    app,
                    "first-screen check: no verdict on a missing feature (${result.reason}); no screen" +
                        if (tried >= MAX_TRIES) "; not asked again" else "; asked again at the next start",
                )
                if (tried >= MAX_TRIES) settle(prefs, key, Decision.None)
            }
        }
        return decision
    }

    private fun settle(prefs: Prefs, key: String, decision: Decision) {
        prefs.graphicsCheckFound = (decision as? Decision.Screen)?.found?.encode().orEmpty()
        prefs.graphicsCheckKey = key
    }

    /** The key for this phone now (reads the catalogue and the OpenGL ES line: not for the main thread's every frame). */
    fun currentKey(context: Context): String {
        val app = context.applicationContext
        return key(DriverAuto.catalog(app).version, Build.FINGERPRINT, DriverAuto.gpuText(app))
    }
}
