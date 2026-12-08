package dev.ridersos.app

import android.content.Context

/** Rider profile and unit address, kept on the phone. */
class Prefs(ctx: Context) {
    private val p = ctx.getSharedPreferences("ridersos", Context.MODE_PRIVATE)

    var unit: String
        get() = p.getString("unit", "127.0.0.1:7000") ?: "127.0.0.1:7000"
        set(v) = p.edit().putString("unit", v.trim()).apply()
    var rider: String
        get() = p.getString("rider", "") ?: ""
        set(v) = p.edit().putString("rider", clean(v, 38)).apply()
    var blood: String
        get() = p.getString("blood", "") ?: ""
        set(v) = p.edit().putString("blood", clean(v, 6)).apply()
    var notes: String
        get() = p.getString("notes", "") ?: ""
        set(v) = p.edit().putString("notes", clean(v, 78)).apply()
    var contacts: String
        get() = p.getString("contacts", "") ?: ""
        set(v) = p.edit().putString("contacts", v.filter { it.isDigit() || it == '+' || it == ',' }.take(118)).apply()
    var record: Boolean
        get() = p.getBoolean("record", false)
        set(v) = p.edit().putBoolean("record", v).apply()

    /** "P name|blood|notes|contacts" - '|' and newlines are not allowed inside fields. */
    fun profileLine() = "P ${rider}|${blood}|${notes}|${contacts}"

    private fun clean(s: String, max: Int) =
        s.replace('|', '/').replace('\n', ' ').filter { it.code in 0x20..0x7e }.take(max).trim()

    fun hostPort(): Pair<String, Int> {
        val u = unit.removePrefix("tcp://")
        val i = u.lastIndexOf(':')
        return if (i > 0) Pair(u.substring(0, i), u.substring(i + 1).toIntOrNull() ?: 7000) else Pair(u, 7000)
    }
}
