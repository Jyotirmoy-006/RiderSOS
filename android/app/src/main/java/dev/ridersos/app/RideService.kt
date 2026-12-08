package dev.ridersos.app

import android.Manifest
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.media.AudioAttributes
import android.media.Ringtone
import android.media.RingtoneManager
import android.os.Build
import android.os.Bundle
import android.os.IBinder
import android.os.Looper
import android.os.PowerManager
import android.os.SystemClock
import android.os.VibrationEffect
import android.os.Vibrator
import android.os.VibratorManager
import android.telephony.SmsManager
import java.io.BufferedWriter
import java.io.File
import java.io.FileWriter
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * The phone's job during a ride: be the crash-call unit's sensor head (IMU + GNSS), its
 * alarm (sound, vibration, full-screen countdown) and its cellular modem (SMS).
 * All crash decisions are made on the QNX unit, never here.
 */
class RideService : Service(), SensorEventListener, LocationListener, UnitLink.Listener {

    companion object {
        const val ACTION_START = "dev.ridersos.START"
        const val ACTION_STOP = "dev.ridersos.STOP"
        const val ACTION_OK = "dev.ridersos.OK"
        const val ACTION_SOS = "dev.ridersos.SOS"
        const val ACTION_SMS_SENT = "dev.ridersos.SMS_SENT"
        private const val CH_RIDE = "ride"
        private const val CH_ALARM = "alarm"
        private const val NOTIF_RIDE = 1
        private const val NOTIF_ALARM = 2

        fun send(ctx: Context, action: String) {
            val i = Intent(ctx, RideService::class.java).setAction(action)
            if (action == ACTION_START) ctx.startForegroundService(i) else ctx.startService(i)
        }
    }

