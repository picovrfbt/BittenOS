package com.bittenos.app.ui

import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.os.Build
import android.provider.Settings
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.activity.compose.BackHandler
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.animateContentSize
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.ScrollState
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.em
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import com.bittenos.app.AppPrefs
import com.bittenos.app.Cfg
import com.bittenos.app.Faces
import com.bittenos.app.MaskHealth
import com.bittenos.app.MaskLink
import com.bittenos.app.Pending
import com.bittenos.app.Soundboard
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import org.json.JSONObject

/** Where the app is: a stack of screens, so Back walks out the way you came in. */
object Nav {
    val stack = androidx.compose.runtime.mutableStateListOf("home")
    /** Which way the last move went, so the page slides in from the right side. */
    var forward = true
        private set
    // Each page's scroll position: Back lands where you were, a fresh visit starts at the top
    private val scrolls = HashMap<String, ScrollState>()
    fun scroll(r: String): ScrollState = scrolls.getOrPut(r) { ScrollState(0) }
    fun go(r: String) { forward = true; scrolls.remove(r); stack.add(r) }
    fun back() { forward = false; if (stack.size > 1) stack.removeAt(stack.size - 1) }
    fun home() { forward = false; while (stack.size > 1) stack.removeAt(stack.size - 1) }
    /** A page from the mask itself: the face maker, the screen designer, the guide. */
    fun web(path: String) = go("web:$path")
}

@Composable
fun AppScreen() {
    val accent by AppPrefs.accent.collectAsState()
    HudTheme(accent.color) {
        val link by MaskLink.state.collectAsState()
        val route = Nav.stack.last()
        val personal = com.bittenos.app.Role.link
        val host = (link as? MaskLink.State.Connected)?.host
        if (!personal) LaunchedEffect(host) {
            // A new connection: read the real settings and the faces once
            if (host != null) { Cfg.load(); Faces.refresh() }
        }
        BackHandler(enabled = Nav.stack.size > 1) { Nav.back() }
        Box(Modifier.fillMaxSize().stripes().imePadding()) {
            if (route.startsWith("web:")) WebPage(route.removePrefix("web:"))
            else Column(Modifier.fillMaxSize()) {
                if (personal) PersonalTop() else Top(link)
                if (!personal) {
                    WaitingBar(link is MaskLink.State.Connected)
                    HealthBar(link is MaskLink.State.Connected)
                }
                // Pages slide a little and fade: forward from the right, back from the left
                AnimatedContent(route, Modifier.weight(1f), transitionSpec = {
                    val d = if (Nav.forward) 1 else -1
                    (slideInHorizontally(tween(240, easing = FastOutSlowInEasing)) { d * it / 7 } + fadeIn(tween(220))) togetherWith
                        (slideOutHorizontally(tween(200, easing = FastOutSlowInEasing)) { -d * it / 12 } + fadeOut(tween(140)))
                }, label = "page") { r ->
                  CompositionLocalProvider(LocalScroll provides Nav.scroll(r)) {
                    when (r) {
                        "home" -> if (personal) PersonalHome() else HomeScreen(link)
                        "menu" -> if (personal) PersonalMenu() else MenuScreen(link)
                        "voice" -> VoiceScreen(link)
                        "mic" -> MicScreen()
                        "lights" -> LightsScreen()
                        // Fewer pages: related screens share one, each under its own title line
                        "sensors", "behaviour" -> Combined({ SensorsScreen() }, { BehaviourScreen() })
                        "buttons" -> ButtonsScreen()
                        "create" -> CreateScreen()
                        "system", "network" -> Combined({ SystemScreen() }, { NetworkScreen() })
                        "update" -> UpdateScreen()
                        "rave" -> RaveScreen()
                        "sounds" -> SoundsScreen()
                        "phone" -> MaskPhoneSide()
                        else -> if (personal) PersonalHome() else HomeScreen(link)
                    }
                  }
                }
            }
            ToastHost(Modifier.align(Alignment.BottomCenter).padding(bottom = 18.dp))
        }
        if (!personal) ConflictSheet()
    }
}

