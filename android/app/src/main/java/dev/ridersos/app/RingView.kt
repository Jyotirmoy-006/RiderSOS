package dev.ridersos.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.view.View

/** Countdown ring: the white arc is the time left before the unit calls for help. */
class RingView(ctx: Context) : View(ctx) {
    private val d = ctx.resources.displayMetrics.density
    var fraction = 1f
        set(v) { field = v.coerceIn(0f, 1f); invalidate() }
    var label = ""
        set(v) { field = v; invalidate() }
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFF7F0F0B.toInt() }
    private val track = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0x55FFFFFF; style = Paint.Style.STROKE; strokeWidth = 10 * d }
    private val arc = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFFFFFFFF.toInt(); style = Paint.Style.STROKE; strokeWidth = 10 * d; strokeCap = Paint.Cap.ROUND
    }
    private val txt = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFFFFFFFF.toInt(); typeface = Ui.DISPLAY; textAlign = Paint.Align.CENTER }

    override fun onDraw(c: Canvas) {
        val s = minOf(width, height).toFloat(); val cx = width / 2f; val cy = height / 2f; val r = s / 2 - 8 * d
        c.drawCircle(cx, cy, r, fill)
        c.drawCircle(cx, cy, r, track)
        c.drawArc(RectF(cx - r, cy - r, cx + r, cy + r), -90f, 360f * fraction, false, arc)
        txt.textSize = if (label.length > 2) r * .55f else r * .95f
        c.drawText(label, cx, cy + txt.textSize * .36f, txt)
    }
}
