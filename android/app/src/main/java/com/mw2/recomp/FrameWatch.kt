package com.mw2.recomp

/**
 * Whether a run's first frames are a picture.
 *
 * The frame counter rising says the driver presents; it does not say what.
 * A player's Snapdragon 8 Gen 2 ran Advanced Warfare at 58 frames a second
 * of coloured speckle on black, and others a black screen that never ended.
 * So until a driver has shown a picture on this phone the runtime looks at a
 * frame twice a second (runtime/gpu/vulkan/picture_probe.h) and this decides
 * over the looks:
 *
 *   GOOD   [GOOD_LOOKS] looks in a row were a picture, and no more than
 *          half of the looks judged were one colour. Final: the driver
 *          draws, nothing is looked at again in this run, and no later run
 *          on it is watched (GameActivity).
 *   NOISE  [NOISE_LOOKS] looks were judged, no run of pictures among them,
 *          and four in five were speckle.
 *   FLAT   [FLAT_LOOKS] looks were judged and every one was a single colour
 *          the game had drawn on.
 *   STOPPED  FLAT's looks from a title that has given no sign of life for
 *          [STOPPED_SECONDS] seconds or more, neither asked for a controller
 *          nor read a file (the runtime's title_pulse.h): its renderer's
 *          thread goes on presenting the black it was last told to draw. No
 *          driver mends that, so it is put to the player as the game's
 *          (GameActivity.showTitleStopped) and nothing is written against
 *          the driver.
 *
 * NOISE and FLAT are slow on purpose, and for either the app only asks the player
 * (GameActivity.showPictureWrong): a wrong switch in the middle of a game
 * would be worse than what it mends.
 *
 * What a look is ([kind]) was measured on 19,006 looks at 102 screen
 * recordings of the five games, the visual checks' 45 labelled ones among
 * them (tools/frame_watch_calibrate.py; docs/android.md has the table), and
 * FrameWatchTest runs the numbers of those looks through this class:
 *
 *  - Samples unlike all four neighbours are no sign of anything alone: play
 *    has up to 300 in a thousand, the player's screenshot 158. Speckle is
 *    [SPECKLE] of them or more, on a ground of one colour over [GROUND] of
 *    the frame or more (the screenshot: 587), of which at most one in
 *    [MOVED] is where it was half a second before -- stars, a menu's small
 *    print and a perforated wall stay. 12 looks of the 19,006 are that, six
 *    in a row at the most, and the worst twenty seconds anywhere hold 15%
 *    of them where the verdict wants 80%. Speckle that stands still is not
 *    told from a picture, and is not caught.
 *  - One colour counts when the frame had a draw in it: black that nothing
 *    was drawn on is not the driver's, and such a look is not judged at
 *    all. (Draws tell little more: Modern Warfare 3 on the Thor draws 51 to
 *    99 times a frame under its logos, its videos and the black between
 *    them, and 3,588 under a level's fade.) What keeps a healthy run clear
 *    is time: the longest stretch of one colour in any recording is 8
 *    seconds, where the verdict wants 60. A frame is one colour when
 *    [ONE_COLOUR] per thousand of it or more is the one colour, not only
 *    when every sample is: the runtime's strict test took a black frame with a
 *    few lit samples for a picture (C0138). The Thor's and the Flip 2's
 *    own starts, run through this, are still called a picture after 7 to
 *    9 looks judged.
 */
class FrameWatch {
    enum class Verdict { WATCHING, GOOD, NOISE, FLAT, STOPPED }

    /** What one look was. IDLE: one colour that nothing was drawn on, which says nothing. */
    enum class Kind { IDLE, FLAT, SPECKLE, PICTURE }

    var verdict = Verdict.WATCHING
        private set

    private var lastSerial = 0
    private var judged = 0
    private var flatLooks = 0
    private var speckleLooks = 0
    private var pictureRun = 0

    /**
     * One look, as NativeBridge.nativePictureProbe hands it over: [serial]
     * counts the frames looked at (the same serial twice is the same look,
     * and 0 is none yet); [quiet] is the seconds since the title last asked
     * for a controller or read a file. Returns the verdict so far.
     */
    fun look(serial: Int, flat: Boolean, isolated: Int, ground: Int, stable: Int, draws: Int, quiet: Int = 0): Verdict {
        if (verdict == Verdict.GOOD || serial <= 0 || serial == lastSerial) return verdict
        lastSerial = serial
        when (kind(flat, isolated, ground, stable, draws)) {
            Kind.IDLE -> return verdict
            Kind.FLAT -> { flatLooks++; pictureRun = 0 }
            Kind.SPECKLE -> { speckleLooks++; pictureRun = 0 }
            Kind.PICTURE -> pictureRun++
        }
        judged++
        verdict = when {
            // A run whose looks are mostly one colour has not shown a picture by six in a row.
            pictureRun >= GOOD_LOOKS && flatLooks * 2 <= judged -> Verdict.GOOD
            judged >= NOISE_LOOKS && speckleLooks * 5 >= judged * 4 -> Verdict.NOISE
            judged >= FLAT_LOOKS && flatLooks == judged -> if (quiet >= STOPPED_SECONDS) Verdict.STOPPED else Verdict.FLAT
            else -> Verdict.WATCHING
        }
        return verdict
    }