@Composable
private fun Top(link: MaskLink.State) {
    val conn = link as? MaskLink.State.Connected
    val s = conn?.stats ?: MaskLink.lastStats ?: JSONObject()
    val scope = rememberCoroutineScope()
    HudHeader(
        onMenu = { if (Nav.stack.last() == "menu") Nav.back() else Nav.go("menu") },
        onBack = if (Nav.stack.size > 1) ({ Nav.back() }) else null,
        // Rave toggles: pressed on the rave screen it goes back home
        onRave = { if (Nav.stack.last() == "rave") Nav.home() else { Nav.home(); Nav.go("rave") } },
        rave = conn != null && s.optBoolean("rave"),
        sleeping = conn != null && s.optBoolean("sleeping"),
        display = s.optBoolean("display", true),
        online = conn != null,
        onSleep = { scope.launch {
            val want = !s.optBoolean("sleeping")
            val t = MaskLink.sleep(want)?.trim()
            if (t == "on" || t == "off") { Toast.ok(if (t == "on") "Sleeping" else "Awake"); MaskLink.kick() } else Toast.bad(t ?: "No mask")
        } },
        onPower = { scope.launch {
            val want = !s.optBoolean("display", true)
            val t = MaskLink.panels(want)?.trim()
            if (t == "on" || t == "off") { Toast.ok(if (t == "on") "Displays on" else "Displays off"); MaskLink.kick() } else Toast.bad(t ?: "No mask")
        } },
    )
}

/** The personal phone's header: the same buttons, sent over the Bluetooth link. */
@Composable
private fun PersonalTop() {
    val m by com.bittenos.app.PhoneLink.mask.collectAsState()
    val now = m
    HudHeader(
        onMenu = { if (Nav.stack.last() == "menu") Nav.back() else Nav.go("menu") },
        onBack = if (Nav.stack.size > 1) ({ Nav.back() }) else null,
        onRave = { if (now == null) Toast.bad("No mask linked") else com.bittenos.app.PhoneLink.control("rave", if (now.rave) "0" else "1") },
        rave = now?.rave == true,
        sleeping = now?.sleeping == true,
        display = now?.display ?: true,
        online = now != null,
        onSleep = { if (now != null) com.bittenos.app.PhoneLink.control("sleep", if (now.sleeping) "0" else "1") },
        onPower = { if (now != null) com.bittenos.app.PhoneLink.control("display", if (now.display) "0" else "1") },
    )
}

