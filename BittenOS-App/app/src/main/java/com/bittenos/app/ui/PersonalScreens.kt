package com.bittenos.app.ui

import androidx.compose.animation.animateContentSize
import androidx.compose.animation.core.tween
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bittenos.app.AppPrefs
import com.bittenos.app.Faces
import com.bittenos.app.PhoneLink

/**
 * BittenOS Link, the personal phone's app: Phone alerts, with a small set of mask controls that go
 * over the Bluetooth link instead of the WiFi.
 */
@Composable
fun PersonalHome() {
    HudColumn {
        PhonePanels(afterLink = { MaskRemote() })
    }
}

@Composable
private fun MaskRemote() {
    val m by PhoneLink.mask.collectAsState()
    val faces by PhoneLink.faces.collectAsState()
    val skip by PhoneLink.skip.collectAsState()
    var open by rememberSaveable { mutableStateOf(false) }
    var editing by rememberSaveable { mutableStateOf(false) }
    Panel("M", "Mask controls", Modifier.animateContentSize(tween(220)), trailing = {
        LinkBtn(if (open) "Hide ‹" else "All faces ›", { open = !open; editing = false })
    }) {
        val now = m
        if (now == null) {
            Note("Over the Bluetooth link: they work once this phone is linked to the mask.")
            return@Panel
        }
        LabVal("On the mask", Faces.label(now.anim).uppercase().ifEmpty { "—" } +
            (if (now.sleeping) " · ASLEEP" else "") + (if (!now.display) " · PANELS OFF" else ""))
        Gap(6)
        Row(horizontalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
            HudButton("‹ Previous", { PhoneLink.control("prev") }, Modifier.weight(1f))
            HudButton("Next ›", { PhoneLink.control("next") }, Modifier.weight(1f))
        }
        Hint("Previous and Next go round the same faces as the mask's button and remote.", Modifier.padding(top = 6.dp))
        if (!open) return@Panel

        Gap(12)
        Row(Modifier.fillMaxWidth(), verticalAlignment = androidx.compose.ui.Alignment.CenterVertically) {
            Caps(if (editing) "Tap a face to take it in or out" else "Every face", Modifier.weight(1f),
                color = if (editing) Hud.Amber else Hud.Text)
            LinkBtn(if (editing) "Done" else "Edit the rotation", { editing = !editing }, if (editing) Hud.Amber else LocalAccent.current)
        }
        Gap(6)
        if (faces.isEmpty()) Note("Asking the mask for its faces…")
        faces.chunked(3).forEach { row ->
            Row(Modifier.fillMaxWidth().padding(bottom = Hud.SegGap), horizontalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
                row.forEach { f ->
                    val here = f == now.anim
                    val skipped = f in skip
                    HudButton(Faces.label(f), {
                        if (editing) PhoneLink.control("skip", f, if (skipped) "0" else "1")
                        else if (!here) PhoneLink.control("face", f)
                    }, Modifier.weight(1f),
                        when { editing && !skipped -> BtnKind.On; editing -> BtnKind.Plain; here -> BtnKind.On; else -> BtnKind.Plain },
                        sub = if (skipped) "NOT IN ROTATION" else null,
                        checked = if (editing) !skipped else here, height = 40.dp, size = 9.sp)
                }
                repeat(3 - row.size) { Spacer(Modifier.weight(1f)) }
            }
        }
        if (editing) Hint("Ticked faces are in the rotation. The others are left out of the button, the remote and Next, but you can still pick them here.")

        Gap(10)
        var bri by remember { mutableFloatStateOf(now.bright.toFloat()) }
        var dragging by remember { mutableStateOf(false) }
        var lastSent by remember { mutableLongStateOf(0L) }
        LaunchedEffect(now.bright) { if (!dragging) bri = now.bright.toFloat() }
        LabVal("Brightness", (if (now.autoBright) "AUTO · " else "") + "%02d / 15".format(bri.toInt()))
        HudSlider(bri, {
            bri = it; dragging = true
            val t = System.currentTimeMillis()
            if (t - lastSent > 150) { lastSent = t; PhoneLink.control("bright", it.toInt().toString(), "0") }
        }, 0f..15f, steps = 14, enabled = !now.autoBright, onDone = {
            dragging = false
            PhoneLink.control("bright", bri.toInt().toString(), "1")
        })
        if (now.autoBright) Hint("The light sensor is setting it.")
        Gap(8)
        Hint("Sleep, panels and rave are the buttons at the top. Everything else is in the BittenOS app on the mask's phone.")
    }
}

/** BittenOS Link's menu: only this app's own settings. */
@Composable
fun PersonalMenu() {
    val accent by AppPrefs.accent.collectAsState()
    HudColumn {
        Gap(6)
        Panel("01", "Colour") {
            Seg(AccentChoice.entries.map { it to it.label }, accent, { AppPrefs.setAccent(it) }, cols = 5, height = 38.dp)
        }
        AppUpdatePanel("02")
    }
}
