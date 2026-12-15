# Ideas for later

Things worth adding to the mask, parked here so they don't get lost. Roughly ordered by
value-for-effort within each group.

## The big one — masks other than this one

**Want:** BittenOS should drive any protogen face, not only the FurBitten 14-panel.

The layout already has a description — `data/visType.txt` — and both the web page and the virtual
tester parse it. **The firmware does not.** That is the crux. Everything on the mask that needs to
know where a panel sits has a number typed into `src/main.cpp` instead.

What is nailed down today:

| Where | What it assumes |
|---|---|
| `#define MATRIXESNUM 14` | fourteen panels, with `visorLedsNum` derived from it |
| `mawStrips[2]` | the maw is panels 8,9,10,11 and 5,4,3,2, the left one mirrored |
| `noseLeftPanel 7`, `noseRightPanel 6` | where the boop counter pops up |
| blink eligibility | "eye panels are the ones that are neither mouth nor nose" |
| every effect drawn across the maw | 32 columns of maw, 8 of nose |

Face files already carry `isMouth[]` per panel, so mouth-or-not is solved. What is missing is
everything else about a panel: which side it is on, whether it is eye, nose or maw, and which way
round it reads.

Roughly in order:

1. **Let the firmware read `visType.txt`.** It is already the single source of truth for where
   panels sit, already on the mask, already parsed by two other pieces of code. Panel count stops
   being a `#define`.
2. **Say what each panel *is*, not just where it sits.** visType gives geometry; nothing gives
   roles. Either extend it or add a small companion file — eye / nose / maw, left / right,
   mirrored or not. That one file would replace `mawStrips`, both nose defines and the blink rule.
3. **Make the effects measure the maw instead of assuming it.** The slot reels, the dino ground,
   the loading bar, the boop counter and the scrolling text are all sized to 32 columns today.
   They need to ask how wide the maw actually is. Faces drawn to this mask's dimensions
   would need generating per layout rather than shipping fixed.
4. **Face sets per layout.** A face is a list of panels, so it belongs to a layout.
   `tools/convert_mk2_to_14.py` already converts the stock 11-panel set to this one; that wants
   generalising to any-to-any, driven by the role file rather than by a hand-written table. The
   sets in `anims_original_11panel/` and `anims_14panel_v1/` are the test material for it.
5. **The face maker asks rather than assumes.** Done for the editor itself (2026-09-30): the
   Animator reads the mask's own `visType.txt`, and the standalone face maker has a Panel layout
   editor. Mirror drawing works out which panel faces which from the layout.

**Before starting:** the hard part is not the panel count, it is that "maw", "nose" and "eye" are
currently opinions held in C rather than data — step 2 decides how hard the rest is. There is
already a pattern to follow for layouts the firmware does not understand: several effects check
`panel[k] >= numOfSegm` and bow out rather than draw somewhere that does not exist, so an unknown
layout should lose its effects, not break.

## Outward screen inside the visor - parked

**Want:** a screen behind the visor near the top, facing out, playing animations. Bigger than the
stats screen. Leaning towards a **2.0" ST7789 IPS** (240x320, colour); a 2.42" SSD1309 OLED (128x64)
is the easy fallback, since u8g2 and the screen designer already drive that size.

- **SPI, on its own bus - never the I2C one.** The stats screen already stuttered the face pushing
  1 KB over I2C; a colour frame is 150 KB. The S3's second SPI host is free, so it gets its own,
  with DMA so a frame goes out without holding up the loop. Sharing the face panels' clock and
  data would stall them the same way, so it does not do that either.
- **Five wires:** VCC, GND, SCL (SPI clock), SDA (SPI data), DC. CS tied to GND (alone on its bus),
  RES tied high (software reset), BLK tied high (full brightness, wanted behind a tint anyway).
  The module's SCL/SDA labels are SPI, not I2C.
- **Pick adjacent free pins on the Gold Edition** so it is one straight ribbon, like the panels.
  The guide records only the HiLetgo header; a photo of the Gold Edition's labels is needed first.
- **Test behind the visor before buying more.** The tint swallows an LCD's spread-out light far more
  than the panels' point sources. A white screen at full backlight held behind it answers whether
  it reads from outside. Mount it where the visor is flattest.
- Still to decide: what it shows - GIFs uploaded from the page, the face scaled up, or emotes.

## Colour panels (WS2812) - noted, nothing planned

Two ways to get colour onto the face with WS2812 addressable LEDs, weighed 2026-10-03.