    private lateinit var sm: SensorManager
    private lateinit var prefs: Prefs
    private var link: UnitLink? = null
    private var wake: PowerManager.WakeLock? = null
    private val gyro = FloatArray(3)
    private var rec: BufferedWriter? = null
    private var nSamples = 0
    private var rateT0 = 0L
    private var lastState = -1
    private var ringtone: Ringtone? = null
    private var vibrating = false
    private var lastSmsSeq = -1L
    private val sb = StringBuilder(96)

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        sm = getSystemService(SENSOR_SERVICE) as SensorManager
        prefs = Prefs(this)
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel(CH_RIDE, "Ride", NotificationManager.IMPORTANCE_LOW))
        val alarm = NotificationChannel(CH_ALARM, "Crash alarm", NotificationManager.IMPORTANCE_HIGH)
        alarm.setBypassDnd(true)
        alarm.lockscreenVisibility = Notification.VISIBILITY_PUBLIC
        nm.createNotificationChannel(alarm)
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_START -> startRide()
            ACTION_STOP -> { stopRide(); stopSelf() }
            ACTION_OK -> link?.send("C")
            ACTION_SOS -> link?.send("X")
        }
        return START_STICKY
    }

    private fun rideNotification(text: String): Notification {
        val open = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        return Notification.Builder(this, CH_RIDE)
            .setSmallIcon(R.drawable.ic_launcher)
            .setContentTitle("RiderSOS is protecting this ride")
            .setContentText(text)
            .setOngoing(true)
            .setContentIntent(open)
            .build()
    }

    private fun startRide() {
        if (StateBus.riding) return
        val n = rideNotification("Connecting to the crash-call unit ...")
        if (Build.VERSION.SDK_INT >= 29) startForeground(NOTIF_RIDE, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION)
        else startForeground(NOTIF_RIDE, n)
        StateBus.riding = true
        StateBus.resetTrack()
        val pm = getSystemService(POWER_SERVICE) as PowerManager
        wake = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "ridersos:ride").apply { acquire(12 * 3600 * 1000L) }

        sm.getDefaultSensor(Sensor.TYPE_ACCELEROMETER)?.let { sm.registerListener(this, it, SensorManager.SENSOR_DELAY_FASTEST) }
        sm.getDefaultSensor(Sensor.TYPE_GYROSCOPE)?.let { sm.registerListener(this, it, SensorManager.SENSOR_DELAY_FASTEST) }
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED) {
            val lm = getSystemService(LOCATION_SERVICE) as LocationManager
            try {
                lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 1000L, 0f, this, Looper.getMainLooper())
            } catch (_: Exception) {}
        }
        if (prefs.record) openRecording()
        val (h, p) = prefs.hostPort()
        link = UnitLink(h, p, this).also { it.start() }
        rateT0 = SystemClock.elapsedRealtime()
    }

    private fun stopRide() {
        StateBus.riding = false
        sm.unregisterListener(this)
        try { (getSystemService(LOCATION_SERVICE) as LocationManager).removeUpdates(this) } catch (_: Exception) {}
        link?.stop()
        link = null
        StateBus.linkUp = false
        StateBus.unitState = -1
        stopAlarm()
        try { rec?.close() } catch (_: Exception) {}
        rec = null
        StateBus.recording = null
        wake?.let { if (it.isHeld) it.release() }
        wake = null
        stopForeground(STOP_FOREGROUND_REMOVE)
    }

    override fun onDestroy() {
        if (StateBus.riding) stopRide()
        super.onDestroy()
    }

    private fun openRecording() {
        val dir = getExternalFilesDir("rides") ?: filesDir
        val name = "ride-" + SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(Date()) + ".rsl"
        val f = File(dir, name)
        rec = BufferedWriter(FileWriter(f), 1 shl 16)
        StateBus.recording = f.absolutePath
    }

    // ---------------------------------------------------------------- sensors
    override fun onSensorChanged(e: SensorEvent) {
        when (e.sensor.type) {
            Sensor.TYPE_GYROSCOPE -> { gyro[0] = e.values[0]; gyro[1] = e.values[1]; gyro[2] = e.values[2] }
            Sensor.TYPE_ACCELEROMETER -> {
                sb.setLength(0)
                sb.append("S ").append(e.timestamp)
                for (i in 0..2) sb.append(' ').append(fmt(e.values[i]))
                for (i in 0..2) sb.append(' ').append(fmt(gyro[i]))
                val line = sb.toString()
                link?.send(line)
                rec?.let { try { it.write(line); it.newLine() } catch (_: Exception) {} }
                nSamples++
                val now = SystemClock.elapsedRealtime()
                if (now - rateT0 >= 1000) {
                    StateBus.rateHz = nSamples * 1000f / (now - rateT0)
                    nSamples = 0
                    rateT0 = now
                }
            }
        }
    }

    private fun fmt(v: Float): String {
        // 4 decimals without the cost of String.format at 400 Hz
        val r = Math.round(v * 10000.0)
        val neg = r < 0
        val a = if (neg) -r else r
        val s = StringBuilder(12)
        if (neg) s.append('-')
        s.append(a / 10000).append('.')
        val f = (a % 10000).toString()
        for (i in f.length until 4) s.append('0')
        s.append(f)
        return s.toString()
    }

    override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) {}

    override fun onLocationChanged(l: Location) {
        val ns = l.elapsedRealtimeNanos
        val sp = if (l.hasSpeed()) l.speed else 0f
        val acc = if (l.hasAccuracy()) l.accuracy else 999f
        val line = String.format(Locale.US, "G %d %.6f %.6f %.2f %.1f %d", ns, l.latitude, l.longitude, sp, acc, 1)
        link?.send(line)
        rec?.let { try { it.write(line); it.newLine() } catch (_: Exception) {} }
        StateBus.gpsAcc = acc
        StateBus.gpsSpeedKmh = sp * 3.6f
        StateBus.addFix(l.latitude, l.longitude, if (l.hasBearing() && sp > 1.5f) l.bearing else null)
    }

    @Deprecated("needed below API 29")
    override fun onStatusChanged(provider: String?, status: Int, extras: Bundle?) {}
    override fun onProviderEnabled(provider: String) {}
    override fun onProviderDisabled(provider: String) {}

    // ---------------------------------------------------------------- unit link
    override fun onConnected() {
        StateBus.linkUp = true
        StateBus.linkError = null
        link?.send("H phone ${Build.MANUFACTURER} ${Build.MODEL}".take(46))
        link?.send(prefs.profileLine())
        notifyRide("Connected - crash detection armed on the unit")
    }

    override fun onDisconnected(error: String?) {
        StateBus.linkUp = false
        StateBus.linkError = error
        if (StateBus.riding) notifyRide("Unit not reachable - retrying (${error ?: "closed"})")
    }

    override fun onLine(line: String) {
        when (line[0]) {
            'U' -> onUnitState(line)
            'D' -> onDispatch(line)
        }
    }

    private fun onUnitState(line: String) {
        val bar = line.indexOf('|')
        val head = if (bar > 0) line.substring(2, bar) else line.substring(2)
        val f = head.trim().split(' ')
        if (f.size < 10) return
        val st = f[0].toIntOrNull() ?: return
        StateBus.unitState = st
        StateBus.remaining = f[1].toFloatOrNull() ?: 0f
        StateBus.severity = f[2].toIntOrNull() ?: 0
        StateBus.kind = f[3].toIntOrNull() ?: 0
        StateBus.incident = f[4].toIntOrNull() ?: 0
        StateBus.tilt = f[5].toFloatOrNull() ?: 0f
        StateBus.g = f[6].toFloatOrNull() ?: 0f
        StateBus.kmh = f[7].toFloatOrNull() ?: 0f
        StateBus.detState = f[8].toIntOrNull() ?: 0
        StateBus.headline = if (bar > 0) line.substring(bar + 1) else ""
        StateBus.lastUnitMsgMs = SystemClock.elapsedRealtime()
        if (st != lastState) {
            when (st) {
                UnitState.COUNTDOWN -> startAlarm()
                UnitState.DISPATCHED -> { if (lastState != UnitState.COUNTDOWN) startAlarm() }
                UnitState.NOTICE -> notifyNotice()
                else -> stopAlarm()
            }
            lastState = st
        }
    }

    /** "D seq|numbers|text": the unit asks its modem (this phone) to send an SMS. */
    private fun onDispatch(line: String) {
        val p = line.substring(2).split('|', limit = 3)
        if (p.size < 3) return
        val seq = p[0].trim().toLongOrNull() ?: return
        if (seq == lastSmsSeq) return
        lastSmsSeq = seq
        val nums = p[1].split(',').map { it.trim() }.filter { it.length >= 5 }
        StateBus.smsLast = p[2]
        val job = SmsJob(seq, nums.size)
        synchronized(smsJobs) { smsJobs[seq] = job }
        if (nums.isEmpty() || checkSelfPermission(Manifest.permission.SEND_SMS) != PackageManager.PERMISSION_GRANTED) {
            // nothing can be sent: say so, do not pretend
            job.fail = nums.size
            finishSms(job)
            return
        }
        registerSmsReceiver()
        val smsm: SmsManager? = if (Build.VERSION.SDK_INT >= 31) getSystemService(SmsManager::class.java)
                                else @Suppress("DEPRECATION") SmsManager.getDefault()
        for (n in nums) {
            try {
                val parts = smsm!!.divideMessage(p[2])
                val pi = PendingIntent.getBroadcast(this, smsReq++,
                    Intent(ACTION_SMS_SENT).setPackage(packageName).putExtra("seq", seq).putExtra("num", n),
                    PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
                synchronized(job) { job.left[n] = parts.size }
                smsm.sendMultipartTextMessage(n, null, parts, ArrayList<PendingIntent>(parts.map { pi }), null)
            } catch (_: Exception) {
                synchronized(job) { job.left.remove(n); job.fail++ }
            }
        }
        synchronized(job) { if (job.ok + job.fail >= job.total) finishSms(job) }
        // a modem that never answers must not leave the unit waiting forever
        android.os.Handler(android.os.Looper.getMainLooper()).postDelayed({
            synchronized(job) { if (!job.done) { job.fail += job.total - job.ok - job.fail; finishSms(job) } }
        }, 25000)
    }

    /** one emergency message: how many recipients the radio really accepted, how many failed */
    private class SmsJob(val seq: Long, val total: Int) {
        var ok = 0
        var fail = 0
        var done = false
        val left = HashMap<String, Int>()      // recipient -> message parts still waiting for a result
        val bad = HashSet<String>()
    }
    private val smsJobs = HashMap<Long, SmsJob>()
    private var smsReq = 100
    private var smsReceiverUp = false

    private fun registerSmsReceiver() {
        if (smsReceiverUp) return
        smsReceiverUp = true
        val r = object : android.content.BroadcastReceiver() {
            override fun onReceive(c: android.content.Context, i: Intent) {
                val seq = i.getLongExtra("seq", -1)
                val num = i.getStringExtra("num") ?: return
                val job = synchronized(smsJobs) { smsJobs[seq] } ?: return
                synchronized(job) {
                    if (job.done) return
                    if (resultCode != android.app.Activity.RESULT_OK) job.bad.add(num)
                    val left = (job.left[num] ?: return) - 1
                    job.left[num] = left
                    if (left == 0) {
                        if (job.bad.contains(num)) job.fail++ else job.ok++
                        if (job.ok + job.fail >= job.total) finishSms(job)
                    }
                }
            }
        }
        val f = android.content.IntentFilter(ACTION_SMS_SENT)
        if (Build.VERSION.SDK_INT >= 33) applicationContext.registerReceiver(r, f, android.content.Context.RECEIVER_NOT_EXPORTED)
        else applicationContext.registerReceiver(r, f)
    }

    /** final report to the unit: "R seq ok fail total". ok = accepted by the mobile network (not a delivery receipt) */
    private fun finishSms(job: SmsJob) {
        if (job.done) return
        job.done = true
        StateBus.smsSent += job.ok
        StateBus.smsFailed += job.fail
        StateBus.smsTotal = job.total
        link?.send("R ${job.seq} ${job.ok} ${job.fail} ${job.total}")
        synchronized(smsJobs) { smsJobs.remove(job.seq) }
    }

    // ---------------------------------------------------------------- alarm
    private fun startAlarm() {
        val full = PendingIntent.getActivity(this, 1,
            Intent(this, AlarmActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        val okIntent = PendingIntent.getService(this, 2,
            Intent(this, RideService::class.java).setAction(ACTION_OK), PendingIntent.FLAG_IMMUTABLE)
        val n = Notification.Builder(this, CH_ALARM)
            .setSmallIcon(R.drawable.ic_launcher)
            .setContentTitle("Crash detected")
            .setContentText(StateBus.headline)
            .setCategory(Notification.CATEGORY_ALARM)
            .setFullScreenIntent(full, true)
            .setContentIntent(full)
            .addAction(Notification.Action.Builder(null, "I'M OK", okIntent).build())
            .setOngoing(true)
            .build()
        getSystemService(NotificationManager::class.java).notify(NOTIF_ALARM, n)
        try { startActivity(Intent(this, AlarmActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) } catch (_: Exception) {}
        if (ringtone == null) {
            val uri = RingtoneManager.getDefaultUri(RingtoneManager.TYPE_ALARM)
                ?: RingtoneManager.getDefaultUri(RingtoneManager.TYPE_RINGTONE)
            ringtone = RingtoneManager.getRingtone(this, uri)?.apply {
                audioAttributes = AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build()
                if (Build.VERSION.SDK_INT >= 28) isLooping = true
                play()
            }
        }
        if (!vibrating) {
            vibrator().vibrate(VibrationEffect.createWaveform(longArrayOf(0, 600, 300), 0))
            vibrating = true
        }
    }

    private fun stopAlarm() {
        ringtone?.stop()
        ringtone = null
        if (vibrating) { vibrator().cancel(); vibrating = false }
        getSystemService(NotificationManager::class.java).cancel(NOTIF_ALARM)
    }

    private fun notifyNotice() {
        val n = Notification.Builder(this, CH_ALARM)
            .setSmallIcon(R.drawable.ic_launcher)
            .setContentTitle("Your bike fell over")
            .setContentText("The unit saw the parked bike go down. No emergency call was made.")
            .setAutoCancel(true)
            .build()
        getSystemService(NotificationManager::class.java).notify(3, n)
    }

    private fun notifyRide(text: String) {
        getSystemService(NotificationManager::class.java).notify(NOTIF_RIDE, rideNotification(text))
    }

    private fun vibrator(): Vibrator =
        if (Build.VERSION.SDK_INT >= 31) (getSystemService(VIBRATOR_MANAGER_SERVICE) as VibratorManager).defaultVibrator
        else @Suppress("DEPRECATION") (getSystemService(VIBRATOR_SERVICE) as Vibrator)
}
