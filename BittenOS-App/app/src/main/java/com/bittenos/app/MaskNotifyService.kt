package com.bittenos.app

import android.Manifest
import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.RemoteInput
import android.content.BroadcastReceiver
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.ContactsContract
import android.provider.Telephony
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import android.telecom.TelecomManager
import android.telephony.SmsManager
import android.telephony.TelephonyManager
import androidx.core.app.NotificationCompat

/**
 * Reads this phone's notifications and call state and passes the calls and texts to the mask, then
 * does what the mask's button asks: answer, decline, hang up, reply.
 *
 * A notification listener because that is the one way an app may see other apps' messages and use
 * their reply buttons - so replies go back through Messages, WhatsApp or whichever app it came
 * from, as if typed in the notification. It also keeps the Bluetooth link alive: Android runs a
 * listener the user has allowed for as long as the phone is on.
 */
class MaskNotifyService : NotificationListenerService() {
    companion object {
        fun hasAccess(ctx: Context) = androidx.core.app.NotificationManagerCompat.getEnabledListenerPackages(ctx).contains(ctx.packageName)
        private const val CH = "mask_health"
        private val SMS_APPS = setOf("com.google.android.apps.messaging", "com.samsung.android.messaging",
            "com.android.mms", "com.android.messaging", "com.motorola.messaging", "com.oneplus.mms")
        private val CHAT_APPS = setOf("com.whatsapp", "com.whatsapp.w4b", "com.discord", "org.telegram.messenger",
            "org.thoughtcrime.securesms", "com.facebook.orca", "com.instagram.android", "com.snapchat.android",
            "com.google.android.apps.dynamite", "com.slack", "com.Slack")
    }

    private val main = Handler(Looper.getMainLooper())
    private val live = HashMap<String, StatusBarNotification>()     // short key -> the notification
    private val lastSent = HashMap<String, String>()
    private var callState = TelephonyManager.EXTRA_STATE_IDLE
    private var callNumber: String? = null
    private var callTitle: String? = null
    private var callerSent: String? = null
    private var healthNo = 0

    override fun onListenerConnected() {
        PhoneLink.init(this)
        PhoneLink.onEvent = { f -> main.post { fromMask(f) } }
        PhoneLink.onAudio = { b -> Dictation.feed(b) }
        PhoneLink.start(this)
        val f = IntentFilter(TelephonyManager.ACTION_PHONE_STATE_CHANGED)
        if (Build.VERSION.SDK_INT >= 33) registerReceiver(calls, f, Context.RECEIVER_EXPORTED) else registerReceiver(calls, f)
    }

    override fun onListenerDisconnected() {
        runCatching { unregisterReceiver(calls) }
        // Android sometimes lets go of a listener after an update: ask for it back
        if (Build.VERSION.SDK_INT >= 24) requestRebind(ComponentName(this, MaskNotifyService::class.java))
    }

    // ---- texts ---------------------------------------------------------------------------------

    private fun wanted(pkg: String): Boolean {
        if (!PhoneLink.sendTexts.value && !PhoneLink.sendChats.value) return false
        val sms = pkg in SMS_APPS || pkg == Telephony.Sms.getDefaultSmsPackage(this)
        return (sms && PhoneLink.sendTexts.value) || (pkg in CHAT_APPS && PhoneLink.sendChats.value)
    }

    private fun short(key: String) = Integer.toHexString(key.hashCode())

    override fun onNotificationPosted(sbn: StatusBarNotification) {
        if (sbn.packageName == packageName) return
        val n = sbn.notification
        if (n.category == Notification.CATEGORY_CALL) {          // the dialer's own: the caller's name as it shows it
            val t = n.extras.getCharSequence(Notification.EXTRA_TITLE)?.toString()
            if (!t.isNullOrBlank()) { callTitle = t; if (callState == TelephonyManager.EXTRA_STATE_RINGING) sendRing() }
            return
        }
        if (!PhoneLink.linked || !wanted(sbn.packageName)) return
        if (n.flags and Notification.FLAG_GROUP_SUMMARY != 0) return
        val (from, body) = messageOf(n) ?: return
        val key = short(sbn.key)
        val sig = "$from|$body"
        if (lastSent[key] == sig) return                       // the same message, only re-posted
        lastSent[key] = sig
        live[key] = sbn
        PhoneLink.send("T", key, MaskText.clean(from, 40), MaskText.clean(body, 300), if (replyAction(n) != null) "1" else "0")
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification) {
        val key = short(sbn.key)
        if (live.remove(key) != null) { lastSent.remove(key); PhoneLink.send("X", key) }
    }

    /** The newest message's sender and words, from the chat layout if the app uses it */
    private fun messageOf(n: Notification): Pair<String, String>? {
        val style = NotificationCompat.MessagingStyle.extractMessagingStyleFromNotification(n)
        val last = style?.messages?.lastOrNull()
        if (last != null && !last.text.isNullOrBlank()) {
            val who = last.person?.name?.toString() ?: style.conversationTitle?.toString()
                ?: n.extras.getCharSequence(Notification.EXTRA_TITLE)?.toString() ?: "Message"
            val group = style.conversationTitle?.toString()
            return (if (style.isGroupConversation && group != null && group != who) "$who @ $group" else who) to last.text.toString()
        }
        val title = n.extras.getCharSequence(Notification.EXTRA_TITLE)?.toString() ?: return null
        val text = (n.extras.getCharSequence(Notification.EXTRA_BIG_TEXT) ?: n.extras.getCharSequence(Notification.EXTRA_TEXT))?.toString()
        if (text.isNullOrBlank()) return null
        return title to text
    }