**14 small boards, same layout as now.** NCPlyn designed a 32 x 32 mm RGB 8x8 board as a same-size
replacement for the MAX7219 modules (v3: WS2812B-Mini, domed, 4-layer; v4: WS2812B-2020, square, cheaper,
needs a diffuser). The production files are in history (removed in 073d166) and restored locally only -
they are not in the repo. Every face, the face maker and the layout carry over, and the firmware still
has a WS2812 path behind `visorType`, with per-panel and per-pixel colour still parsed from faces. To
do: put colour controls back on the page, give `mawPush()` (slots, dino, boot bar) a WS2812 branch, and
redo the wake flicker and the face-change fade, which lean on MAX7219 registers. About EUR 4.50-8 a
board assembled at JLCPCB per his notes - and follow his solder-paste warning exactly.

**Two big panels, one per side.** 16x16 or 8x32 flexible WS2812 sheets: they bend with the visor and
wire with one data line a side, but at ~10 mm between LEDs a 16x16 side is 256 pixels against the 448
there are now, so faces get blockier, and every face is redrawn for the new grid.

**Either way, power is the cost.** WS2812 draws even when dark (~35 mA per 8x8 board, measured by
NCPlyn), so 14 boards idle near 0.5 A and run around 2.8 A in normal use, against about 0.6 A today.
Budget a stronger supply, thick wires to the panels, a brightness cap, and two data chains rather than
one so a refresh does not stall the loop.

For comparison, 2 x HUB75 64x32 P2.5 gives 2048 pixels a side at 2.5 mm, flat unless bought flexible,
with every face redrawn and a new driver.

## Rave mode - built (2026-10-02)

The top bar's equaliser button opens a small panel: pick **VU bar** or **Spectrum**, then **Start**.
While it runs the same button reads **Stop**, the icon stays lit, and switching looks applies at
once. The trace was simulated and dropped in favour of these two.

Why it is built the way it is, because none of it is obvious from the code alone:

- **It only takes the maw.** It is drawn in `setAllVisor()` beside speech and mouth bob, so eyes,
  nose, blinks, the boop counter and transitions all carry on underneath. The dino and the slots
  take the whole face over; this deliberately does not.
- **Auto-gain is the feature, not a refinement.** Music measured peak to peak sits near the bottom
  of its range and spikes once a beat - over a test clip, median 12 and peak 95 - so a bar scaled
  straight off it lies dead and twitches. Everything goes through a floor that follows the room, a
  peak that jumps up and sinks back slowly, and a curve shaped like hearing.
- **A quiet room has to stay dark,** and this one measures a swing of 0. At raw counts a gain keen
  enough to wake a quiet bar also wakes silence; `RAVE_GATE` and the two minimum peaks are what stop
  that. The firmware's maths was ported line for line into `sim_rave.py` and checked on raw counts
  before it was written: silence dark in both modes, quiet talking showing, music filling the maw,
  bass at the nose, and the hand-written FFT within 1e-13 of numpy.
- **Every sample is kept now.** `micCollect()` used to take 64 samples and leave the rest, and
  threw away a short read entirely. It drains the DMA each call, which an FFT needs - a block with a
  hole in it is a spectrum of the hole - and which also makes Speech see every sample.
- **The screen says RAVE MODE once and then stops.** Your idea, and it is a real saving: a picture
  that never changes means `screenTick` pushes nothing at all, and the OLED blit is the one thing
  already proven to stutter the face.
- **Speech stays separate.** Rave listens whether or not Speech is on, and with only rave on the
  mouth never decides it is talking. It ignores the Speech calibration entirely - quiet and loud
  gates tuned for a voice inside the mask are wrong for music across a room.
- **Use mic off reads nothing.** A made-up groove drives the maw instead - a wave rolling out
  from the nose, the bass thumping at 120 bpm - writing the same levels the mic path writes, so
  the drawing cannot tell. While rave runs, who reads the mic is rave's call alone, because Speech
  cannot show anything on a maw rave owns. The only exception is a calibration asked for by hand.
- **The eyes are the face's.** Any face can be the eyes of a rave: change faces mid-rave and only
  the eyes change. Boop it and the eyes go boop and the counter pops on the nose.

Still to try on the real mask, since the virtual tester has no ears: whether `RAVE_VU_MIN_PEAK`
and `RAVE_SPEC_MIN_PEAK` suit real music at a real distance, and how much current a busy spectrum
draws at high brightness - feed the panels from the supply rather than the board pin for that.

## Cheek strip - built (2026-10-07)

Fitted and working: 20 WS2812B (10 a side) in one chain, **data on GPIO 18** (not 8 - the wire was
traced to 18 on the bench), 5V and GND from the fan's own PSU with the grounds bonded to the board.
FastLED's RMT path drives it; a hand-timed fallback lives on `/strip?drv=1`.

