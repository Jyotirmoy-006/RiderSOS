package dev.ridersos.app

import java.io.BufferedReader
import java.io.InputStreamReader
import java.io.OutputStream
import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

/**
 * TCP link to the QNX crash-call unit. Reconnects forever; samples produced while the link is
 * down are dropped (the unit judges live data, not a backlog).
 */
class UnitLink(
    private val host: String,
    private val port: Int,
    private val listener: Listener,
) {
    interface Listener {
        fun onConnected()
        fun onDisconnected(error: String?)
        fun onLine(line: String)
    }

    private val q = LinkedBlockingQueue<String>(8192)
    @Volatile private var alive = true
    @Volatile private var sock: Socket? = null
    @Volatile var connected = false
        private set

    fun start() {
        thread(name = "unit-link", isDaemon = true) { loop() }
    }

    fun stop() {
        alive = false
        try { sock?.close() } catch (_: Exception) {}
    }

    fun send(line: String) {
        if (!connected) return
        if (!q.offer(line)) q.clear()
    }

    private fun loop() {
        var backoff = 500L
        while (alive) {
            try {
                val s = Socket()
                s.tcpNoDelay = true
                s.connect(InetSocketAddress(host, port), 3000)
                sock = s
                q.clear()
                connected = true
                backoff = 500L
                listener.onConnected()
                val out = s.getOutputStream()
                val writer = thread(name = "unit-writer", isDaemon = true) { writeLoop(out, s) }
                val rd = BufferedReader(InputStreamReader(s.getInputStream(), Charsets.UTF_8))
                while (alive) {
                    val l = rd.readLine() ?: break
                    if (l.isNotEmpty()) listener.onLine(l)
                }
                connected = false
                writer.interrupt()
                s.close()
                listener.onDisconnected(null)
            } catch (e: Exception) {
                connected = false
                listener.onDisconnected(e.message ?: e.javaClass.simpleName)
            }
            if (alive) {
                Thread.sleep(backoff)
                backoff = (backoff * 2).coerceAtMost(4000L)
            }
        }
    }

    private fun writeLoop(out: OutputStream, s: Socket) {
        val batch = ArrayList<String>(512)
        val sb = StringBuilder(32 * 1024)
        try {
            while (alive && !s.isClosed) {
                val first = q.poll(500, TimeUnit.MILLISECONDS) ?: continue
                batch.clear()
                batch.add(first)
                q.drainTo(batch, 511)
                sb.setLength(0)
                for (l in batch) sb.append(l).append('\n')
                out.write(sb.toString().toByteArray(Charsets.US_ASCII))
                out.flush()
            }
        } catch (_: InterruptedException) {
        } catch (_: Exception) {
            try { s.close() } catch (_: Exception) {}
        }
    }
}