    private fun replyAction(n: Notification): Notification.Action? =
        n.actions?.firstOrNull { a -> a.remoteInputs?.any { it.allowFreeFormInput } == true }

    /** Replies the way the notification's own Reply box would */
    private fun reply(key: String, text: String) {
        if (key == "test") { PhoneLink.send("K", "BittenOS", MaskText.clean(text, 120)); return }   // the Try it text
        val sbn = live[key]
        val act = sbn?.notification?.let { replyAction(it) }
        if (act == null) { PhoneLink.send("F", "That text can't be replied to any more"); return }
        val results = Bundle().apply { act.remoteInputs.forEach { putCharSequence(it.resultKey, text) } }
        val intent = Intent().also { RemoteInput.addResultsToIntent(act.remoteInputs, it, results) }
        try {
            act.actionIntent.send(this, 0, intent)
            val to = messageOf(sbn.notification)?.first ?: "them"
            PhoneLink.send("K", MaskText.clean(to, 30), MaskText.clean(text, 120))
            live.remove(key)
        } catch (e: Exception) {
            PhoneLink.send("F", "The app wouldn't take the reply")
        }
    }

    // ---- calls ---------------------------------------------------------------------------------

    private val calls = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
            val st = i.getStringExtra(TelephonyManager.EXTRA_STATE) ?: return
            @Suppress("DEPRECATION") i.getStringExtra(TelephonyManager.EXTRA_INCOMING_NUMBER)?.let { if (it.isNotBlank()) callNumber = it }
            val was = callState
            if (st == was) { if (st == TelephonyManager.EXTRA_STATE_RINGING) sendRing(); return }  // the second copy, now with the number
            callState = st
            if (!PhoneLink.sendCalls.value) return
            when (st) {
                TelephonyManager.EXTRA_STATE_RINGING -> { callTitle = null; callerSent = null; sendRing() }
                TelephonyManager.EXTRA_STATE_OFFHOOK -> PhoneLink.send("A", MaskText.clean(caller(), 30), "0")
                TelephonyManager.EXTRA_STATE_IDLE -> { PhoneLink.send("E"); callNumber = null; callTitle = null; callerSent = null }
            }
        }
    }

    private fun sendRing() {
        if (!PhoneLink.sendCalls.value) return
        val name = MaskText.clean(caller(), 30)
        if (name == callerSent) return
        callerSent = name
        PhoneLink.send("C", name)
    }

    /** The contact's name if we may look it up, else what the dialer shows, else the number */
    private fun caller(): String {
        val num = callNumber
        if (num != null && checkSelfPermission(Manifest.permission.READ_CONTACTS) == PackageManager.PERMISSION_GRANTED) {
            runCatching {
                contentResolver.query(Uri.withAppendedPath(ContactsContract.PhoneLookup.CONTENT_FILTER_URI, Uri.encode(num)),
                    arrayOf(ContactsContract.PhoneLookup.DISPLAY_NAME), null, null, null)?.use { cur ->
                    if (cur.moveToFirst()) return cur.getString(0)
                }
            }
        }
        return callTitle ?: num ?: "Unknown caller"
    }

    @SuppressLint("MissingPermission")
    private fun answer() {
        if (checkSelfPermission(Manifest.permission.ANSWER_PHONE_CALLS) != PackageManager.PERMISSION_GRANTED) {
            PhoneLink.send("F", "Allow calls in the BittenOS app first"); return
        }
        @Suppress("DEPRECATION") getSystemService(TelecomManager::class.java).acceptRingingCall()
    }

    @SuppressLint("MissingPermission")
    private fun endCall(): Boolean {
        if (Build.VERSION.SDK_INT < 28 || checkSelfPermission(Manifest.permission.ANSWER_PHONE_CALLS) != PackageManager.PERMISSION_GRANTED) {
            PhoneLink.send("F", "This phone won't let an app end a call"); return false
        }
        @Suppress("DEPRECATION") return getSystemService(TelecomManager::class.java).endCall()
    }

    private fun decline() {
        val num = callNumber
        if (!endCall()) return
        val msg = PhoneLink.declineText.value.trim()
        if (msg.isEmpty() || num == null) return
        if (checkSelfPermission(Manifest.permission.SEND_SMS) != PackageManager.PERMISSION_GRANTED) return
        runCatching {
            val sms = if (Build.VERSION.SDK_INT >= 31) getSystemService(SmsManager::class.java) else @Suppress("DEPRECATION") SmsManager.getDefault()
            sms.sendTextMessage(num, null, msg, null, null)
        }
    }

    // ---- what the mask said --------------------------------------------------------------------

    private fun fromMask(f: List<String>) {
        when (f.firstOrNull()) {
            "answer" -> answer()
            "decline" -> decline()
            "hangup" -> endCall()
            "reply" -> if (f.size >= 3) reply(f[1], f[2])
            "say" -> if (f.size >= 3) reply(f[1], f[2])
            "listen" -> { Dictation.start(this); PhoneLink.fast(true) }
            "stop" -> Dictation.finish()
            "cancel" -> Dictation.cancel()
            "health" -> if (f.size >= 3) healthNote(f[1] == "1", f[2])
        }
    }

    private fun healthNote(bad: Boolean, text: String) {
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel(CH, "Mask problems", NotificationManager.IMPORTANCE_HIGH))
        if (!bad) { nm.cancel(340); return }
        val open = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        nm.notify(340 + (healthNo++ % 5), Notification.Builder(this, CH)
            .setSmallIcon(android.R.drawable.stat_notify_error)
            .setContentTitle("Mask problem")
            .setContentText(text)
            .setStyle(Notification.BigTextStyle().bigText(text))
            .setContentIntent(open).setAutoCancel(true)
            .setCategory(Notification.CATEGORY_ERROR).build())
    }
}