Built: blush on a boop (flare out from the snout, then the cheeks hold and cool), a DJ-style audio
meter in rave mode (green/yellow/red with a falling peak mark), a resting glow, manual brightness
with no cap, and a Cheek strip section on the settings page.

Still to do:
- [ ] **Confirm the chain layout.** Press Show ends: green should be at the snout, red at the ear,
      on both sides. Flip the per-side reverse switches until it is.
- [ ] **Speech meter** - fill out from the snout with mic level, alongside the maw.
- [ ] **Scanner** - a comet bouncing snout to ear.
- [ ] **Rainbow flow** - colour rolling back from the snout tip.
- [ ] **Sleep breath** - a slow dim blue under the eyes (the strip currently just goes dark asleep).
- [ ] **Status pings** - e.g. remote paired: two green pulses out to the ears.
- [ ] **Per-face blush** - which faces blush, rather than all of them.

## Voice through the JBL Clip 3 - three routes, nothing bought (updated 2026-11-19)

Separate from the mask: nothing has to connect to the ESP32.

**Route D - the mask's own mic over WiFi. BUILT 2026-11-19, not yet measured.** The user's call,
and a better argument than the ones above: the SPH0645 is already in the mask, so this needs no lapel
mic, no second microphone and no wire down the body. The mask sends raw 16-bit PCM down a WebSocket
to the control page, which plays it through an AudioWorklet and out the phone's headphone socket.
No app to install - a browser cannot take raw UDP, but it can take WebSocket PCM. The page shows the
delay it is actually costing, so Route B's measurement comes free with it. Expected 70-200 ms, which
is worse than a wire and much better than Bluetooth; the wide range is Android's output stage, and
only the A50 can settle it. Settings: voice gain, and a Smoothing picker for the jitter buffer.

*Native Android app: BUILT 2026-11-19 (BittenOS-App/), not yet on the A50.* Same mask, same mic,
same aux lead - only the phone end changes. What it would buy, in order of how much it matters:
1. **Keeps playing with the screen off / phone in a pocket.** A browser tab gets throttled or killed
   when the phone locks; an app with a foreground service does not. Probably the biggest real win.
2. **Android's fast audio path (Oboe/AAudio, low-latency mode).** Chrome's Web Audio output often
   adds 40-150 ms on a mid-range phone; Oboe on the A50 is more like 20-40 ms. The page's Delay
   readout already shows this part separately ("output") - that number is exactly what an app saves.
3. **UDP instead of the WebSocket.** TCP stalls everything behind one lost packet; UDP just skips
   it, so the jitter buffer can drop from 60 ms to ~20-30 ms. Firmware would send UDP alongside.
Not changed by an app: the mask's 32 ms chunk (that is a firmware constant, tunable either way).
Rough total: page ~100-200 ms -> app ~40-70 ms. Cost: Android Studio, a sideloaded APK, a second
thing to maintain. Decide only after reading the Delay line on the A50.
The user chose a fully native app, with the page kept as the backup; whether the page follows
the coming UI redesign is undecided. Built: auto-detect of the mask's WiFi, faces, brightness,
panels, sleep, rave, and UDP voice as a foreground service. Not built yet: every other setting
(they are still on the page, under More). Those wait for the redesign.

**The one constant: never Bluetooth.** A BT mic cannot pair to the Clip 3 (both are endpoints), and
going by phone over A2DP costs 150-250 ms. The Clip 3 is BT 4.2/SBC, so there is no low-latency
codec to switch on - it is not a setting, it is the radio. ~200 ms happens to be the worst possible
delay for hearing your own voice (the disruptive band is 175-200 ms), which is why every route below
ends in the Clip 3's built-in 3.5 mm AUX lead instead.

**Route A - 2.4 GHz wireless headset mic -> Clip 3 AUX. ~10-20 ms. Still the best end state.**
No phone, no app, no wire running down the body. ~GBP 25-40.
- When buying: headset/boom style (less feedback than a lav inside the mask); a 3-contact TRS
  3.5 mm receiver output, not phone-style TRRS; an output volume control on the receiver (the Clip 3
  has no gain of its own). Search "wireless headset microphone 2.4G 3.5mm receiver".
- Later, optionally: a small voice changer box between the receiver and the Clip 3 for the robot voice.

