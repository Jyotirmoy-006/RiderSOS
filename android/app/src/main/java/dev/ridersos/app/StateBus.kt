package dev.ridersos.app

/**
 * Process-wide state shared by the ride service and the screens. The screens poll it a few
 * times per second; the service is the only writer.
 */
object StateBus {
    // unit side (from "U" lines)
    @Volatile var unitState = -1            // see UnitState
    @Volatile var remaining = 0f
    @Volatile var severity = 0
    @Volatile var kind = 0
    @Volatile var incident = 0
    @Volatile var tilt = 0f
    @Volatile var g = 0f
    @Volatile var kmh = 0f
    @Volatile var detState = 0
    @Volatile var headline = ""
    @Volatile var lastUnitMsgMs = 0L

    // phone side
    @Volatile var linkUp = false
    @Volatile var linkError: String? = null
    @Volatile var rateHz = 0f
    @Volatile var gpsAcc = -1f
    @Volatile var gpsSpeedKmh = 0f
    @Volatile var smsSent = 0               // recipients the mobile network accepted a message for
    @Volatile var smsFailed = 0             // recipients that failed (no permission, no signal, rejected, no answer)
    @Volatile var smsTotal = 0              // recipients of the last emergency message
    @Volatile var smsLast = ""
    @Volatile var recording: String? = null
    @Volatile var riding = false

    // ride track for the map: metres east / north of the first fix of the ride
    private val track = ArrayList<FloatArray>()
    private var lat0 = 0.0
    private var lon0 = 0.0
    @Volatile var bearing = 0f              // degrees, direction of travel
    @Volatile var hasFix = false

    fun resetTrack() = synchronized(track) { track.clear(); hasFix = false }

    fun addFix(lat: Double, lon: Double, bearingDeg: Float?) = synchronized(track) {
        if (!hasFix) { lat0 = lat; lon0 = lon; hasFix = true }
        val x = ((lon - lon0) * 111320.0 * Math.cos(Math.toRadians(lat0))).toFloat()
        val y = ((lat - lat0) * 110540.0).toFloat()
        val last = track.lastOrNull()
        if (last == null || Math.hypot((x - last[0]).toDouble(), (y - last[1]).toDouble()) > 1.5) {
            if (last != null && bearingDeg == null) bearing = Math.toDegrees(Math.atan2((x - last[0]).toDouble(), (y - last[1]).toDouble())).toFloat()
            track.add(floatArrayOf(x, y))
            if (track.size > 3000) track.removeAt(0)
        }
        if (bearingDeg != null) bearing = bearingDeg
    }

    fun trackCopy(): List<FloatArray> = synchronized(track) { ArrayList(track) }
}

object UnitState {
    const val ARMED = 0
    const val OBSERVING = 1
    const val COUNTDOWN = 2
    const val DISPATCHED = 3
    const val RESOLVED = 4
    const val NOTICE = 5

    fun name(s: Int) = when (s) {
        ARMED -> "Protected"
        OBSERVING -> "Checking"
        COUNTDOWN -> "Crash detected"
        DISPATCHED -> "Help called"
        RESOLVED -> "Resolved"
        NOTICE -> "Bike down (parked)"
        else -> "Not connected"
    }

    fun color(s: Int) = when (s) {
        ARMED -> 0xFF15803D.toInt()
        OBSERVING -> 0xFFB45309.toInt()
        COUNTDOWN, DISPATCHED -> 0xFFDC2626.toInt()
        RESOLVED -> 0xFF2563EB.toInt()
        NOTICE -> 0xFFC2410C.toInt()
        else -> 0xFF64748B.toInt()
    }

    val detNames = arrayOf("calibrating", "riding", "checking", "down")
}