fun openWifiSettings(ctx: Context) {
    val i = if (Build.VERSION.SDK_INT >= 29) Intent(Settings.Panel.ACTION_WIFI) else Intent(Settings.ACTION_WIFI_SETTINGS)
    ctx.startActivity(i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
}

// ---- home -----------------------------------------------------------------------------------

@Composable
fun HomeScreen(link: MaskLink.State) {
    val ctx = LocalContext.current
    val conn = link as? MaskLink.State.Connected
    val s = conn?.stats ?: MaskLink.lastStats ?: JSONObject()
    HudColumn {
        LinkPanel(link) { openWifiSettings(ctx) }
        UpdateBanner()
        FacesPanel(conn, s)
        BrightnessPanel(conn, s)
        SayPanel(conn)
        SoundsPanel()
        Row(Modifier.fillMaxWidth().padding(horizontal = Hud.Edge + 2.dp, vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
            Mono(if (s.has("uptime")) "UP " + fmtUptime(s.optLong("uptime")) else "—", color = Hud.Faint, size = 9.5.sp)
            Column(Modifier.weight(1f), horizontalAlignment = Alignment.CenterHorizontally) {
                Caps("BITTEN·OS", color = Hud.Text2, size = 10.sp, spacing = 0.2.em)
                Caps("FURBITTEN 14-PANEL", color = LocalAccent.current, size = 8.5.sp, spacing = 0.24.em)
            }
            Mono(if (s.has("loopHz")) "LOOP ${s.optInt("loopHz")} HZ" else "—", color = Hud.Faint, size = 9.5.sp)
        }
    }
}

fun fmtUptime(sec: Long): String {
    val d = sec / 86400; val h = sec % 86400 / 3600; val m = sec % 3600 / 60
    return if (d > 0) "${d}D ${h}H" else "%02d:%02d:%02d".format(h, m, sec % 60)
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun FacesPanel(conn: MaskLink.State.Connected?, s: JSONObject) {
    val faces by Faces.list.collectAsState()
    val cfg by Cfg.data.collectAsState()
    @Suppress("UNUSED_EXPRESSION") cfg
    val scope = rememberCoroutineScope()
    // The tapped face lights up at once; the mask's own word takes over when it arrives
    var picked by remember { mutableStateOf<String?>(null) }
    val onMask = s.optString("anim")
    LaunchedEffect(onMask) { if (onMask == picked) picked = null }
    val current = picked ?: onMask
    var held by remember { mutableStateOf<String?>(null) }
    var busy by remember { mutableStateOf<String?>(null) }
    val skipList = Cfg.str("faceSkip").split(';')
    Panel("01", "Faces", Modifier.animateContentSize(tween(220)), trailing = { Mono("HOLD A FACE FOR OPTIONS", color = Hud.Faint, size = 9.sp) }) {
        if (faces.isEmpty()) Note(if (conn == null) "No faces seen yet. Join the mask's WiFi and they appear here." else "Loading faces…")
        // Away: the faces stay visible (the last ones seen) but read as asleep
        val away by androidx.compose.animation.core.animateFloatAsState(if (conn == null) 0.45f else 1f, tween(250), label = "away")
        Column(Modifier.alpha(away)) {
        faces.chunked(4).forEach { row ->
            Row(Modifier.fillMaxWidth().padding(bottom = Hud.TileGap), horizontalArrangement = Arrangement.spacedBy(Hud.TileGap)) {
                row.forEach { f ->
                    val on = f == current
                    val a = LocalAccent.current
                    // The face showing now: thicker accent frame and a stronger fill, so it stands out in the grid
                    val fill by animateColorAsState(if (on) lerpColor(Hud.Bg, a, 0.22f) else Hud.FieldBg, tween(180), label = "tile")
                    val edge by animateColorAsState(if (held == f) Hud.Text else if (on) a else Hud.Line, tween(180), label = "tileEdge")
                    Column(Modifier.weight(1f)
                        .hudClick(pressed = 0.94f, onLongClick = { held = f }) {
                            if (conn == null) { Toast.bad("Faces need the mask in reach"); return@hudClick }
                            if (f == current) return@hudClick
                            busy = f; picked = f
                            scope.launch {
                                val (ok, why) = MaskLink.okRedirect("/change?anim=" + MaskLink.enc(f))
                                if (!ok) { Toast.bad(why); if (picked == f) picked = null }
                                else MaskLink.kick()              // read the mask straight away, not at the next tick
                                busy = null
                                delay(4000); if (picked == f) picked = null
                            }
                        }
                        .background(fill, RoundedCornerShape(2.dp))
                        .border(if (on || held == f) 2.dp else 1.dp, edge, RoundedCornerShape(2.dp))
                        .padding(start = 4.dp, end = 4.dp, top = 4.dp)) {
                        FacePic(f, Modifier.fillMaxWidth())
                        Row(Modifier.fillMaxWidth().height(20.dp), verticalAlignment = Alignment.CenterVertically) {
                            Caps(Faces.label(f) + if (busy == f) " …" else "", Modifier.weight(1f), color = if (on) a else Color(0xFF9AA6AF),
                                size = 8.5.sp, weight = FontWeight.Bold, spacing = 0.1.em)
                            if (on) Box(Modifier.background(a, RoundedCornerShape(1.dp)).padding(horizontal = 3.dp)) {
                                Mono("ON", color = onAccent(a), size = 8.sp)
                            }
                            // Left out of the button's and remote's rotation (hold the face to change it)
                            else if (f in skipList) Mono("SKIP", color = Hud.Faint, size = 8.sp)
                        }
                    }
                }
                repeat(4 - row.size) { Spacer(Modifier.weight(1f)) }
            }
        }
        Box(Modifier.fillMaxWidth().height(34.dp).hudClick(enabled = conn != null, pressed = 0.98f) { Nav.web("/animator.html") }
            .border(1.dp, lerpColor(Hud.Bg, LocalAccent.current, 0.5f), RoundedCornerShape(2.dp)), contentAlignment = Alignment.Center) {
            Caps("+ New face", color = LocalAccent.current, size = 9.5.sp, weight = FontWeight.Bold)
        }
        }
        if (conn != null && current.endsWith(".json") && Faces.canBlink(current)) {
            Gap(10)
            Field {
                LabVal("Blinks · " + Faces.label(current), when (Cfg.str("blinkMode")) {
                    "blink" -> "MASK BLINKS"; "still" -> "NO BLINKING"; else -> "FACE'S OWN" })
                CfgSeg("blinkMode", listOf("face" to "Face's own", "blink" to "Mask", "still" to "None"), { Cfg.str(it) }, { it })
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Caps("Double blink", Modifier.weight(1f))
                    NumStepper(Cfg.dbl("blinkDoublePct"), 0.0, 100.0, 5.0, { "${it.toInt()}%" }) { v ->
                        scope.launch { Cfg.set("blinkDoublePct" to v.toInt()) }
                    }
                }
            }
        }
    }
    held?.let { FaceSheet(it, current, conn != null) { held = null } }
}

@Composable
private fun FaceSheet(name: String, current: String, online: Boolean, close: () -> Unit) {
    val scope = rememberCoroutineScope()
    val cfg by Cfg.data.collectAsState()
    @Suppress("UNUSED_EXPRESSION") cfg
    var renaming by remember { mutableStateOf(false) }
    var deleting by remember { mutableStateOf(false) }
    val label = Faces.label(name)
    val used = Faces.usedAs(name)
    val onNow = name == current
    val boot = name == "default.json"
    val skip = Cfg.str("faceSkip").split(';').contains(name)
    Sheet(label, close) {
        Mono("$name · ${Faces.frames(name)} frame${if (Faces.frames(name) == 1) "" else "s"} · %.1f KB".format(Faces.bytes(name) / 1024.0),
            color = Hud.Dim, size = 11.sp)
        if (used.isNotEmpty()) Caps("Used as " + used.joinToString(", "), Modifier.padding(top = 6.dp), color = Hud.Amber, size = 9.sp, maxLines = 3)
        if (onNow) Caps("On the mask now", Modifier.padding(top = 6.dp), color = LocalAccent.current, size = 9.sp)
        Gap(12)
        Column(verticalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
            HudButton("Show on the mask", {
                scope.launch { val (ok, why) = MaskLink.okRedirect("/change?anim=" + MaskLink.enc(name)); if (!ok) Toast.bad(why) else MaskLink.kick() }
                close()
            }, Modifier.fillMaxWidth(), BtnKind.Fill, enabled = online && !onNow)
            HudButton("Edit in face maker", { AppPrefs.setLastEdited(name); close(); Nav.web("/animator.html?face=" + MaskLink.enc(name)) },
                Modifier.fillMaxWidth(), enabled = online)
            Row(horizontalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
                HudButton("Rename", { renaming = true }, Modifier.weight(1f), enabled = online)
                HudButton(if (onNow) "Delete · switch face first" else if (boot) "Delete · startup face" else "Delete · asks first",
                    { deleting = true }, Modifier.weight(1f), BtnKind.Danger, enabled = online && !onNow && !boot)
            }
            HudButton(if (skip) "Next face skips it · tap to include" else "In the Next face cycle · tap to skip", {
                val list = Cfg.str("faceSkip").split(';').filter { it.isNotEmpty() }.toMutableList()
                if (skip) list.remove(name) else list.add(name)
                scope.launch { Cfg.set("faceSkip" to list.joinToString(";"), ok = if (skip) "$label back in the cycle" else "Next face skips $label") }
            }, Modifier.fillMaxWidth(), if (skip) BtnKind.Plain else BtnKind.On, enabled = online)
        }
        if (onNow || boot) Hint(if (onNow) "Delete is locked while this face is on the mask." else "default is the face the mask loads at startup, so it stays.",
            Modifier.padding(top = 8.dp))
    }
    if (renaming) RenameSheet(name, onNow) { renaming = false; close() }
    if (deleting) Confirm("Delete $label?",
        (if (used.isNotEmpty()) "Used as ${used.joinToString(", ")}. Those settings will need a new face. " else "") +
            "This can't be undone. Download every face first (Create) if you want a copy.", "Delete", {
            scope.launch {
                val (ok, why) = Faces.delete(name)
                if (ok) { Faces.refresh(); Toast.ok("$label deleted") } else Toast.bad(why)
            }
            close()
        }, { deleting = false })
}

@Composable
private fun RenameSheet(name: String, onNow: Boolean, close: () -> Unit) {
    val scope = rememberCoroutineScope()
    val label = Faces.label(name)
    var typed by remember { mutableStateOf(label) }
    val faces by Faces.list.collectAsState()
    val valid = Regex("^[A-Za-z0-9_-]+$").matches(typed)
    val taken = typed != label && faces.contains("$typed.json")
    Sheet("Rename face", close) {
        Mono("$name · ${Faces.frames(name)} frames", color = Hud.Dim, size = 11.sp)
        Gap(10)
        Caps("New name")
        Gap(6)
        HudInput(typed, { typed = it.trim() }, "name", Modifier.fillMaxWidth(), maxLen = 24)
        Hint(when {
            !valid -> "Letters, numbers, - and _ only."
            taken -> "A face called $typed already exists."
            else -> "Settings that use this face keep the old name, so re-pick it there after."
        }, Modifier.padding(top = 6.dp), color = if (!valid || taken) Hud.Red else Hud.Faint)
        Gap(12)
        Row(horizontalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
            HudButton("Cancel", close, Modifier.weight(1f))
            HudButton("Rename", {
                scope.launch {
                    val err = Faces.rename(name, typed, onNow)
                    if (err == null) { Faces.refresh(); Toast.ok("Renamed to $typed") } else Toast.bad(err)
                }
                close()
            }, Modifier.weight(1f), BtnKind.Fill, enabled = valid && !taken && typed != label)
        }
    }
}

@Composable
private fun BrightnessPanel(conn: MaskLink.State.Connected?, s: JSONObject) {
    val scope = rememberCoroutineScope()
    val cfg by Cfg.data.collectAsState()
    @Suppress("UNUSED_EXPRESSION") cfg
    val waiting by Pending.list.collectAsState()
    val queued = waiting.firstOrNull { it.key == Pending.Key.Brightness }?.value
    val auto = Cfg.bool("autoBriEna")
    var bri by remember { mutableFloatStateOf((queued ?: s.optInt("bright", 5)).toFloat()) }
    var dragging by remember { mutableStateOf(false) }
    var lastSent by remember { mutableLongStateOf(0L) }
    LaunchedEffect(s.optInt("bright", -1), queued) {
        if (!dragging) (queued ?: s.optInt("bright", -1).takeIf { it >= 0 })?.let { bri = it.toFloat() }
    }
    Panel("02", "Brightness", trailing = {
        Caps("Auto", color = Hud.Dim)
        HGap(8)
        HudToggle(auto, { v -> scope.launch { Cfg.set("autoBriEna" to v) } }, enabled = conn != null)
    }) {
        LabVal("Visor panels", (if (auto) "AUTO · " else "") + "%02d / 15".format(bri.toInt()) +
            if (queued != null && conn == null) " · WAITING" else "")
        HudSlider(bri, {
            bri = it; dragging = true
            val now = System.currentTimeMillis()
            if (conn != null && now - lastSent > 120) { lastSent = now; scope.launch { MaskLink.brightness(it.toInt(), false) } }
        }, 0f..15f, steps = 14, enabled = !auto, onDone = {
            dragging = false
            if (conn != null) scope.launch { MaskLink.brightness(bri.toInt(), true) }
            else Pending.put(Pending.Key.Brightness, bri.toInt(), s.optInt("bright", -1).takeIf { it >= 0 })
        })
        if (auto) Hint("The light sensor sets this. Its range is in Lights & screen.")
        else if (conn == null) Hint("The mask is away: a change here waits and goes across when it's back.")
    }
}

private val SPEEDS = listOf(160 to "V.slow", 90 to "Slow", 55 to "Normal", 30 to "Fast")

@Composable
private fun SayPanel(conn: MaskLink.State.Connected?) {
    val scope = rememberCoroutineScope()
    val cfg by Cfg.data.collectAsState()
    @Suppress("UNUSED_EXPRESSION") cfg
    var text by rememberSaveable { mutableStateOf("") }
    var speed by rememberSaveable { mutableIntStateOf(55) }
    var once by rememberSaveable { mutableStateOf(false) }
    val online = conn != null
    fun send() {
        val t = text.trim()
        if (t.isEmpty()) { Toast.bad("Type a message first"); return }
        val cur = (MaskLink.state.value as? MaskLink.State.Connected)?.stats?.optString("anim")?.takeIf { it.endsWith(".json") }
        val back = cur ?: "default.json"
        val anim = Faces.textAnim(t, speed, if (once) back else null, cur) ?: run { Toast.bad("No panel layout yet"); return }
        scope.launch {
            val err = Faces.showBuilt(anim)
            if (err == null) Toast.ok(if (once) "Showing your text once" else "Showing your text") else Toast.bad(err)
        }
    }
    Panel("03", "Say") {
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            HudInput(text, { text = it }, "Type a message", Modifier.weight(1f), onDone = { send() })
            val kb = androidx.compose.ui.platform.LocalSoftwareKeyboardController.current
            val fm = androidx.compose.ui.platform.LocalFocusManager.current
            HudButton("Show", { send(); kb?.hide(); fm.clearFocus() }, kind = BtnKind.Out, enabled = online)
        }
        Gap(6)
        Seg(SPEEDS, speed, { speed = it })
        Gap(4)
        Seg(listOf(false to "Repeat", true to "Play once"), once, { once = it })
        Row(Modifier.fillMaxWidth().padding(top = 12.dp, bottom = 6.dp), verticalAlignment = Alignment.CenterVertically) {
            Caps("Quick phrases", Modifier.weight(1f))
            LinkBtn("Edit ›", { Nav.go("create") })
        }
        val filled = (0 until 6).filter { Cfg.phrase(it).isNotEmpty() }
        if (filled.isEmpty()) Note("No phrases saved yet. Edit adds them.")
        filled.chunked(2).forEach { row ->
            Row(Modifier.fillMaxWidth().padding(bottom = Hud.SegGap), horizontalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
                row.forEach { i ->
                    HudButton(Cfg.phrase(i), {
                        scope.launch {
                            val t = MaskLink.fetch("/phrase?slot=$i")?.trim()
                            if (t == "ok") Toast.ok("Showing \"${Cfg.phrase(i)}\"") else Toast.bad(t ?: "No mask")
                        }
                    }, Modifier.weight(1f), enabled = online)
                }
                if (row.size == 1) Spacer(Modifier.weight(1f))
            }
        }
        Hint("Scrolls across the mouth while the eyes keep the face. Repeat runs until you tap a face.")
    }
}

@Composable
private fun SoundsPanel() {
    val sounds by Soundboard.sounds.collectAsState()
    val playing by Soundboard.playing.collectAsState()
    Panel("04", "Soundboard", titleColor = Hud.Cyan, trailing = { LinkBtn("All ›", { Nav.go("sounds") }, Hud.Cyan) }) {
        if (sounds.isEmpty()) {
            Note("Sounds that play from this phone, with a tap or a remote button.")
            Gap(8)
            HudButton("+ Add sounds", { Nav.go("sounds") }, Modifier.fillMaxWidth(), BtnKind.Cyan)
        } else {
            sounds.take(6).chunked(3).forEach { row ->
                Row(Modifier.fillMaxWidth().padding(bottom = Hud.SegGap), horizontalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
                    row.forEach { snd ->
                        HudButton(snd.name, { if (playing == snd.slot) Soundboard.stop() else Soundboard.play(snd.slot) },
                            Modifier.weight(1f), if (playing == snd.slot) BtnKind.Cyan else BtnKind.Plain,
                            sub = if (playing == snd.slot) "■ STOP" else "%02d".format(snd.slot + 1))
                    }
                    repeat(3 - row.size) { Spacer(Modifier.weight(1f)) }
                }
            }
        }
    }
}

// ---- menu -----------------------------------------------------------------------------------

private val MENU = listOf(
    Triple("home", "Home", "Faces · brightness · say · sounds"),
    Triple("voice", "Voice & mic", "Through the phone · mouth mic"),
    Triple("create", "Create", "Face maker · screen designer · files · phrases"),
    Triple("lights", "Lights & screen", "Cheeks · auto-bright · status screen"),
    Triple("sensors", "Sensors & behaviour", "Boop · tilt · face changes · sleep · startup"),
    Triple("buttons", "Buttons & remote", "Presses · next face order · ESP-NOW remote"),
    Triple("phone", "Phone alerts", "Your personal phone's calls and texts · BittenOS Link"),
    Triple("system", "System & network", "Status · update · mask WiFi · this app"),
)
// Rave is the button at the top; the soundboard opens from home

@Composable
fun MenuScreen(link: MaskLink.State) {
    val a = LocalAccent.current
    val voice by com.bittenos.app.VoiceService.on.collectAsState()
    // The page the menu was opened from is marked, so you can see where you are
    val from = Nav.stack.getOrNull(Nav.stack.size - 2).let { when (it) { "behaviour" -> "sensors"; "network" -> "system"; else -> it } }
    HudColumn {
        Gap(6)
        MENU.forEach { (r, t, sub) ->
            val c = if (r == "rave") Hud.Pink else if (r == "sounds") Hud.Cyan else a
            val here = r == from
            Row(Modifier.padding(horizontal = Hud.Edge).padding(bottom = 6.dp).fillMaxWidth().heightIn(min = 50.dp)
                // Every screen opens on top of home, so Back always lands there
                .hudClick(pressed = 0.98f) { if (here) Nav.back() else { Nav.home(); if (r != "home") Nav.go(r) } }
                .background(if (here) accentDeep(a) else Hud.PanelBg, RoundedCornerShape(2.dp))
                .border(1.dp, if (here) a else Hud.Line, RoundedCornerShape(2.dp))
                .padding(horizontal = 14.dp, vertical = 8.dp),
                verticalAlignment = Alignment.CenterVertically) {
                if (here) { Box(Modifier.size(3.dp, 28.dp).background(a)); HGap(10) }
                Column(Modifier.weight(1f)) {
                    Caps(t, color = if (here) a else Hud.Text, size = 12.sp, weight = FontWeight.Bold, spacing = 0.14.em)
                    Caps(sub, color = Hud.Faint, size = 9.sp, spacing = 0.08.em)
                }
                Text("›", color = c, fontSize = 20.sp)
            }
        }
        Gap(8)
        val conn = link as? MaskLink.State.Connected
        Row(Modifier.padding(horizontal = Hud.Edge + 2.dp).fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Dot(if (conn != null) a else Hud.Amber)
            HGap(6)
            Mono(if (conn == null) "NO MASK" else if (conn.ownWifi) "ON MASK WIFI" else "SAME NETWORK · ${conn.host}",
                Modifier.weight(1f), color = if (conn != null) a else Hud.Amber, size = 10.sp)
            Mono((if (voice) "VOICE ON" else "VOICE OFF") + (conn?.stats?.let { it.optInt("wifiClients").let { n -> if (n == 1) " · 1 PHONE" else " · $n PHONES" } } ?: ""),
                color = Hud.Dim, size = 10.sp)
        }
    }
}

// ---- changes waiting for the mask ---------------------------------------------------------------

@Composable
private fun WaitingBar(connected: Boolean) {
    val list by Pending.list.collectAsState()
    val note by Pending.note.collectAsState()
    val asking by Pending.conflicts.collectAsState()
    var open by rememberSaveable { mutableStateOf(false) }
    LaunchedEffect(note) { if (note != null) { delay(4000); Pending.clearNote() } }
    note?.let {
        Row(Modifier.padding(horizontal = Hud.Edge).padding(bottom = 8.dp).fillMaxWidth()
            .background(accentDeep(), RoundedCornerShape(2.dp)).border(1.dp, LocalAccent.current, RoundedCornerShape(2.dp))
            .padding(10.dp)) { Caps("✓ $it", color = LocalAccent.current, weight = FontWeight.Bold) }
    }
    if (list.isEmpty()) return
    Column(Modifier.padding(horizontal = Hud.Edge).padding(bottom = 10.dp).fillMaxWidth()
        .background(Color(0xFF160F05), RoundedCornerShape(2.dp)).border(1.dp, Color(0xFF6A4E17), RoundedCornerShape(2.dp))) {
        Row(Modifier.fillMaxWidth().heightIn(min = 40.dp).hudClick(pressed = 0.99f) { open = !open }.padding(horizontal = 10.dp),
            verticalAlignment = Alignment.CenterVertically) {
            Caps("${list.size} waiting", color = Hud.Amber, weight = FontWeight.Bold)
            Mono(if (asking.isNotEmpty()) " · NEEDS YOUR ANSWER" else if (connected) " · SENDING…" else " · GO ACROSS WHEN THE MASK IS BACK",
                Modifier.weight(1f), color = Hud.Amber, size = 10.sp)
            Caps(if (open) "Hide" else "See", color = Hud.Amber, weight = FontWeight.Bold)
        }
        if (open) list.forEach { c ->
            Row(Modifier.fillMaxWidth().border(1.dp, Color(0xFF2A2010)).padding(horizontal = 10.dp, vertical = 8.dp),
                verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Caps(c.key.label, color = Hud.Text, size = 10.5.sp, weight = FontWeight.Bold)
                    c.base?.let { Mono("was $it${c.key.unit} on the mask", color = Color(0xFF8B7A55), size = 9.5.sp) }
                }
                Mono("${c.value}${c.key.unit}", color = Hud.Amber, size = 11.sp)
                HGap(8)
                Box(Modifier.border(1.dp, Color(0xFF3A2E14), RoundedCornerShape(2.dp)).hudClick { Pending.discard(c.key) }
                    .padding(horizontal = 10.dp, vertical = 8.dp)) { Caps("Discard", color = Color(0xFFC9A55A), size = 9.sp, weight = FontWeight.Bold) }
            }
        }
    }
}