**Route B - the Galaxy A50 as the amp. ~20-80 ms, and GBP 0 to find out (2026-11-19).**
The A50 has a 3.5 mm jack and the Clip 3 has its own lead, so the whole thing can be tested with
parts already owned. Worth doing FIRST, because it answers "do I even like hearing myself amplified,
and what does the delay feel like" before GBP 30 is spent on Route A.
- Test order: plug the Clip 3's own cable into the A50; turn **Dolby Atmos off** (Settings > Sounds
  and vibration > Sound quality and effects - Samsung's post-processing adds buffering); install a
  guitar amp app (Tonebridge, Deplike) on a clean preset and talk at the phone's own mic. Those apps
  are built for live monitoring, so unlike Play Store "megaphone" apps they use the low-latency path.
  **OboeTester** (Google's own, free) gives the actual millisecond figure.
- Google's own numbers: ~20 ms round trip on the low-latency path, **205 ms without it** - same
  phone, factor of ten. Average across popular phones was 39 ms in 2021. The A50 is a 2019
  mid-ranger (Exynos 9610, Android 11), so expect 40-80 ms rather than the 20 ms headline. Still
  well under the band that bothers you, but measure rather than hope.
- If kept: a TRRS splitter (~GBP 5) + lapel mic (~GBP 10). The single 3.5 mm jack does mic in AND
  line out at once, which is the whole reason this works on one port.
- **Quiet advantage over A and C: the phone is already the mixer.** Music and voice get combined in
  software and leave down one wire, so there is no summing cable and music can duck under speech.
- Costs: the app has to stay running and the phone awake; and since the A50 is joined to the mask's
  AP there is no internet while worn, so music must be local files or offline Spotify.

**Route C - amp inside the mask -> AUX by wire. ~0 ms.** MAX9814 mic amp (~GBP 4, has auto gain).
Needs a passive 2-into-1 summing cable (~GBP 5) to keep phone music, because plugging AUX in cuts
the Clip 3's Bluetooth off. Only worth it if B feels laggy and A's GBP 30 is not wanted. This is how
commercial fursuit voice amps work, and the wire is exactly why.

**CHOSEN (2026-11-21): Route E - speaker amp built into the mask, fed by the mask's own mic. ~5-10 ms.**
After measuring the app over Bluetooth on the A50 (Select 4 Go): buffer 28 ms, Bluetooth output
254 ms, codec already SBC, A2DP offload switch greyed out - nothing left to tune. The user wants the
literal simplest option and it must all live in the mask: take the mask off and it still works, no
belt pack or wire to the body (a waist amp was offered and turned down). The user does the mounting.
- Parts: one MAX98357A I2S amp board (~GBP 5) + a small 4-8 ohm speaker (2-3 W, ~28-40 mm).
- Wiring, 5 wires: VIN 5 V, GND, BCLK -> GPIO 4 and LRC -> GPIO 6 (shared with the SPH0645, same
  I2S port in full duplex, so no second clock), DIN -> a free pin (11 = J1 pin 17, or 7).
- Firmware (not written yet): add a TX channel on I2S_NUM_0 next to micRxChan, pass mic samples
  straight through with a volume and a noise gate, on/off + volume on the page and in the app.
- Speaker facing out through the mesh, away from the mic; feedback is the limit. Peaks ~0.6 A at 5 V.

**Feedback is the real limit, not latency.** Speaker on the hip or chest facing away, tight-pattern
headset/boom mic rather than an open lav, gain no higher than needed. Testing with the phone's own
mic next to the speaker will howl - that is physics, not a fault.

Later, optionally: put the ESP32 in the audio path (INMP441 I2S mic in, PCM5102 or MAX98357A out,
~GBP 10, +5-15 ms and inaudible) for pitch shift, a radio-crackle gate or a vocoder - and the maw
would then animate off the exact samples being played, rather than guessing alongside them.

## Headpat detection - capacitive, nothing bought (2026-11-06)

Wanted: detect a hand on the top/back of the head. Two mountings were on the table (user, 2026-11-06):
**(a)** firing backwards above the visor, or **(b)** under a 3D printed shell and fur.

**Mounting (b) rules out everything optical.** Printed plastic blocks 940 nm and fur blocks line of
sight, so a ToF under there reads the shell as a solid object a few mm away, permanently. Only
capacitive works there - plastic and fur are both just dielectrics.

- [ ] **The ESP32-S3's own touch channels - try this first, it is free.** The S3 has 14 capacitive
      touch inputs on GPIO 1-14, so a copper foil pad and a wire may be the whole bill of materials.
      Free in that range on this mask: **1, 7, 8, 11** (7 is the unused WS2812 visor pin, 8 the old
      SDA, 11 the spare at J1 pin 17) and **2** in practice (`T_in`, for a KY-032 never fitted).
      Five possible zones - top, back, each side - so a headpat could be told from an ear scritch.
      **Risk:** S3 touch is noisier than a dedicated chip and there are 14 MAX7219s plus a WS2812
      strip switching nearby. Needs a tracked baseline and filtering. Costs one wire to find out.
- [ ] **MPR121 (0x5A) - the fallback** if the built-in touch is twitchy. Same pads, same mounting,
      proper filtering and auto-baselining, 12 channels, ~GBP 6, on the I2C bus already there.
- [ ] **VL53L1X (0x29) - only for mounting (a)**, firing backwards above the visor. Aims properly,
      4 m, works in the dark, narrowable field of view. Needs a **clear aperture** - a hole, not a
      covered window - and gating to a distance band (~5-40 cm) or it will see ceilings and walls.
      Behind any cover it also needs crosstalk calibration, a baffle between emitter and receiver,
      and an air gap. The one thing it gives that capacitive cannot is **anticipation**: knowing a
      hand is coming before it lands.
- Rejected: **anything thermal** (AMG8833, MLX90614, MLX90640). Body heat is far infrared, 8-14 um,
  and plastic is *completely* opaque at that wavelength - thermal sensors need a germanium or
  silicon window, not thin plastic. A hole would not even do it. The AMG8833 also clashes with the
  BMI270 address.
- Rejected: **cheap mmWave radar** (LD2410, LD2450, MR24HPC1). Radar genuinely does pass straight
  through a printed shell and fur, which is the property wanted - and UART rather than I2C is no
  blocker, since the S3 can put a UART on any free pin and only RX is needed. It fails on what it
  is good at: ~6 m range with ~0.75 m distance gates, built to find people in rooms. The wearer's
  own head is centimetres away permanently and every passer-by registers. It cannot tell a hand on
  the head from a human in the building.
  The exception is the **Acconeer A121 / XM125** - sub-cm through plastic, has an I2C interface -
  but ~GBP 40-50, harder to source and far more work. Noted, not planned.
- Not possible: a second APDS-9930. Its address is fixed at 0x39.

**Firmware groundwork that already exists:** `Adafruit VL53L1X` is in `lib_deps` and `src/main.cpp`
can already drive one - but as an *alternative* boop sensor (`boopMode "VL53L1X"`), not as a second
sensor. Running one alongside the APDS-9930 for headpats would reuse that object, since both would
want 0x29 anyway and only one can be active.

**No hole is workable for the ToF** behind the visor: the boop code already solves the same problem
for the APDS - a sensor behind a visor always sees its own IR coming back and that level drifts, so
it tracks a resting level and calls a boop a *change* from it. Same trick suits the ToF. Keep a
2-3 mm air gap and put a baffle (black tape or foam) between the emitter and receiver windows. The
residual risk is that severe crosstalk makes it report "no target" rather than a varying number,
which no baseline tracking can rescue.

**Recommendation:** capacitive under the shell and fur. Hidden, no hole, lighting irrelevant,
multiple zones, and a headpat is a touch rather than a distance.


## Headpat detection - SUPERSEDED, kept for the crosstalk working (2026-10-06)

> Superseded by the capacitive section above (2026-11-06), which reaches the opposite conclusion
> after the user ruled out cutting a hole. Kept only because the VL53L1X crosstalk analysis would
> matter if the ToF ever came back.

Wanted: detect a hand near the top/back of the visor, on the existing I2C bus (GPIO 9/10), with no
reliance on ambient light. Bus already holds 0x39 APDS-9930, 0x68/0x69 BMI270, 0x3C OLED.

**Mounting (user, 2026-10-06): behind the thin plastic of the visor, aimed slightly backwards and
mostly up. NOT under the fur.** That rules the fur objection out and makes it a directional job.

- [ ] **VL53L1X time-of-flight (0x29) - the pick.** Aims: a real cone, with the field of view
      narrowable in software so a shoulder or wall doesn't trip it. 4 m range, so it sees a hand
      approaching rather than only landing. Fires its own 940 nm laser - works in total darkness;
      sun shortens range but doesn't blind it. ~GBP 12, no address clash. Optional interrupt could
      use GPIO 11 (the one spare pin).
      **Evidence the visor passes IR:** the Ambient light readings already come through the tinted
      visor, and the setup guide notes it passes infrared far better than visible light - same band.
      **The real problem - crosstalk.** Behind a cover, some of its own laser reflects off the inner
      face of the plastic back into the receiver and reads as an object right in front. Looks like a
      dead sensor. Fix all three: (1) 2 mm+ air gap, plastic must not touch the chip; (2) a baffle
      between emitter and receiver - black foam or tape across the middle of the chip, the big one;
      (3) run the library's crosstalk calibration once with the plastic in place, at setup.
      Escape hatch: a 2 mm hole in the plastic behind the sensor removes the problem entirely.
- [ ] **MPR121 capacitive (0x5A) - fallback**, if the visor tint turns out to block IR. Plastic is
      only a dielectric spacer, so it needs no aperture at all. Loses the aiming and the range (a
      hand within a few cm, not metres) and senses in all directions, so the wearer's own head
      behind the visor is part of what it sees - auto baseline handles a still head. 12 channels =
      zones. ~GBP 6. Noise from the MAX7219 drivers and the WS2812 cheek strip would need bench
      testing. Bonus: the same board could later do a snout boop pad, better than IR on dark fur.
- Rejected: **AMG8833 thermal (0x68/0x69)** - sees body heat with no light, but ~GBP 25 and clashes
  with the BMI270 address.
- Not possible: a second APDS-9930. Its address is fixed at 0x39.

## Done

- [x] **Face manager** — Manage button on the Faces card, with Rename and Delete per face.
- [x] **Face transitions** — a dip to black when the face changes, switchable under Features.
- [x] **Add to home screen** — manifest and icons. Fullscreen on iOS; on Android it stays a
      browser shortcut, because a service worker can't register over plain HTTP to an IP.
- [x] **Boop counter** — counts, pops up on the nose once the paw moves away, resettable.
- [x] **Light-confirmed boops** — the light sensor's shadow has to agree with proximity.
- [x] **Auto-brightness** (2026-09-15) — Blank, Hybrid and Live methods, check interval,
      Lowest/Highest clamps, and dark/bright calibration points.
- [x] **Status screen** (2026-09-16) — SSD1306 fitted, with a layout designer on the mask itself
      at `/screen.html` saving to `data/screen.json`, drawn by `src/screen.cpp`.
- [x] **Microphone** (2026-09-17) — SPH0645 digital mic on I2S (BCLK 4, DOUT 5, LRCL 6), after the
      analog MAX4466 was defeated by panel supply noise. Peak-to-peak measurement, noise floor
      measured rather than guessed, level meter and Mic test in Settings.
- [x] **Idle blinks** (2026-09-16) — Blinks setting picks the face's own or the mask's, with a
      per-face "the mask may blink this face" tick box in the designer. The mask's own blink was
      broken until 2026-09-18: the step counter turned around at 4 instead of counting through, so
      it ticked 3,4,3,4 forever, the lids shut to a line and the redraw check then stopped
      repainting. Also repaced from a 108 ms twitch to 450 ms, matching default.json's own blink.
- [x] **Mic widgets on the screen** (2026-09-18) — a bar that fills with how loud you are and marks
      where the mouth starts moving, a mic icon that fills in while you talk, and a value source for
      the number. Added `speaking` / `notSpeaking` conditions for elements and whole pages.
- [x] **Boop milestone screen page** (2026-09-18) — an `On a boop milestone` condition, bounded by
      `boopPhase()` so it lasts the celebration rather than until the next boop.
- [x] **Quick phrases** (2026-09-16) — six saved messages rendered by the firmware itself, so a
      button press works with no phone nearby.
- [x] **Screen pages** (2026-09-16) — up to eight, rotation or condition-triggered with linger.
- [x] **Mouth shapes from volume** (2026-09-16) — several mouth drawings picked by loudness.
- [x] **Boop milestones** (2026-09-16) — every Nth boop plays a chosen face.
- [x] **Configurable button** (2026-09-16) — short, double and hold each set separately.
- [x] **Clock** (2026-09-17) — time from whichever phone opens the page; blinks 00:00 until told.
- [x] **Wake-up flicker** (2026-09-17) — panels stutter back on one at a time after a deep sleep
      and at power-on, with picture tearing. CRT or fluorescent-tube styles.
- [x] **Join a network** (2026-09-17) — AP_STA: keeps its own access point and also joins a phone
      hotspot or house WiFi, so the phone keeps its internet. mDNS, IP as a screen source.
- [x] **BLE command set** (2026-09-17) — status, face, brightness, displays, sleep, phrase, screen
      page, warm-up, speech on the existing ffe0/ffe1 profile, plus an MTU fix that stops the face
      list truncating for the physical remote. Off by default. A Web Bluetooth page exists in
      `tools/ble_control.html` but was parked: it needs https hosting to be useful.

**Removed deliberately:** sleep easing (dim down before sleep, climb back on wake). It read as the
mask dying rather than dozing off, so it came out on 2026-09-17. Deep sleep stayed.

## Googly eyes and a face fan - researched, nothing built (2026-12-12)

Write-up with a simulation on the real 16x8 eyes: https://claude.ai/artifact/D6MYptFf1vuBPPMoMxMdrG
(sim script: scratchpad googly_sim.py, not in the repo).

- [ ] **Googly eyes** from the BMI270 already fitted. The pupil is a loose disc in an oval rim:
      it feels minus the accelerometer reading, with drag and an elastic bounce, and each eye gets
      slightly different numbers so they drift apart. Needs: read the IMU at 100 Hz instead of every
      100 ms (the chip already samples accel at 100 Hz and gyro at 200 Hz, gyro enabled, unread),
      split the reading into steady (gravity, ~60 px/s^2 per g) and jolt (~900 px/s^2 per g: a
      head shake is fast but tiny, real physics moves the pupil 1/7 pixel), draw the four eye panels
      only (inverse of rave), take the axes from the saved Idle/Left tilt poses, switch in menu
      Games & eggs + web + button action. Two looks: rim + pupil, or pupil only inside the current
      face. imuFails >= 10 would then be 0.1 s, so retune it.
- [ ] **Gyro extras:** nod = happy, shake = annoyed; head-bang thump in rave; eyes lead a head turn;
      spin flings googly pupils outward. Step counter / walking detection are on-chip too.
- [ ] **Light-reactive:** a flash makes the face squint; in the dark googly pupils dilate.
- [ ] **Face fan** (user wants air on their face for sweat): Noctua NF-A4x10 5V (0.05 A; PWM version
      0.07 A), low in the snout aimed at cheeks/mouth, outside-air holes behind it, on the existing
      fan's 5 V supply. Biggest risk is wind noise on the SPH0645 mic, then vibration on the BMI270
      (use Noctua's rubber mounts, not the sensor's piece). Speed control optional: GPIO 11 through a
      2N7000/AO3400 to the blue wire (fan pulls it to 5 V), 25 kHz LEDC, Off/Low/Med/High in menu
      Features. Would pair with an SHT40/45 humidity sensor (I2C 0x44) to speed up when sweating.

## HUB75 colour face as an alternate face - researched, nothing bought (2026-12-12)

**Want:** RGB HUB75 panels as a second face the user can swap to, reusing the cable that already
comes off the board (CLK GPIO 12, CS 13, DIN 14, 5 V, GND), with a fully custom holder because no
bracket for them exists.

- **Direct drive is out:** HUB75 needs 13 signal wires (R1 G1 B1 R2 G2 B2, A-D/E, CLK, LAT, OE)
  against the 3 data wires there are, and the board's 5 V rail cannot feed them.
- **Plan: a display brain on the panel.** An Adafruit Matrix Portal S3 (ESP32-S3) plugs straight
  onto the panel's HUB75 socket and runs ESP32-HUB75-MatrixPanel-DMA. The main board stays the brain
  and streams finished frames down the existing CLK/CS/DIN cable (SPI, the Portal as receiver), so
  the swap is unplugging the MAX7219 chain and plugging the Portal in. A firmware setting picks
  MAX7219 or HUB75 output. ESP-NOW (no data wire at all) is the fallback.
- **Panels:** the usual protogen layout is 2 x 64x32, one a side (P2.5 = 160 x 80 mm, P3 = 192 x 96
  mm); size is picked from the visor measurements.
- **Power is the real cost:** panels need their own 5 V supply (several amps possible at full
  white; protogen faces at low brightness are far less). Thick leads, separate from the board's 5 V.
- **Faces:** new RGB faces on a 128 x 32 grid. The current faces can be upscaled as a stopgap.
- **Holder:** modelled in code and sent as STL + preview pictures. Needs from the user: the head
  base's name or STL if it is a printed kit, visor inner measurements (width, height, depth of
  the curve), a cardboard/contour-gauge tracing of the inner curve photographed flat beside a ruler,
  photos of the current bracket and its mount points, and their printer's bed size. A phone
  photogrammetry scan (RealityScan, KIRI Engine; no LiDAR needed) helps for the shape of the head
  but is not accurate enough on its own, and a glossy visor scans badly.
