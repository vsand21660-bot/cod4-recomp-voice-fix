package com.mw2.recomp

import android.content.Context

/**
 * The notices the runtime names instead of writing (android::Notice): a text
 * the runtime sends is shown as it is, in English; one of these keys is said
 * in the player's language, from the app's strings like the rest of the app.
 * The key is in the runtime's own source (runtime/gpu/vulkan/miss_budget.h,
 * kNotice) and NoticeKeysTest holds the two together.
 */
object NoticeKeys {
    /** A Mali's renderer is standing still for a level's pipelines, one after another. */
    const val PREPARING_GRAPHICS = "notice:preparing_graphics"

    /** The string a key names, or null for a text that is not one. */
    fun resource(said: String): Int? = when (said) {
        PREPARING_GRAPHICS -> R.string.notice_preparing_graphics
        else -> null
    }

    /** What the player reads: the key's string, or the runtime's text as it came. */
    fun text(context: Context, said: String): String =
        resource(said)?.let { context.getString(it) } ?: said
}