/**
 * The mask's health check: a red row for each part that has stopped working, and an amber one for
 * a restart or a broken face file in the last half hour. Every screen shows it, under the header.
 */
@Composable
private fun HealthBar(connected: Boolean) {
    val report by MaskHealth.report.collectAsState()
    val gone by MaskHealth.dismissed.collectAsState()
    if (!connected) return
    val r = report ?: return
    val broken = r.parts.filter { it.failed }
    val notes = r.events.filter { e ->
        e.bad && e.ago < 1800 && e.key !in gone && r.parts.none { e.text.startsWith(it.name) }
    }
    if (broken.isEmpty() && notes.isEmpty()) return
    Column(Modifier.padding(horizontal = Hud.Edge).padding(bottom = 10.dp).fillMaxWidth(),
        verticalArrangement = Arrangement.spacedBy(6.dp)) {
        broken.forEach { p ->
            Row(Modifier.fillMaxWidth().background(Color(0xFF1C0B0B), RoundedCornerShape(2.dp))
                .border(1.dp, Hud.Red, RoundedCornerShape(2.dp)).padding(10.dp),
                verticalAlignment = Alignment.CenterVertically) {
                Caps("⚠", color = Hud.Red, size = 14.sp, weight = FontWeight.Bold)
                HGap(10)
                Column(Modifier.weight(1f)) {
                    Caps("${p.name} not working", color = Hud.Red, weight = FontWeight.Bold, maxLines = 2)
                    Note(p.why.replaceFirstChar { it.uppercase() }, color = Color(0xFFE3B0B0))
                    Mono("Retrying · ${p.retries} ${if (p.retries == 1) "try" else "tries"} · for ${agoText(p.forSec)}",
                        color = Color(0xFFC98A8A), size = 10.sp)
                }
            }
        }
        notes.forEach { e ->
            Row(Modifier.fillMaxWidth().background(Color(0xFF160F05), RoundedCornerShape(2.dp))
                .border(1.dp, Color(0xFF6A4E17), RoundedCornerShape(2.dp)).padding(start = 10.dp),
                verticalAlignment = Alignment.CenterVertically) {
                Caps("⚠", color = Hud.Amber, size = 14.sp, weight = FontWeight.Bold)
                HGap(10)
                Column(Modifier.weight(1f).padding(vertical = 10.dp)) {
                    // "Restarted because the power dipped: battery low or a cable loose" reads as a
                    // headline and the advice under it
                    val head = e.text.substringBefore(": ")
                    Caps(head, color = Hud.Amber, weight = FontWeight.Bold, maxLines = 2)
                    if (head != e.text) Note(e.text.substringAfter(": ").replaceFirstChar { it.uppercase() }, color = Color(0xFFD8C08A))
                    Mono("${agoText(e.ago)} ago", color = Color(0xFF8B7A55), size = 10.sp)
                }
                Box(Modifier.heightIn(min = 44.dp).hudClick { MaskHealth.dismiss(e.key) }.padding(horizontal = 14.dp),
                    contentAlignment = Alignment.Center) {
                    Caps("OK", color = Hud.Amber, weight = FontWeight.Bold)
                }
            }
        }
    }
}