- **From the user's photos (2026-12-13):** each side is a FLAT printed black plate (eye 2 modules,
  cheek strip, maw 4 modules, nose module on the angled front piece), ending at the round ear ring.
  Scaled off the 32 mm modules, the usable flat area is roughly 160-170 mm long x ~110 mm tall a
  side, so one 64x32 P2.5 (160 x 80 mm) a side is the likely fit; P3 (192 x 96) looks too long, P2
  (128 x 64) is the safe fallback. The plan is a new plate per side that screws to the panel's M3
  posts and reuses the old plate's attachment. KIRI scan (user's account) is coarse and includes the
  floor: shape only. Still needed: how the plate is attached, tape measurements of the plate, the depth
  from the plate back to the foam/face, and the head's STL source if it is a printed kit.

## Funnies — for the heck of it

**The rule these are judged by:** a joke needs an audience, and the audience only ever sees the
**visor**. The inside screen is the wearer's instrument panel, not a stage — a bouncing DVD logo on
it was suggested and rejected on exactly that ground. Anything meant to be funny goes on the face.

- [x] **Boop sass** (2026-09-25) — boop it too fast and it pulls a face at you. The count, the
      window and the face are all settings under Boop counter, and 0 turns it off. A long flurry
      sasses every fifth boop rather than sticking, so the ordinary boop face comes back in
      between and it reads as a reaction. A milestone outranks it.
