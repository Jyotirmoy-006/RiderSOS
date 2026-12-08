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
    @Volatile var smsSent = 0
    @Volatile var smsLast = ""
    @Volatile var recording: String? = null
    @Volatile var riding = false
}

object UnitState {
    const val ARMED = 0
    const val OBSERVING = 1
    const val COUNTDOWN = 2
    const val DISPATCHED = 3
    const val RESOLVED = 4
    const val NOTICE = 5

    fun name(s: Int) = when (s) {
        ARMED -> "ARMED"
        OBSERVING -> "CHECKING"
        COUNTDOWN -> "CRASH DETECTED"
        DISPATCHED -> "HELP CALLED"
        RESOLVED -> "RESOLVED"
        NOTICE -> "BIKE DOWN (PARKED)"
        else -> "NOT CONNECTED"
    }

    fun color(s: Int) = when (s) {
        ARMED -> 0xFF2EC27E.toInt()
        OBSERVING -> 0xFFF5C211.toInt()
        COUNTDOWN, DISPATCHED -> 0xFFE5383B.toInt()
        RESOLVED -> 0xFF62A0EA.toInt()
        NOTICE -> 0xFFFF8C1A.toInt()
        else -> 0xFF8A8F98.toInt()
    }

    val detNames = arrayOf("calibrating", "riding", "checking", "down")
}