private fun agoText(sec: Long) = when {
    sec < 60 -> "${sec}s"
    sec < 3600 -> "${sec / 60} min"
    else -> "${sec / 3600}h ${sec % 3600 / 60}m"
}

@Composable
private fun ConflictSheet() {
    val conflicts by Pending.conflicts.collectAsState()
    val cf = conflicts.firstOrNull() ?: return
    val scope = rememberCoroutineScope()
    val k = cf.change.key
    Sheet("${k.label} changed on the mask", {}, titleColor = Hud.Amber) {
        Note("While the app was away it was set on the mask itself (the web page, the button or the remote). Which one should it keep?",
            color = Hud.Text2)
        Gap(10)
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Stat("On the mask", "${cf.maskNow}${k.unit}", Modifier.weight(1f))
            Stat("Yours", "${cf.change.value}${k.unit}", Modifier.weight(1f), Hud.Amber)
        }
        Gap(12)
        Row(horizontalArrangement = Arrangement.spacedBy(Hud.SegGap)) {
            HudButton("The mask's", { scope.launch { Pending.resolve(k, keepMine = false) } }, Modifier.weight(1f))
            HudButton("Mine", { scope.launch { Pending.resolve(k, keepMine = true) } }, Modifier.weight(1f), BtnKind.Amber)
        }
    }
}

