package com.bittenos.app.ui

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.provider.Settings
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bittenos.app.MaskNotifyService
import com.bittenos.app.PhoneLink
import kotlinx.coroutines.delay

/** The full app's side of Phone alerts: the mask's switch. The rest lives in BittenOS Link. */
@Composable
fun MaskPhoneSide() {
    HudColumn {
        Crumb("008", "Phone alerts")
        Panel("01", "Calls and texts from your personal phone") {
            Note("Your personal phone (the one with your SIM) sends its calls and texts to the inside screen over Bluetooth, and the mask's button answers and replies. That phone uses its own app, BittenOS Link, which also has a few mask controls.")
            Gap(6)
            CfgToggle("phoneEna", "Phone alerts on the mask", "Lets BittenOS Link pair. Switch on, then restart the mask once.")
            Hint("Install BittenOS Link on the personal phone from the same GitHub releases as this app, then pair it from there.",
                Modifier.padding(top = 8.dp))
        }
    }
}

/** The Phone alerts panels, also the personal phone's home page. */
@Composable
fun ColumnScope.PhonePanels(afterLink: @Composable () -> Unit = {}) {
    val ctx = LocalContext.current
    val st by PhoneLink.state.collectAsState()
    val note by PhoneLink.note.collectAsState()
    val name by PhoneLink.maskName.collectAsState()
    val calls by PhoneLink.sendCalls.collectAsState()
    val texts by PhoneLink.sendTexts.collectAsState()
    val chats by PhoneLink.sendChats.collectAsState()
    val replies by PhoneLink.replies.collectAsState()
    val decline by PhoneLink.declineText.collectAsState()
    // Permissions are looked at again whenever one comes back from a request or from Settings
    var recheck by remember { mutableIntStateOf(0) }
    LaunchedEffect(Unit) { while (true) { delay(1500); recheck++ } }
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { recheck++ }
    fun has(p: String) = ctx.checkSelfPermission(p) == PackageManager.PERMISSION_GRANTED
    @Suppress("UNUSED_EXPRESSION") recheck
    val btPerms = if (Build.VERSION.SDK_INT >= 31) arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
                  else arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)
    val callPerms = arrayOf(Manifest.permission.READ_PHONE_STATE, Manifest.permission.READ_CALL_LOG,
        Manifest.permission.ANSWER_PHONE_CALLS, Manifest.permission.READ_CONTACTS, Manifest.permission.SEND_SMS)
    val bt = btPerms.all { has(it) }
    val callsOk = callPerms.all { has(it) }
    val mic = has(Manifest.permission.RECORD_AUDIO)
    val access = MaskNotifyService.hasAccess(ctx)

    run {
        Panel("01", "This phone and the mask") {
            Note("For the phone with your SIM in it, off the mask's WiFi. Its calls and texts show on the inside screen; the mask's button answers and replies. Linked over Bluetooth, paired once with a code from the inside screen.")
            Gap(10)
            val linked = st == PhoneLink.St.Linked
            Row(verticalAlignment = Alignment.CenterVertically) {
                Dot(if (linked) LocalAccent.current else if (st == PhoneLink.St.Off || st == PhoneLink.St.NotPaired) Hud.Faint else Hud.Amber)
                HGap(8)
                Mono(st.label.uppercase() + (name?.let { if (st != PhoneLink.St.NotPaired && st != PhoneLink.St.Off) " · $it" else "" } ?: ""),
                    color = if (linked) LocalAccent.current else Hud.Amber, size = 11.sp)
            }
            note?.let { Gap(8); Note(it, color = Hud.Amber) }
            if (st == PhoneLink.St.Pairing || st == PhoneLink.St.Searching) {
                Gap(8); Note("A six-digit code is on the inside screen. Type it into the pairing box Android shows.", color = LocalAccent.current)
            }
            Gap(10)
            Row(horizontalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
                if (name == null) HudButton("Pair with the mask", { if (!bt) ask.launch(btPerms) else PhoneLink.pairNew() },
                    Modifier.weight(1f), BtnKind.Fill)
                else {
                    HudButton(if (st == PhoneLink.St.Off) "Turn on" else "Turn off", { PhoneLink.setEnabled(st == PhoneLink.St.Off) },
                        Modifier.weight(1f), if (st == PhoneLink.St.Off) BtnKind.Fill else BtnKind.Plain)
                    HudButton("Forget the mask", { PhoneLink.forget() }, Modifier.weight(1f), BtnKind.Danger)
                }
            }
            Hint("The mask's side is a switch too: Phone alerts, in the BittenOS app on the mask's phone or on the mask's web page. Then restart the mask once.",
                Modifier.padding(top = 8.dp))
        }

        afterLink()

        Panel("02", "Permissions") {
            PermRow("Notifications", "To see texts and use their Reply buttons", access) {
                ctx.startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
            }
            PermRow("Bluetooth", "To find and talk to the mask", bt) { ask.launch(btPerms) }
            PermRow("Calls", "Who is calling, answer and decline, the decline text", callsOk) { ask.launch(callPerms) }
            PermRow("Speech", "Turning what you say into a reply", mic) { ask.launch(arrayOf(Manifest.permission.RECORD_AUDIO)) }
            if (Build.VERSION.SDK_INT < 33) Hint("Speaking a reply needs Android 13. Quick replies work on any phone.", Modifier.padding(top = 6.dp))
        }

        Panel("03", "What goes to the mask") {
            SetRow("Calls", "Who's calling, and the call timer", top = false) { HudToggle(calls, { PhoneLink.setCalls(it) }) }
            SetRow("Texts", "Your SMS app") { HudToggle(texts, { PhoneLink.setTexts(it) }) }
            SetRow("Chat apps", "WhatsApp, Discord, Telegram, Signal, Messenger, Instagram, Snapchat") { HudToggle(chats, { PhoneLink.setChats(it) }) }
        }

        Panel("04", "Quick replies") {
            Note("Pressing the button on a text steps through these; holding sends the one showing. Up to eight.")
            Gap(8)
            var edit by remember(replies) { mutableStateOf(replies) }
            edit.forEachIndexed { i, r ->
                Row(Modifier.fillMaxWidth().padding(bottom = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                    HudInput(r, { v -> edit = edit.toMutableList().also { it[i] = v } }, "Reply", Modifier.weight(1f), maxLen = 60)
                    HGap(6)
                    LinkBtn("Remove", { PhoneLink.setReplies(edit.filterIndexed { k, _ -> k != i }) }, Hud.Faint)
                }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
                if (edit.size < 8) HudButton("Add one", { edit = edit + "" }, Modifier.weight(1f))
                HudButton("Save", { PhoneLink.setReplies(edit) }, Modifier.weight(1f), if (edit != replies) BtnKind.Fill else BtnKind.Plain)
            }
            Gap(12)
            Caps("Text sent when you decline a call", color = Hud.Text, size = 10.5.sp)
            Gap(6)
            var d by remember(decline) { mutableStateOf(decline) }
            HudInput(d, { d = it }, "Leave empty to send nothing", Modifier.fillMaxWidth(), maxLen = 120, onDone = { PhoneLink.setDecline(d) })
            if (d != decline) { Gap(6); HudButton("Save", { PhoneLink.setDecline(d) }, Modifier.fillMaxWidth(), BtnKind.Fill) }
        }

        Panel("05", "Try it") {
            Note("Puts a pretend text on the inside screen, so you can try the button without anyone texting you.")
            Gap(8)
            HudButton("Send a test text", {
                PhoneLink.send("T", "test", "BittenOS", "This is a test. Press to pick a reply, hold to speak one.", "1")
            }, Modifier.fillMaxWidth(), enabled = st == PhoneLink.St.Linked)
        }
    }
}

@Composable
private fun PermRow(title: String, hint: String, ok: Boolean, onAllow: () -> Unit) {
    SetRow(title, hint) {
        if (ok) Mono("ALLOWED", color = LocalAccent.current, size = 10.sp)
        else HudButton("Allow", onAllow, kind = BtnKind.Out)
    }
}