- Boop rank announcements: **dropped** (2026-09-25), not wanted.
- [x] **Fake boot sequence** (2026-09-18) — a framed bar along both maws, filling outward from the
      nose, stuttering rather than creeping. Runs alongside the wake-up flicker rather than after it.
- [x] **Chrome dino game** (2026-09-18) — on both maws, mirrored. Start from the System tab, the
      mask's own button jumps while it runs. Score and best kept.

## Being done by hand, not by me

- **Speech-reactive screen page** — the `speaking` condition is in and verified at page level; the
  page itself is being designed in the screen designer.

## Decided against — do not suggest these again

- **Sleep easing** — dimmed down before sleep and climbed back on waking. Read as the mask dying
  rather than dozing off. Removed 2026-09-17; deep sleep stayed.
- **Per-face settings** — mouth bob, transition speed or brightness per face. Declined 2026-09-17:
  a lot of machinery for the payoff.
- **Live face preview on the screen** — a downscaled copy of the visor on the SSD1306. Declined
  2026-09-18. It would be ~190 lines across seven files and, at 80x24 on a mono screen, would
  almost certainly read as noise. The diagnostic argument for it (spotting a dead panel without a
  mirror) does not apply — that is not a worry here.
- **Shout trigger** — a loud noise switches to a surprised face. Declined twice.
- **Bouncing DVD logo screensaver** — suggested as a joke, rejected because the inside screen has
  an audience of one. See the rule at the top of Funnies.