// ---- the mask's own pages, inside the app --------------------------------------------------------

@SuppressLint("SetJavaScriptEnabled")
@Composable
private fun WebPage(path: String) {
    val host = MaskLink.host
    Column(Modifier.fillMaxSize()) {
        Row(Modifier.fillMaxWidth().cutoutTop().padding(horizontal = Hud.Edge, vertical = 10.dp),
            verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            IconBtn(BackIcon, "Back", { Nav.back() }, LocalAccent.current)
            Caps(when {
                path.startsWith("/animator") -> "Face maker"
                path.startsWith("/screen") -> "Screen designer"
                path.startsWith("/docs") -> "How to use"
                else -> "The web page"
            }, Modifier.weight(1f), color = LocalAccent.current, size = 11.sp, weight = FontWeight.Bold)
        }
        if (host == null) {
            Note("This page is stored on the mask, so it needs the mask in reach.", Modifier.padding(Hud.Edge))
            return
        }
        AndroidView(factory = { c ->
            WebView(c).apply {
                settings.javaScriptEnabled = true
                settings.domStorageEnabled = true
                webViewClient = object : WebViewClient() {
                    override fun onPageFinished(view: WebView?, url: String?) {
                        // Leaving the face maker: the faces may have changed
                        kotlinx.coroutines.MainScope().launch { Faces.refresh() }
                    }
                    // The page's own process died (out of memory, a crash in the web engine). Unhandled,
                    // Android closes the whole app with it: step back out of the page instead.
                    override fun onRenderProcessGone(view: WebView?, detail: android.webkit.RenderProcessGoneDetail?): Boolean {
                        (view?.parent as? android.view.ViewGroup)?.removeView(view)
                        view?.destroy()
                        if (Nav.stack.last().startsWith("web:")) Nav.back()
                        Toast.bad("The page stopped · open it again")
                        return true
                    }
                }
                setBackgroundColor(android.graphics.Color.rgb(0x0B, 0x0F, 0x13))
                loadUrl("http://$host$path")
            }
        }, modifier = Modifier.fillMaxSize())
    }
}

