package com.bittenos.app

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import org.json.JSONObject

/**
 * The mask's own health check, seen from the phone: which parts have stopped working, and the
 * restarts and broken face files worth knowing about.
 *
 * /stats carries the short version every second (healthSeq goes up once per new problem,
 * healthBad lists the parts not working). /health, with the reasons and the event list, is only
 * fetched when that says something changed, or every few seconds while something is broken so the
 * retry count keeps moving. Each new problem becomes one notification; a part's notification goes
 * away by itself when the part comes back.
 */
object MaskHealth {
    data class Part(val id: String, val name: String, val state: String, val why: String, val forSec: Long, val retries: Int) {
        val failed get() = state == "failed"
    }
    data class Event(val ago: Long, val text: String, val bad: Boolean, val key: String)
    data class Report(val parts: List<Part>, val events: List<Event>)

    private val _report = MutableStateFlow<Report?>(null)
    val report: StateFlow<Report?> = _report

    /** One-off events the user has waved away, by key, so they don't come back on the next poll */
    val dismissed = MutableStateFlow<Set<String>>(emptySet())
    fun dismiss(key: String) { dismissed.value = dismissed.value + key }

    private const val CH = "mask_health"
    private const val PART_ID = 300          // + the part's index: one notification per part
    private const val EVENT_ID = 320         // + a rolling number, for restarts and face files
    private lateinit var app: Context
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private val lock = Mutex()
    private var started = false
    private var seenSeq = -1
    private var lastUptime = -1L
    private var polls = 0
    private var eventNo = 0
    private val partIds = listOf("mic", "boop", "tilt", "screen")

    fun start(ctx: Context) {
        if (started) return
        started = true
        app = ctx.applicationContext
        app.getSystemService(NotificationManager::class.java).createNotificationChannel(
            NotificationChannel(CH, "Mask problems", NotificationManager.IMPORTANCE_HIGH).apply {
                description = "A part of the mask has stopped working, or the mask restarted unexpectedly"
            })
        scope.launch {
            MaskLink.state.collect { st -> if (st is MaskLink.State.Connected) check(st.stats) }
        }
    }

    private suspend fun check(s: JSONObject) = lock.withLock {
        if (!s.has("healthSeq")) return@withLock          // firmware from before the health check
        val seq = s.optInt("healthSeq")
        val uptime = s.optLong("uptime")
        val bad = s.optJSONArray("healthBad")?.length() ?: 0
        // The count starts again from nothing when the mask restarts: everything since is new
        val restarted = lastUptime >= 0 && uptime + 5 < lastUptime
        lastUptime = uptime
        val stillShowingBroken = _report.value?.parts?.any { it.failed } == true
        val due = seq != seenSeq || restarted || (bad > 0 && polls++ % 3 == 0) || (bad == 0 && stillShowingBroken)
        if (!due) return@withLock
        val j = MaskLink.json("/health", 2500) ?: return@withLock
        val upNow = j.optLong("uptime", uptime)
        val parts = j.optJSONArray("parts")?.let { a ->
            (0 until a.length()).map { i -> a.getJSONObject(i).let { o ->
                Part(o.optString("id"), o.optString("name"), o.optString("state"), o.optString("why"),
                    o.optLong("for"), o.optInt("retries"))
            } }
        } ?: emptyList()
        val events = j.optJSONArray("events")?.let { a ->
            (0 until a.length()).map { i -> a.getJSONObject(i).let { o ->
                val ago = o.optLong("ago")
                // when it happened, in the mask's own time, so the key holds still as "ago" grows
                Event(ago, o.optString("text"), o.optBoolean("bad"), o.optString("text") + "@" + (upNow - ago) / 10)
            } }
        } ?: emptyList()
        _report.value = Report(parts, events)

        // Which bad events are new. Each new problem added exactly one, newest first.
        val newBad = when {
            seenSeq < 0 && !restarted -> events.filter { it.bad && it.ago < 120 }   // the app just opened: only the fresh ones
            restarted -> events.filter { it.bad }                                  // a whole new run of the mask
            else -> events.filter { it.bad }.take((seq - seenSeq).coerceAtLeast(0))
        }
        seenSeq = seq
        newBad.reversed().forEach { notify(it, parts) }
        // a part that is working again takes its notification with it
        val nm = app.getSystemService(NotificationManager::class.java)
        partIds.forEachIndexed { i, id -> if (parts.none { it.id == id && it.failed }) nm.cancel(PART_ID + i) }
    }

    private fun notify(e: Event, parts: List<Part>) {
        val nm = app.getSystemService(NotificationManager::class.java)
        if (!nm.areNotificationsEnabled()) return
        val part = parts.firstOrNull { e.text.startsWith(it.name) }
        // a part that has already recovered by the time the phone hears of it needs no alarm
        if (part != null && !part.failed) return
        val id = if (part != null) PART_ID + partIds.indexOf(part.id).coerceAtLeast(0) else EVENT_ID + (eventNo++ % 10)
        val title = when {
            part != null -> "${part.name} not working"
            e.text.startsWith("Restarted") -> "Mask restarted"
            else -> "Mask problem"
        }
        val text = if (part != null) "${e.text}. The mask keeps trying it." else e.text
        val open = PendingIntent.getActivity(app, 0, Intent(app, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        nm.notify(id, Notification.Builder(app, CH)
            .setSmallIcon(android.R.drawable.stat_notify_error)
            .setContentTitle(title)
            .setContentText(text)
            .setStyle(Notification.BigTextStyle().bigText(text))
            .setContentIntent(open)
            .setAutoCancel(true)
            .setCategory(Notification.CATEGORY_ERROR)
            .build())
    }
}
