package dev.ridersos.app

import android.content.Context
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.TextView

/** Tiny view helpers so the screens can be built in code (no layout XML, no AndroidX). */
object Ui {
    const val BG = 0xFF0E1116.toInt()
    const val CARD = 0xFF181C24.toInt()
    const val LINE = 0xFF2A303C.toInt()
    const val TEXT = 0xFFE8EAED.toInt()
    const val DIM = 0xFF9AA0A6.toInt()
    const val RED = 0xFFE5383B.toInt()
    const val GREEN = 0xFF2EC27E.toInt()

    fun dp(ctx: Context, v: Int) = (v * ctx.resources.displayMetrics.density).toInt()

    fun bg(color: Int, radiusDp: Int, ctx: Context, stroke: Int = 0) = GradientDrawable().apply {
        setColor(color)
        cornerRadius = dp(ctx, radiusDp).toFloat()
        if (stroke != 0) setStroke(dp(ctx, 1), stroke)
    }

    fun text(ctx: Context, s: String, sizeSp: Float = 15f, color: Int = TEXT, bold: Boolean = false) =
        TextView(ctx).apply {
            text = s
            textSize = sizeSp
            setTextColor(color)
            if (bold) typeface = Typeface.DEFAULT_BOLD
        }

    fun card(ctx: Context): LinearLayout = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        background = bg(CARD, 14, ctx, LINE)
        val p = dp(ctx, 16)
        setPadding(p, p, p, p)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, 12) }
    }

    fun button(ctx: Context, label: String, color: Int, onClick: (View) -> Unit) = Button(ctx).apply {
        text = label
        textSize = 17f
        isAllCaps = false
        setTextColor(0xFFFFFFFF.toInt())
        typeface = Typeface.DEFAULT_BOLD
        background = bg(color, 12, ctx)
        minHeight = dp(ctx, 56)
        setOnClickListener(onClick)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, 10) }
    }

    fun field(ctx: Context, hint: String, value: String, type: Int = InputType.TYPE_CLASS_TEXT) = EditText(ctx).apply {
        this.hint = hint
        setText(value)
        inputType = type
        setTextColor(TEXT)
        setHintTextColor(DIM)
        textSize = 15f
        background = bg(0xFF11151C.toInt(), 10, ctx, LINE)
        val p = dp(ctx, 12)
        setPadding(p, p, p, p)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, 8) }
    }

    fun label(ctx: Context, s: String) = text(ctx, s, 12f, DIM).apply {
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, 10) }
    }

    fun centered(v: TextView) = v.apply { gravity = Gravity.CENTER }
}
