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
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bittenos.app.AppPrefs
import com.bittenos.app.Faces
import com.bittenos.app.PhoneLink

/**
 * The personal phone: the one with the SIM, off the mask's WiFi. It opens on Phone alerts, with a
 * small set of mask controls that go over the Bluetooth link instead of the WiFi.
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
    var open by rememberSaveable { mutableStateOf(false) }
    val on = m != null
    Panel("M", "Mask controls", Modifier.animateContentSize(tween(220)), trailing = {
        LinkBtn(if (open) "Hide ‹" else "Show ›", { open = !open })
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
        if (!open) return@Panel

        Gap(12)
        Caps("Faces")
        Gap(6)
        if (faces.isEmpty()) Note("Asking the mask for its faces…")
        faces.chunked(3).forEach { row ->
            Row(Modifier.fillMaxWidth().padding(bottom = Hud.SegGap), horizontalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
                row.forEach { f ->
                    val here = f == now.anim
                    HudButton(Faces.label(f), { if (!here) PhoneLink.control("face", f) }, Modifier.weight(1f),
                        if (here) BtnKind.On else BtnKind.Plain, checked = here, height = 34.dp, size = 9.sp)
                }
                repeat(3 - row.size) { Spacer(Modifier.weight(1f)) }
            }
        }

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
        }, 0f..15f, steps = 14, enabled = on && !now.autoBright, onDone = {
            dragging = false
            PhoneLink.control("bright", bri.toInt().toString(), "1")
        })
        if (now.autoBright) Hint("The light sensor is setting it.")
        Gap(8)
        Hint("Sleep, panels and rave are the buttons at the top. Everything else needs the full app on the mask's WiFi.")
    }
}

/** The personal phone's menu: it has little to choose from. */
@Composable
fun PersonalMenu() {
    HudColumn {
        Gap(6)
        Panel("01", "This is your personal phone") {
            Note("It opens on Phone alerts with small mask controls. The full app (faces, voice, settings) needs the mask's WiFi, so it's for the mask's own phone.")
            Gap(10)
            HudButton("Open the full app here", { AppPrefs.setPersonal(false); Nav.home() }, Modifier.fillMaxWidth(), BtnKind.Out)
            Hint("Personal phone mode comes back with the switch on the Phone alerts page.", Modifier.padding(top = 8.dp))
        }
        Panel("02", "This app") {
            HudButton("System · updates · colour", { Nav.home(); Nav.go("system") }, Modifier.fillMaxWidth())
        }
    }
}