## Needs parts — closed for now

**No more hardware is going on this mask** (decided 2026-09-17), so everything below is parked
rather than planned. Kept only so the reasoning is not lost if that ever changes.

The fan is gone for good (decided 2026-09-22): it runs from its own supply, the PWM wire is not
going back on, and the fan curve idea went with it. GPIO 13 is NOT free any more: it became the
panels' CS line in the rewire. GPIO 11 (J1 pin 17) is the spare.

- [ ] **Remote** — decided against the stock BLE remote project for now. Two routes: a bought
      BLE camera-shutter clicker (cheap, two buttons, must be Bluetooth 4.0/BLE since the S3 has no
      classic Bluetooth), or an ESP32-C3 SuperMini sending ESP-NOW (a few dollars, any number of
      buttons, instant, no pairing). ESP-NOW is the better mask remote.
- [ ] **INA219 power monitor** — real watts on the System tab, and a sane ceiling for
      auto-brightness's Highest setting. The OLED code already has a slot for it.
- [x] **Settings menu on the inside screen** — BUILT 2026-12-10 (not flashed). Tap-then-hold opens it
      (also a "Inside-screen menu" button action for the remote). Press = next, hold = pick, closes after
      20 s and saves. Texts, Rave mode, Games & eggs, Features, Brightness, Panels. Texts and calls no
      longer take the button when they arrive; tap-then-hold opens them. Still to add if wanted: face
      rotation, sleep times, connections, restart.
- [ ] **Full app over Bluetooth (maybe)** — not sure yet. Move the full app's everyday controls
      (faces, brightness, switches, settings, status, health) onto the Bluetooth link Link uses, so
      the protogen phone keeps its normal internet instead of sitting on the mask's WiFi. WiFi only
      for mask updates (1.5 MB), the face maker / screen designer pages, and face previews' first
      download. Mic voice fits too (ADPCM ~8 KB/s, as dictation does). Watch: one radio shared by
      WiFi, BLE and the ESP-NOW remote; the browser web page still needs WiFi.
- [ ] **Face piece in real CAD (later)** — the 3D-printed face piece is built as a mesh in Python
      code. Move it to build123d (OpenCascade) so tabs, fillets and chamfers are proper CAD features
      and there is a STEP file to edit in Fusion 360 or Onshape (handy for the HUB75 version). Hard
      part: turning the scan-based curved face into a smooth CAD surface. User said "not yet" 2026-12-15.
