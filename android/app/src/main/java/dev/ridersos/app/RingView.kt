package dev.ridersos.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.view.View

/** Countdown ring: the red arc is the time left before the unit calls for help. */
class RingView(ctx: Context) : View(ctx) {
    private val d = ctx.resources.displayMetrics.density
    var fraction = 1f
        set(v) { field = v.coerceIn(0f, 1f); invalidate() }
    var label = ""
        set(v) { field = v; invalidate() }
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFFFFFFFF.toInt(); setShadowLayer(14 * d, 0f, 4 * d, 0x22B91C1C) }
    private val track = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFFFEE2E2.toInt(); style = Paint.Style.STROKE; strokeWidth = 14 * d }
    private val arc = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Ui.RED; style = Paint.Style.STROKE; strokeWidth = 14 * d; strokeCap = Paint.Cap.ROUND
    }
    private val txt = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Ui.TEXT; typeface = Ui.BOLD; textAlign = Paint.Align.CENTER }

    init { setLayerType(LAYER_TYPE_SOFTWARE, null) }

    override fun onDraw(c: Canvas) {
        val s = minOf(width, height).toFloat(); val cx = width / 2f; val cy = height / 2f; val r = s / 2 - 16 * d
        c.drawCircle(cx, cy, r, fill)
        c.drawCircle(cx, cy, r, track)
        c.drawArc(RectF(cx - r, cy - r, cx + r, cy + r), -90f, 360f * fraction, false, arc)
        txt.color = if (label.length > 2) Ui.RED else Ui.TEXT
        txt.textSize = if (label.length > 2) r * .5f else r * .95f
        c.drawText(label, cx, cy + txt.textSize * .35f, txt)
    }
}