    /** How the looks so far went, for the log. */
    fun counts(): String = "$judged looks judged: $flatLooks one colour, $speckleLooks speckle"

    companion object {
        /** Three seconds of pictures. */
        const val GOOD_LOOKS = 6
        /** Twenty seconds of looks. */
        const val NOISE_LOOKS = 40
        /** A minute of looks. */
        const val FLAT_LOOKS = 120
        /**
         * Seconds without a sign of life from the title from which a minute of one colour is the
         * title's doing: half the minute. A title in play, in a menu or under a film asks for the
         * controllers every frame, and one that is loading reads its files.
         */
        const val STOPPED_SECONDS = 30
        /** Per thousand samples unlike all four neighbours. */
        const val SPECKLE = 80
        /** Per thousand samples of the frame's middle colour. */
        const val GROUND = 333
        /** Speckle moved when at most one sample in this many is isolated where it was, and the colour it was. */
        const val MOVED = 4
        /** Draws in a frame of one colour that make it the game's: any. */
        const val DRAWS = 1

        /**
         * Per thousand samples of the frame's middle colour from which a frame is one colour: all
         * but a speck of it. A black screen with a cursor, a spinner or a line of small print in
         * it is the game's black, not a picture (C0138: Black Ops III on a Mali-G57 drew 998 in a
         * thousand black with a handful of lit samples for six looks in a row, and those six were
         * called a picture).
         */
        const val ONE_COLOUR = 990

        /** Per thousand: [isolated], [ground], [stable] (picture_probe.h); [draws] the frame's. */
        fun kind(flat: Boolean, isolated: Int, ground: Int, stable: Int, draws: Int): Kind = when {
            flat || ground >= ONE_COLOUR -> if (draws >= DRAWS) Kind.FLAT else Kind.IDLE
            isolated >= SPECKLE && ground >= GROUND && stable * MOVED <= isolated -> Kind.SPECKLE
            else -> Kind.PICTURE
        }
    }
}

/** What to do when a run did not show the game, or died in the driver. */
object DriverFallback {
    /**
     * Which driver comes next: the best of [ranked] (DriverCatalog.ranked
     * for this phone, what has failed left out) that is not the one that
     * just failed and that [ready] says is on the phone; null where nothing
     * is left to try.
     */
    fun next(ranked: List<DriverCatalog.Choice>, failedId: String, ready: (DriverCatalog.Choice) -> Boolean): DriverCatalog.Choice? =
        ranked.firstOrNull { it.id != failedId && ready(it) }

    /**
     * How many runs in a row on a driver may end in a crash inside it, or
     * before the game's first picture, before the app does something about
     * it: one can be anything.
     */
    const val STRIKES = 2

    /** File names that are a graphics driver's, by how they begin: Qualcomm's, Mesa's, Arm's, a HAL's. */
    private val driverNames = listOf(
        "vulkan.", "libvulkan_", "libllvm-qgl", "libllvm-glnext", "libadreno", "libgsl.so", "libGLES_mali", "libmali",
    )

    /** Folders a driver the player or the app unpacked is loaded from. */
    private val driverFolders = listOf("/files/drivers/", "/driver_tmp/")

    private val frameLine = Regex("""#\d+\s.*""")

    /**
     * The file of one backtrace frame: a tombstone's ("#00 pc 00000000002b9140
     * /vendor/lib64/libllvm-qgl.so (...)"), or the runtime's fault report in
     * game.log ("#04 libllvm-qgl.so+0x2b9140", "#00 _ZN8platform...+0x54 (libaw.so)").
     */
    fun frameFile(frame: String): String {
        val parts = frame.trim().split(Regex("""\s+"""))
        if (parts.size >= 4 && parts[1] == "pc") return parts[3]
        val last = parts.last()
        if (parts.size >= 3 && last.startsWith("(") && last.endsWith(")")) return last.substring(1, last.length - 1)
        return parts.getOrNull(1)?.substringBefore("+0x").orEmpty()
    }

    /**
     * The graphics driver's file a crash was in, or null: one of the crashing
     * thread's innermost six frames is in a driver's file -- by its name, by
     * the folder the app unpacks drivers to, or [library], the selected
     * driver's file name ("" for the phone's own). [trace] is Tombstone.read's
     * text or a fault report's backtrace from game.log; the signal handler's
     * own frames, up to the kernel's return from it, are not counted.
     */
    fun driverLibraryOf(trace: String, library: String): String? {
        val frames = trace.lineSequence().mapNotNull { frameLine.find(it)?.value }.toList()
        val handler = frames.take(12).indexOfFirst { it.contains("__kernel_rt_sigreturn") }
        return frames.drop(handler + 1).take(6).map(::frameFile).firstOrNull { file ->
            val name = file.substringAfterLast('/')
            driverNames.any { name.startsWith(it) } || driverFolders.any { file.contains(it) } ||
                (library.isNotEmpty() && name == library)
        }?.substringAfterLast('/')
    }
}
