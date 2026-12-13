package dev.ridersos.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.graphics.Typeface
import android.view.View

/**
 * Ride map, heading up: the GNSS track of this ride (metres from the first fix) drawn around
 * the rider's position, on a light city-block backdrop, with the speed in the corner. No map
 * tiles: that would need a map provider key; the track and position are the rider's own.
 */
class RideMapView(ctx: Context) : View(ctx) {
    private val d = ctx.resources.displayMetrics.density
    private val bg = Paint().apply { color = 0xFFE6ECF4.toInt() }
    private val block = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFFF9FBFD.toInt() }
    private val park = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFFCFE8D5.toInt() }
    private val road = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFFFFFFFF.toInt(); style = Paint.Style.STROKE; strokeWidth = 11 * d; strokeCap = Paint.Cap.ROUND; strokeJoin = Paint.Join.ROUND
    }
    private val trail = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Ui.PRIMARY; style = Paint.Style.STROKE; strokeWidth = 5 * d; strokeCap = Paint.Cap.ROUND; strokeJoin = Paint.Join.ROUND
    }
    private val dot = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Ui.PRIMARY }
    private val halo = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0x332563EB }
    private val white = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.WHITE }
    private val ring = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Ui.PRIMARY; style = Paint.Style.STROKE; strokeWidth = 3 * d }
    private val disc = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFFFFFFFF.toInt(); setShadowLayer(6 * d, 0f, 2 * d, 0x33000000) }
    private val big = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Ui.TEXT; textSize = 22 * d; typeface = Ui.BOLD; textAlign = Paint.Align.CENTER }
    private val small = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Ui.DIM; textSize = 9 * d; typeface = Ui.DISPLAY; letterSpacing = .06f; textAlign = Paint.Align.CENTER }
    private val note = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFF64748B.toInt(); textSize = 10 * d; textAlign = Paint.Align.RIGHT }
    private val compass = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Ui.RED }
    private val clip = Path()
    init { setLayerType(LAYER_TYPE_SOFTWARE, null) }

    override fun onDraw(c: Canvas) {
        val w = width.toFloat(); val h = height.toFloat(); val r = 18 * d
        clip.reset(); clip.addRoundRect(RectF(0f, 0f, w, h), r, r, Path.Direction.CW)
        c.save(); c.clipPath(clip)
        c.drawRect(0f, 0f, w, h, bg)
        val track = StateBus.trackCopy()
        val me = track.lastOrNull() ?: floatArrayOf(0f, 0f)
        val scale = 2.2f * d                      // px per metre
        val cx = w / 2; val cy = h * .58f
        // world -> screen: centre on the rider, rotate so the heading points up
        c.save()
        c.translate(cx, cy)
        c.rotate(-StateBus.bearing)
        // city blocks on a 60 m grid around the rider (fixed to the world, so they move past)
        val gx = Math.floor(me[0] / 60.0).toInt(); val gy = Math.floor(me[1] / 60.0).toInt()
        for (i in -4..4) for (j in -4..4) {
            val bx = (gx + i) * 60f - me[0]; val by = (gy + j) * 60f - me[1]
            val p = if (((gx + i) * 7 + (gy + j) * 13) % 9 == 0) park else block
            c.drawRoundRect(RectF((bx + 8) * scale, -(by + 52) * scale, (bx + 52) * scale, -(by + 8) * scale), 3 * d, 3 * d, p)
        }
        if (track.size > 1) {
            val path = Path()
            track.forEachIndexed { k, q ->
                val x = (q[0] - me[0]) * scale; val y = -(q[1] - me[1]) * scale
                if (k == 0) path.moveTo(x, y) else path.lineTo(x, y)
            }
            c.drawPath(path, road)
            c.drawPath(path, trail)
        }
        c.restore()
        // rider marker: arrow up
        c.drawCircle(cx, cy, 16 * d, halo)
        c.drawCircle(cx, cy, 10 * d, white)
        c.drawCircle(cx, cy, 8 * d, dot)
        val arrow = Path().apply { moveTo(cx, cy - 5 * d); lineTo(cx + 4 * d, cy + 4 * d); lineTo(cx, cy + 2 * d); lineTo(cx - 4 * d, cy + 4 * d); close() }
        c.drawPath(arrow, white)
        // compass (north)
        val nx = w - 22 * d; val ny = 22 * d
        c.drawCircle(nx, ny, 12 * d, disc)
        c.save(); c.rotate(-StateBus.bearing, nx, ny)
        c.drawPath(Path().apply { moveTo(nx, ny - 9 * d); lineTo(nx + 4 * d, ny); lineTo(nx - 4 * d, ny); close() }, compass)
        c.restore()
        // speed
        val sx = 40 * d; val sy = h - 40 * d
        c.drawCircle(sx, sy, 28 * d, disc); c.drawCircle(sx, sy, 28 * d, ring)
        val kmh = if (StateBus.linkUp) StateBus.kmh else StateBus.gpsSpeedKmh
        c.drawText("%.0f".format(kmh), sx, sy + 6 * d, big)
        c.drawText("KM/H", sx, sy + 17 * d, small)
        c.drawText(if (track.size > 1) "your ride track - heading up" else "waiting for GPS", w - 10 * d, h - 10 * d, note)
        c.restore()
        postInvalidateDelayed(200)
    }
}
