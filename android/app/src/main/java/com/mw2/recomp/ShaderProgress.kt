package com.mw2.recomp

/**
 * What the shaders counter says: how many of the pipelines the warm-up was
 * given it has dealt with (runtime/gpu/vulkan/warmup_progress.h counts both
 * numbers the same way, and nativeStats hands them over as `queued` and
 * `completed`).
 *
 * The counter showed "Shaders: 712 / 703 (101%)" in a player's screenshot and
 * "shader 99%" at 60 frames a second for the rest of a run in others (Discord
 * C0137, aw-recomp#4 and #9): its two numbers did not count the same things.
 * The runtime counts them alike now; this holds the sum to what a player can
 * read whatever it is given, from an older runtime library or a count that
 * moved between the two reads:
 *
 *  - the done count is never above the total, so never over 100%;
 *  - 100% is shown when, and only when, the done count has reached the total
 *    (a total of 703 with 702 done is 99%, not a rounded 100);
 *  - a total of nothing is nothing to show, not 0% and not 100%;
 *  - the total can grow in a run (a level not been in before asks for its
 *    pipelines when entered) and the percentage goes down with it.
 */
object ShaderProgress {
    class Reading(val done: Int, val total: Int) {
        /** Whole percent, rounded down: 100 only when [complete]. */
        val percent: Int get() = (done * 100L / total).toInt()

        /** Everything the warm-up was given is dealt with: the one-line counter says nothing then. */
        val complete: Boolean get() = done >= total
    }

    /** The reading for [queued] given and [completed] dealt with, or null where nothing was given. */
    fun read(queued: Int, completed: Int): Reading? =
        if (queued <= 0) null else Reading(completed.coerceIn(0, queued), queued)
}
