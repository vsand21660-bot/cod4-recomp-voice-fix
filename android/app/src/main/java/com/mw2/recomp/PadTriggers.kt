package com.mw2.recomp

import android.view.KeyEvent

/**
 * The two triggers of one controller, from both ways Android reports them.
 *
 * A pad with analog triggers sends them as axes (AXIS_LTRIGGER and
 * AXIS_RTRIGGER, or AXIS_BRAKE and AXIS_GAS), which GamepadInput.onMotion
 * reads. A pad whose L2 and R2 are plain switches, as the Retroid Pocket 5's
 * seem to be (bo1#1: the bumpers worked and the triggers did nothing), sends
 * KEYCODE_BUTTON_L2 and KEYCODE_BUTTON_R2 as keys and no axis at all. Both
 * count: a held key is a full trigger, and the value is the larger of the key
 * and the axis, so a pad that sends both is no worse off, and an axis report
 * that says 0 (any stick moving) does not let go of a key that is held.
 *
 * No Android in here beyond the key codes, so the rules are tested on their
 * own (PadTriggersTest).
 */
class PadTriggers {
    private val analog = IntArray(2)
    private val held = BooleanArray(2)

    /** The trigger's value of 0 to 255, the range the guest's pad state has. */
    fun value(side: Int): Int = if (held[side]) FULL else analog[side]

    /** An axis report: [fraction] of 0 to 1, as the pad sent it. */
    fun axis(side: Int, fraction: Float) {
        analog[side] = (fraction.coerceIn(0f, 1f) * FULL).toInt()
    }

    /** The key of the trigger went down or up. */
    fun key(side: Int, down: Boolean) {
        held[side] = down
    }

    /** Everything let go: the pad is gone, or its input is no longer taken. */
    fun release() {
        analog.fill(0)
        held.fill(false)
    }

    companion object {
        const val LEFT = 0
        const val RIGHT = 1

        /** A trigger pushed all the way. */
        const val FULL = 255

        /** Which trigger a key is, null for any other key. */
        fun sideOf(keyCode: Int): Int? = when (keyCode) {
            KeyEvent.KEYCODE_BUTTON_L2 -> LEFT
            KeyEvent.KEYCODE_BUTTON_R2 -> RIGHT
            else -> null
        }
    }
}
