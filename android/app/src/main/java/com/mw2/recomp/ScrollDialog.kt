package com.mw2.recomp

import android.graphics.Typeface
import android.util.TypedValue
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.appcompat.app.AlertDialog
import androidx.core.content.ContextCompat

/**
 * A dialog whose text and buttons scroll together. The system dialog's own button bar does not scroll: at the
 * largest font in landscape three buttons stack and two are cut off (the K56 at font scale 2.0, 3 December
 * 2026), which for a screen whose way on is a button is no screen. Used by the first-screen check
 * (MainActivity.showGraphicsScreen) and by the build tools' help (BuildActivity.showToolsDialog), whose
 * labels are long.
 */
object ScrollDialog {

    /** One button: [dismisses] closes the dialog before [run]; one that does not leaves it up (sharing a log, opening Settings). */
    class Action(val label: Int, val bold: Boolean = false, val dismisses: Boolean = true, val run: () -> Unit = {})

    fun show(activity: android.app.Activity, title: Int, message: CharSequence, actions: List<Action>, onDismiss: () -> Unit = {}): AlertDialog {
        val builder = AlertDialog.Builder(activity).setTitle(title)
        val context = builder.context
        val density = activity.resources.displayMetrics.density
        fun dp(value: Int) = (value * density).toInt()
        val column = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(24), dp(8), dp(24), dp(8))
        }
        val colour = TypedValue().also { context.theme.resolveAttribute(android.R.attr.textColorPrimary, it, true) }
        column.addView(
            TextView(context).apply {
                text = message
                textSize = 16f
                // The theme gives the colour itself (resourceId 0) or a state list by id.
                if (colour.resourceId != 0) setTextColor(ContextCompat.getColorStateList(context, colour.resourceId)) else setTextColor(colour.data)
                setPadding(0, 0, 0, dp(12))
            },
        )
        lateinit var dialog: AlertDialog
        for (action in actions) {
            val button = Button(context, null, androidx.appcompat.R.attr.borderlessButtonStyle).apply {
                setText(action.label)
                if (action.bold) setTypeface(typeface, Typeface.BOLD)
                setOnClickListener {
                    if (action.dismisses) dialog.dismiss()
                    action.run()
                }
            }
            column.addView(button, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT))
        }
        val scroll = ScrollView(context)
        scroll.addView(column)
        dialog = builder.setView(scroll).setOnDismissListener { onDismiss() }.show()
        return dialog
    }
}
