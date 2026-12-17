# HEM Elite Rack: the complete manual

Free plugins from The Hybrid Elite Mafia. Each one does one job, and every knob, button and meter on its plate
really works. This one manual covers all of them.

**Batch 1:** Parametric EQ, Master Limiter, Sub-Bass & 808 Architect, Transient Shaper, MixBond, Tape Saturator,
LevelPilot.
**Batch 2 (0.3.0):** Compressor, VCA Compressor, Optical Compressor, Tube Compressor, Analog Tube Saturator,
Stereo Delay, Reverb.
**Batch 3 (0.4.0):** EQ 6-Band, Dynamic EQ 6-Band, Dynamic EQ 8, Tube Preamp, Vocal Doubler, ThroatShift,
Lead Suite.
**Batch 4 (0.5.0):** Stereo Phase Lab, S.I.P.A, V.P.R.A, VoiceCircuit Channel, VoiceCircuit Resynth,
AirEmber, BandCouncil.
**Batch 5:** BassBeacon, EchoForge, BusFoundry, DrumKey, BandMotion, ChamberPlate, ChoirForge.
**Batch 6:** EmberStrip, GlowLevel, HitContour, ImpactCrown, ImpactGuide, MasterCouncil, MonitorSphere.
**Batch 7:** StrikeClamp, VoicePress, SilkContour, MotionField, ReelAura, PeakCitadel, ToneCompass.
**Batch 8:** StemCouncil, StackLock.

**New in version 0.6.0: every plate is done.** Batches 5 to 8 add 23 plugins (chapters 29-51), 51 in all. Each
batch comes in its own zip (`HEM_Elite_Rack_Batch1_win.zip` up to `..._Batch8_win.zip`) so the downloads stay
small; install all eight.

**Since version 0.2.0:** every plate uses photoreal 3D controls (knobs, faders, buttons, lights and VU meters
rendered in Blender), a double-resolution frame that stays sharp on 4K and 200 % screens, and smoky glass with the
circuit board faintly behind it. Every dial and slider **starts at 0** unless the job needs a set value (a
frequency, a time, a ratio, MIX at 100 % on compressors, the limiter's -1 dB ceiling). So a fresh plugin does
nothing until you turn something up. On the delay and the reverb, **MIX starts at DRY**: turn it up to hear them.

---

## Part 1. Install (Windows, 64-bit and 32-bit)

Each plugin is a folder ending in `.vst3`, for example `HEM_MixBond.vst3`. One folder holds both the 64-bit and the
32-bit version, and your DAW picks the right one by itself.

### The easy way: let Claude on your PC do it
Open `INSTALL_PROMPT_FOR_PC_CLAUDE.md` (it comes with the zip), copy all of it, paste it into Claude on your Windows
PC and send it. Say yes when Windows asks "allow changes". Then do the "find them in your DAW" step below.

### By hand
1. Unzip every `HEM_Elite_Rack_Batch<N>_win.zip`.
2. Copy every `HEM_....vst3` folder into `C:\Program Files\Common Files\VST3`.
   Windows asks for permission; click **Continue**.
3. Open your DAW and let it find the new plugins (next section).

### Find them in your DAW
| DAW | What to do |
|---|---|
| **Audacity** | **Effect > Plugin Manager** (in older versions, **Add / Remove Plug-ins**). Select the new HEM entries, click **Enable**, then **OK**. Restart Audacity. They show up under **Effect > Hybrid Elite Mafia**. |
| **FL Studio** | **Options > Manage plugins > Find more plugins** (or **Find installed plugins**). Tick the star next to each HEM plugin so it shows in your list. Add one to a mixer insert slot. |
| **Reaper** | **Options > Preferences > Plug-ins > VST > Re-scan**. Then **FX** on a track and type "HEM". |
| **Ableton Live** | **Preferences > Plug-ins**: turn on **Use VST3 Plug-in System Folders**, then **Rescan**. They appear under **Plug-ins > Hybrid Elite Mafia**. |
| **Cubase / Nuendo** | They are found at start-up. If not: **Studio > VST Plug-in Manager > Rescan**. |
| **Studio One** | **Options > Locations > VST Plug-ins > Reset Blocklist**, then restart. They appear under **Effects > Hybrid Elite Mafia**. |

### Side-chain plugins
MixBond, Transient Shaper, LevelPilot, the Sub-Bass & 808 Architect, the Compressor, the VCA Compressor, the
Optical Compressor, Dynamic EQ 8, ThroatShift, VoiceCircuit Resynth, BandCouncil, BandMotion, BusFoundry,
ToneCompass and StemCouncil have a second input called **side-chain**:
another track (usually the kick or the beat) can control them.
- **FL Studio:** on the track you want to feed in, right-click the send knob to the target mixer track and choose
  **Sidechain to this track only**. Then, in the plugin's wrapper menu, under **Processing**, set the input port of
  the side-chain to that track.
- **Reaper:** on the plugin's **2 in 2 out** pin button, connect inputs 3/4. Send the kick track to channels 3/4 of
  this track.
- **Ableton / Cubase / Studio One:** pick the source track in the plugin's side-chain menu at the top of the
  plugin window.
- **Audacity** has no side-chain. Those plugins work there anyway; only the "EXT" / "MUSIC DETECT" features need it.

### Plugins that work together (StemCouncil, StackLock)
Put one StemCouncil on every stem, or one StackLock on every vocal track: the copies find each other by themselves
(nothing to connect). This works in every DAW that runs its plugins in one program, which is the normal setting. If
your DAW runs plugins "sandboxed" or "bridged" one by one (Bitwig, or Reaper's "run as separate process" option),
each copy only sees itself: switch that option off for these two.

---

## Part 2. The parts every plate shares

### The bottom bar (all plates)
| Control | What it does |
|---|---|
| **PRESET < name ▼ >** | Click the name for the full list, or step with < and >. **Custom** takes you back to your own settings from before you tried presets. |
| **SAVE / LOAD** | Save your settings to a `.hempreset` file, or load one. Share them with friends: they are small text files. |
| **A / B** | Two complete setups. Set one up, press A/B, set the other, then flip between them to compare. Lit = you are on B. |
| **LOAD AUDIO** + ▶ / ❚❚ | Load a WAV file and play it **through** the plugin, even with your DAW stopped. Great for trying presets. The file loops; press ❚❚ to stop. |
| **RESET THIS SUITE** | Puts every control back to its starting value. |
| **MASTER / STEM EXPORT** | Renders the loaded WAV through the plugin to a new 24-bit WAV. "Master + delta stem" also writes a second file that holds only what the plugin changed. |

### Mouse tricks (all knobs, faders and value boxes)
- Drag up/down to turn. Hold **Shift** while dragging for fine moves.
- **Double-click** puts the control back to its starting value.
- The mouse wheel steps it.
- Value boxes (the numbers under knobs) can be dragged too.

### Top buttons (MixBond and LevelPilot plates)
**UNDO / REDO** step back and forward through your changes. **SIZE** cycles the window through four sizes.
**HELP** opens a help page on the plate; click it to close.

### Meters
**IN / OUT** bars show peak level in dBFS. The line above the bar is the recent peak, and the number under it is the
peak held for 2 seconds. **VU** needles show average loudness: 0 VU = -18 dBFS average, the usual sweet spot.

### Words
- **dB**: loudness steps. +3 dB a bit louder, +6 dB clearly louder.
- **dBFS**: 0 dBFS is the digital ceiling. Going over = clipping (crunchy). Keep peaks under -1 dBFS.
- **Hz / kHz**: pitch. 30-60 Hz sub / 808, 100-250 Hz boom, 2-5 kHz bite, 8-16 kHz air.
- **Latency**: a short delay some plugins need to look ahead. Your DAW lines it up automatically.
- **Bypass**: everything off with no click. Every plugin's own bypass is perfectly clean (bit-exact).

---

## Part 3. The plugins

### 1. Parametric EQ
**For:** shaping tone on anything: cut mud, add bite and air, clean the lows.
**Where:** first or early on a track; gently on the mix bus or master (LINEAR PHASE mode).
**Quick start:** pick the **Vocal Clarity**, **Drum Punch**, **808 Control**, **Banjo & Slide**, **Mix Glue** or
**Mastering EQ** preset, then adjust to taste.

| Control | What it does |
|---|---|
| **6 bands**: LOW SHELF, LOW MID, MID, HIGH MID, HIGH SHELF, AIR | Each has **FREQ** (where), **GAIN** ±24 dB (how much) and **Q** (how wide: low Q = broad and musical, high Q = narrow and surgical). Drag the numbered dots on the curve, too. |
| **HIGH PASS** freq 20-1000 Hz, slope 6 / 12 / 24 dB / OFF | Removes rumble under the chosen pitch. Vocals 80-100 Hz; 808s 20-30 Hz at most. |
| **LOW PASS** freq 1-20 kHz, slope 6 / 12 / 24 dB / OFF | Removes fizz above the chosen pitch. |
| **EQ MODE** | **DIGITAL**: clean and exact. **ANALOG**: console-style bands (small moves are broad, big moves get narrower) with a touch of warm saturation. **LINEAR PHASE**: no phase shift, best for mastering (adds latency). **MINIMUM PHASE**: the most natural on single instruments. |
| **ANALYZER** PRE / POST / BOTH / OFF, **VIEW**, **SCALE** | What the screen shows: the sound before, after or both, the curve, linear or log frequency. Display only; they never change the sound. |
| **INPUT / OUTPUT GAIN** ±24 dB | Level into and out of the EQ. Use OUTPUT to match levels when comparing with bypass. |
| **DRY/WET** | Blend the EQ'd sound with the original. |

**Tip:** cut before you boost. A -3 dB cut at 250-400 Hz often does more than any boost.

### 2. Master Limiter
**For:** the last plugin on your master. It makes the song loud and guarantees it never clips.
**Where:** always last on the master bus.
**Quick start:** preset **Streaming -1 dBTP**. Turn **THRESHOLD** down until the GR meter moves 2-4 dB on the loud
parts.

| Control | What it does |
|---|---|
| **THRESHOLD** -40..0 dB | Turn down to make it louder. The more you turn, the more it squeezes. |
| **CEILING** -6..0 dB | The highest peak allowed out. -1 dB for streaming; -0.3 dB for CD. |
| **RELEASE** 25-2000 ms and **RELEASE MODE** AUTO / FAST / SLOW | How quickly it lets go. AUTO adapts to the music. FAST = louder and more energetic; SLOW = smoother. |
| **LOOKAHEAD** 0.1-10 ms | How far ahead it looks so it can turn down before a peak hits. More = smoother. |
| **CHARACTER** | **CLEAN** transparent; **PUNCH** lets drum hits through; **MODERN** gentle soft-clip for loud modern masters; **ANALOG** warm tube-style; **AGGRESSIVE** hard clips the very top for maximum loudness. |
| **LIMITER MODE** | **BRICKWALL** the standard; **TRANSPARENT** slower, the least colour; **LOUD** soft pre-clips the top 2 dB for extra loudness. |
| **TRUE PEAK** | Catches the hidden peaks between samples that streaming services measure. Keep it on. |
| **OVERSAMPLING** 1x-8x | Higher = cleaner sound, more CPU. 4x is a good default. |
| **LINK** L/R, MID, SIDE | How the two sides are limited. L/R keeps the stereo image still; MID limits the centre first and leaves the width alone. |
| **INPUT / OUTPUT GAIN** | Level in and out. |
| **DITHER** + **BIT DEPTH** 16 / 20 / 24 | Turn on only when you export a 16-bit or 24-bit file as the very last step. |

### 3. Sub-Bass & 808 Architect
**For:** making 808s and sub bass hit hard, stay in tune with the song and play nicely with the kick.
**Where:** on the 808 or bass track.
**Quick start:** preset **Trap Sub Boom** or **Clean 808 Glue**. Send the kick to the side-chain, switch **DUCK** on and turn its **AMOUNT** up (it starts at 0 dB).

| Control | What it does |
|---|---|
| **DRIVE** -12..+24 dB | Warmth and grit. The level stays put as you turn it up (it is level-matched). |
| **PUNCH** 0-100 | Adds a hit to the front of each 808 note. |
| **TIGHTNESS** 0-100 | Shortens the boom so notes don't smear together. |
| **OUTPUT TRIM** ±12 dB + **SOFT / HARD / NO CLIP** | Final level. SOFT rounds off peaks over -0.3 dB; HARD clips at -0.8 dB; NO CLIP leaves peaks alone. |
| **CHARACTER** | **CLEAN 808**, **SUB BOOM** (adds an octave-down sub), **ANALOG WEIGHT**, **CHEST PUNCH**, **CUSTOM** (flat). |
| **MONO-LOCK 120 Hz** | Everything under 120 Hz goes mono: solid on club systems and phones. |
| **DUCK** (power) + AMOUNT, ATTACK, RELEASE, FREQ | Turns the 808 down when the kick hits so both are heard. AMOUNT starts at 0 dB: turn it up to hear the duck. Needs the kick on the side-chain (without it, it ducks from its own hits). |
| **PHASE ALIGN** (power) + INVERT, LINK L/R, ANGLE | Rotates the 808's phase so it adds to the kick instead of cancelling it. Turn ANGLE while listening to kick + 808: stop where the low end is biggest. |
| **TRACKING** (power) AUTO / MANUAL + SENSITIVITY, NOTE | Finds the 808's note so the filters follow it. In MANUAL type the note yourself. |
| **LOW-CUT** (power) + FREQ | Removes sub-sonic rumble below the note (default 20 Hz). |
| **HARMONICS** 2nd + WEIGHT | Adds overtones so the 808 is heard on phone speakers. |
| **DRY/WET** (power) | Blend. |
| **MONO MAKER** + cutoff | Mono below the chosen pitch (wider control than MONO-LOCK). |
| **OVERSAMPLING** + **QUALITY** ECO / NORMAL / HIGH / ULTRA | Cleaner drive at higher settings; more CPU. |
| Screens | Spectrum, harmonics bars, scope, pitch history; the speaker moves with the sub; lamps show peak, mono and headroom. |

### 4. Transient Shaper
**For:** making hits punchier or softer and controlling the ring after them, without a compressor.
**Where:** drums, plucks (banjo, guitar), percussion; works the same at any volume.
**Quick start:** **Kick Punch** or **Banjo Pick Attack**.

| Control | What it does |
|---|---|
| **ATTACK** ±40 dB | + makes the front of each hit louder (snappier); - softens it. |
| **SUSTAIN** ±40 dB | + brings up the ring / room after the hit; - dries it up. |
| **SENSITIVITY** 0-100 | How small a hit still counts as a hit. Higher = reacts to softer notes. |
| **WIDTH** 0-200 % | Stereo width of the result. 100 % = unchanged, 0 = mono. |
| **MIX** | Blend with the untouched sound (parallel). |
| **MODE** TRANSIENT / SUSTAIN / BOTH | Which of the two controls is active. |
| **DETECTION** INT / EXT + **HPF** + freq | INT listens to this track; EXT to the side-chain. HPF makes it ignore the low end, so a kick won't trigger it on a full drum bus. |
| Meters | IN/OUT, two VU needles, SHAPE (the gain right now) and the TRANSIENT RESPONSE bar (cyan = turning down, amber = up). |

### 5. MixBond (stereo bus compressor)
**For:** gluing a mix, a drum bus or the master together, the classic console bus-compressor way.
**Where:** mix bus, drum bus, or master (before the Master Limiter).
**Quick start:** **Mix Bus 2:1 Gentle** on the mix bus; aim for 2-4 dB on the GAIN REDUCTION needle.

| Control | What it does |
|---|---|
| **THRESHOLD** -15..+15 | Where squeezing starts. 0 on the knob = -15 dBFS (the readout under it shows the real level). Turn left to squeeze more. |
| **GAIN REDUCTION** needle | How many dB it is turning down right now. "max" shows the most it did recently. |
| **ATTACK** 0.1 / 0.3 / 1 / 3 / 10 / 30 ms | How fast it grabs. 10-30 ms lets drum hits punch through first; 0.1-1 ms tames peaks. |
| **RELEASE** 0.1 / 0.3 / 0.6 / 1.2 s / **AUTO** | How fast it lets go. AUTO recovers fast after short hits and holds steady through long loud parts. |
| **RATIO** 2:1 / 4:1 / 10:1 | How hard it squeezes above the threshold. |
| **MAKEUP** -5..+15 dB | Brings the level back up after squeezing. |
| **SIDECHAIN HP** + freq 20-500 Hz | Stops the 808 and kick from pumping the whole mix. Try 60-120 Hz. |
| **EXTERNAL SC** OFF / ON | ON: another track on the side-chain (for example the kick) controls the squeeze. |
| **AUTO FADE**: **FADE TIMER** 1-60 s + **FADE** OFF/ON | Switch FADE ON and the bus fades out smoothly over the timer; switch it OFF to fade back in. Perfect for song endings. |
| **MIX** | Parallel ("New York") compression: blend squeezed with untouched. |
| **OUTPUT TRIM** ±18 dB | Final level. |
| **ANALOG** OFF / ON | A touch of warm console colour (only on loud parts; quiet parts stay clean). |
| **COMP** IN / OUT | Compressor only on/off (makeup and trim still apply), for level-matched comparing. |
| **MASTER BYPASS** | Everything off with a 10 ms crossfade, no clicks. |

### 6. Tape Saturator
**For:** the warmth, glue and soft peaks of a real tape machine.
**Where:** any track, drum bus, mix bus.
**Quick start:** **Mix Bus Glue (GP9 15)** on the mix, **808 Thick Tape** on 808s, **Warm Vocal Tape** on vocals.

| Control | What it does |
|---|---|
| **DRIVE** 0-100 | How hard the signal hits the tape. Quiet parts keep their level; loud parts get rounded and warmer. Starts at 0 (clean tape tone); 50 = normal saturation. |
| **BIAS** -12..+12 | Like a real machine's bias. Minus (under-bias) = grittier and brighter; plus (over-bias) = cleaner and darker. |
| **TAPE TYPE** A 456 / GP9 / QTR | Three tape stocks. **A 456**: classic warm, saturates early. **GP9**: more headroom, cleaner. **QTR**: consumer quarter-track, saturates easily, lo-fi. |
| **SPEED** 7.5 / 15 IPS | **15 IPS**: tight low end (head bump around 50 Hz), full highs. **7.5 IPS**: bigger, deeper bump around 30 Hz and softer highs. |
| **TAPE FORMULA** CLEAN / WARM / THICK | CLEAN hits the tape lighter; WARM adds a little low-mid and softens the top; THICK hits harder and adds body around 120 Hz. |
| **HF ROLLOFF** 2-20 kHz | Gently rolls off the top. Starts at 20K = open (off). |
| **WOW & FLUTTER** 0-100 % | The gentle pitch wobble of a tape transport. 0 = rock steady; 20 % = old reel; 60 %+ = cassette. |
| **TAPE** button | Tape in/out (out = untouched, still time-aligned). **hit** shows how hard the tape is squeezing. |
| **OUTPUT** ±24 dB, **MIX** | Final level and blend with the untouched sound. |
| Reels | They spin while audio plays (faster at 15 IPS). |

The engine is a real magnetic-tape physics model (hysteresis), not a simple distortion curve. It adds about 2.7 ms
of latency, which your DAW lines up automatically.

### 7. LevelPilot (automatic vocal rider)
**For:** riding your vocal's level word by word, like an engineer with a hand on the fader, before any compressor.
**Where:** first on the vocal track (before EQ and compression).
**Quick start:** **Vocal Control**. Set **TARGET** so the cyan line sits where your vocal sounds right in the
mix. For rap use **Rap Verse Tight**.

| Control | What it does |
|---|---|
| **TARGET** -42..0 dBFS | The level the vocal is steered to. The amber bar under it shows the vocal now; the cyan line shows where it is heading. |
| **VOICE DETECT** ±12 dB | Plus = the detector listens more to the voice's presence band (ignores boomy lows and breaths); minus = more to the whole signal. |
| **MUSIC DETECT** ±12 dB | With the beat on the side-chain: the vocal is kept at least this many dB against the beat, so it rises when the beat gets busy. Lamps: **SIDECHAIN** (beat found) and **MUSIC INFLUENCE** (the beat is pushing the target up). |
| **FAST / SLOW** | Ride speed. FAST for rap and quick lines, SLOW for smooth singing. |
| **RIDING / RESTING** lamps | Riding = working on the vocal. Resting = between phrases. |
| **MAX GAIN / MIN GAIN** faders | The most it may push up and pull down. **SPAN** = the range between them. |
| **IDLE GAIN** | Where the fader rests between phrases. Set it lower (for example -6) to make breaths and room noise quieter. |
| **MOTOR RIDE** fader | Shows the ride live. In READ you can drag it. |
| **OUTPUT TRIM** ±12 dB + **CLIP** lamp | Final level. CLIP lights for 1 second if the output goes over 0 dBFS. |
| **LOW LATENCY** OFF / ON | OFF: it listens 20 ms ahead and rides before each word arrives. ON: zero delay, for recording through it. |
| **BLEED GUARD** -48..-12 dBFS | Anything quieter than this is treated as bleed or room noise and is never pushed up. Raise it on noisy recordings. |
| **AUTOMATION** OFF / WRITE / READ | **WRITE** sends every ride to your DAW as automation on the "Ride" parameter (put that lane in write or touch mode). **READ** plays the lane back, so you can edit the rides by hand afterwards. |
| **BYPASS** | Off with no clicks. |

### 8. Compressor
**For:** everyday compression: evening out vocals, controlling 808s, taming hi-hats, punching up drums.
**Where:** any track or bus.
**Quick start:** **Vocal Level** on a vocal, **808 Control** on 808s, **Drum Bus Punch** on drums. Then lower
THRESHOLD until the COMPRESSION needle moves 3-6 dB.

| Control | What it does |
|---|---|
| **THRESHOLD** -60..0 dBFS | Where squeezing starts. Starts at 0 = nothing is touched. Turn it down until the needle moves. |
| **RATIO** 1:1 / 2:1 / 4:1 / 8:1 / 12:1 / 20:1 / inf:1 | How hard it squeezes above the threshold. inf:1 holds the level at the threshold like a limiter. |
| **ATTACK** 0.1-100 ms | How fast it grabs. Short tames peaks; 10-30 ms lets the hit punch through first. |
| **RELEASE** 10 ms-2 s | How fast it lets go. Short = lively, long = smooth. |
| **KNEE** HARD..SOFT (0-12 dB) | Soft starts squeezing gradually a little before the threshold. |
| **MAKEUP** 0..+24 dB, **MIX** | Level back up; blend with the untouched sound (parallel compression). MIX starts at 100 %. |
| **MODE** CLEAN / PUNCH / VINTAGE | CLEAN = transparent. PUNCH grabs 3x later and lets go faster (snappy hits). VINTAGE = feedback detector, softer knee and warm colour. |
| **SIDECHAIN** OFF / HPF / EXT | OFF = the track itself. HPF = ignores lows below 100 Hz (no 808 pumping). EXT = another track on the side-chain pushes this one down (ducking). The small text says what it is listening to. |
| Meters | IN / OUT peak LEDs with held peak, the COMPRESSION needle and the GAIN REDUCTION bar (dB turned down now, plus the recent max). |

### 9. VCA Compressor
**For:** fast, clean, punchy control: drum bus glue, the mix bus, kicks, 808s, up-front vocals.
**Quick start:** **Drum Bus Glue** or **Mix Bus 2 dB**; for the classic "duck the music under the kick", put the
kick on the side-chain and use **Duck Under Kick (EXT)**.

| Control | What it does |
|---|---|
| **THRESHOLD** -60..0 dBFS | Where squeezing starts. Starts at 0 = nothing is touched. |
| **RATIO** 1:1 / 1.5:1 / 2:1 / 4:1 / 6:1 / 10:1 / 20:1 | 1.5-2:1 for glue, 4:1 firm, 10-20:1 heavy. |
| **ATTACK** 0.1-30 ms, **RELEASE** 10-500 ms | Grab and let-go speeds. |
| **KNEE** HARD..SOFT | Gradual start when turned toward SOFT. |
| **MAKEUP** -12..+24 dB, **MIX** | Level after squeezing (can also turn down); parallel blend. |
| **MODE** CLEAN / PUNCH / VINTAGE | Same as the Compressor. |
| **SIDECHAIN** INT / HPF / EXT | INT = the track itself, HPF = ignores lows below 100 Hz, EXT = the side-chain input. |
| Meters | **VU INPUT** and **VU OUTPUT** needles (average level, 0 VU = -18 dBFS), IN / OUT peak LEDs, GAIN REDUCTION bar. |

### 10. Optical Compressor
**For:** smooth, musical levelling: vocals, fiddle, banjo, bass, the body of an 808. It never sounds grabby.
**Quick start:** **Smooth Vocal** or **Vocal Leveler**; aim for the lamps glowing softly and 3-6 dB on the bar.

| Control | What it does |
|---|---|
| **THRESHOLD** -40..0 dBFS | Where levelling starts. Starts at 0 = nothing is touched. |
| **RATIO** 1.5:1 / 2:1 / 4:1 / 8:1 / 12:1 | How hard it levels. |
| **ATTACK** 1-300 ms | The light cell also reacts slower to small changes by itself: that is the opto sound. |
| **RELEASE** 10 ms-3 s | The fast part of letting go. After long loud parts the **PHOTO RESISTOR** stays dim and lets go slowly by itself (its memory), which keeps vocals even without pumping. |
| **KNEE** SOFT / MED / HARD | How gradually it starts. Starts at HARD. |
| **MAKEUP** -12..+24 dB, **MIX** | Level after levelling; parallel blend. |
| **MODE** CLEAN / SMOOTH / VINTAGE | SMOOTH = softer knee and 1.6x longer release. VINTAGE = softer knee, feedback and warm colour. |
| **SIDECHAIN** INT / HPF / EXT | As on the other compressors. |
| Lamps | **OPTICAL CELL** and **LAMP** glow with the reduction, **PHOTO RESISTOR** with the slow memory. The CELL line says when it is in its slow release. |
| Meters | VU INPUT / VU OUTPUT needles, IN / OUT LEDs, GAIN REDUCTION bar 0-24 dB. |

### 11. Tube Compressor
**For:** warm, thick compression with tube colour: vocals, 808s, buses, banjo.
**Quick start:** **Warm Vocal**, **808 Fat Tube** or **Tube Glue Bus**.

| Control | What it does |
|---|---|
| **POWER** | The whole unit on / off (off = untouched, uses no CPU). |
| **BYPASS** | Takes out only the squeezing; the tube DRIVE stays (hear the colour alone). |
| **CHARACTER** TUBE / OPTO / FET | TUBE = vari-mu: gentle just over the threshold and firmer the louder it gets. OPTO = light cell, smooth with slow memory release. FET = instant grab with a little bite. |
| **OVERSAMPLE** (+ lamp) | Runs the tube at 2x for cleaner highs when driving hard (32 samples of latency; your DAW lines it up). |
| **AUTO GAIN** (+ dB readout) | Turns the level back up by itself (what an average -18 dBFS level loses). |
| **SETTINGS** | Opens the help page. A/B is in the bottom bar. |
| **THRESHOLD** -50..0, **RATIO** 1.5:1-20:1, **ATTACK** 0.1-100 ms, **RELEASE** 30 ms-2.5 s | As on the other compressors. THRESHOLD starts at 0. |
| **KNEE** SOFT..HARD | Starts at HARD (right). Turn left for a gradual start. |
| **DRIVE** 0-10 | Tube saturation before the compressor (warm 2nd + 3rd harmonics). 0 = clean. |
| **MIX** | Parallel blend. |
| Meters | **VU L / VU R** (output), INPUT / OUTPUT LEDs, GAIN REDUCTION bar, three glowing tubes (follow the drive). |

### 12. Analog Tube Saturator
**For:** tube warmth, grit and fuzz: 808 harmonics that show up on phone speakers, bass grit, banjo bite, slide and
harmonica drive, warm vocals.
**Quick start:** **808 Harmonics**, **Banjo Bite**, **Harmonica Bullet Mic**, **Warm Vocal Glow**.

| Control | What it does |
|---|---|
| **POWER** / **BYPASS** | POWER = whole unit on / off. BYPASS = compare with the dry sound while the tubes keep running. |
| **TUBE TYPE** 12AX7 / 12AU7 / ECC83 | 12AX7 classic high gain, 12AU7 rounder with more headroom, ECC83 asymmetric and creamy. |
| **MODE** OD / DIST / FUZZ | Overdrive, harder distortion, or rectifier-style fuzz. The readout shows how many dB go into the tube. |
| **INPUT** ±24 dB | Level into the tubes. |
| **DRIVE** 0-10 | How hard the tubes are pushed (up to +36 dB). More drive also lifts quiet parts. |
| **SATURATION** 0-100 % | The tube's bias: more = more even (2nd) harmonics, the "tube" warmth. |
| **TONE** ±12 dB | Tilt around 800 Hz: DARK (left) to BRIGHT (right). |
| **MIX**, **OUTPUT** ±24 dB | Blend with the clean sound; final level. |
| **FILTER** HPF / LPF | HPF cuts lows before the tubes (tighter); LPF smooths the fizz. OFF at their ends. |
| Meters | VU L / VU R, IN / OUT LEDs, three tubes (input, saturation, output) and the WAVEFORM scope. |

Everything runs 4x oversampled (48 samples of latency, lined up by your DAW).

### 13. Stereo Delay
**For:** echoes in time with the song: vocal throws, banjo / slide / fiddle repeats, ping pong, ambient washes.
**Quick start:** **Vocal 1/4 Throw**, **Ping Pong 1/8**, **Banjo Dotted 1/8**. **MIX starts at DRY**: turn it up.

| Control | What it does |
|---|---|
| **TIME L / TIME R** 1/64 .. 4 BARS | Echo length as a note value (T = triplet, D = dotted). The display's **< >** step TIME L. The lamps light with each side's repeats. |
| **SYNC** + **BPM** | SYNC on = follows your song's tempo. Off = uses the BPM box (+ / - by 1 BPM). |
| **FEEDBACK L / R** 0-100 % | How many repeats. 0 = one echo; 100 % holds forever without running away. |
| **STEREO / PING PONG** | Repeats stay on their own side, or bounce across. |
| **DELAY MODE** NORMAL / PING PONG / DUAL / WIDE | NORMAL = stereo in. PING PONG = the classic left-right bounce (always bounces). DUAL = two separate echoes of the mono sound (set different times for width). WIDE = the right side 12 ms later with opposite wobble. |
| **HPF / LPF** | Shape every repeat (thinner / darker). OFF at their ends. |
| **DAMPING** | Each repeat darker than the one before (like tape echo). |
| **DIFFUSION** | Smears the repeats into a soft cloud. |
| **MOD DEPTH / MOD RATE** 0.01-5 Hz | Tape-style wobble on the repeats. |
| **WIDTH** MONO..200 % | Stereo width of the echoes. |
| **MIX** DRY..WET | At 50 % the dry is full and the echoes are full; above that the dry fades. |
| Meters | IN / OUT LEDs; the line under the modes shows both echo times in ms and the tempo in use. |

### 14. Reverb
**For:** space: halls, plates, rooms, chambers and amp springs.
**Quick start:** **Vocal Plate** or **Vocal Hall** on vocals, **Banjo Room**, **Fiddle Chamber**, **Slide Guitar
Spring**. **MIX starts at DRY**: turn it up (10-25 % is typical on an insert).

| Control | What it does |
|---|---|
| **ALGORITHM** HALL / PLATE / ROOM / CHAMBER / SPRING | HALL big and smooth, PLATE bright and dense, ROOM short and close, CHAMBER in between, SPRING the boingy amp spring. **< >** or the buttons. |
| **PRE-DELAY** 0-200 ms | A gap before the reverb starts (keeps vocals clear). |
| **SIZE** 0.5-10 | How big the space is. |
| **DECAY** 0.2-10 s | How long the tail rings (to -60 dB). Measured: it really rings that long. |
| **DAMPING** 1k-20k | Lower = the highs die sooner (darker tail). 20k = open. |
| **DIFFUSION** | How smooth and dense the tail is (low = grainy echoes). Starts at 70 %. |
| **EARLY REFLECTIONS** | The first wall bounces. |
| **MODULATION** 0-2 Hz | Slow wobble that keeps long tails from ringing metallic (0 = still). |
| **LOW CUT / HIGH CUT** | Trim the reverb's lows (less mud) and highs (less hiss). OFF at their ends. |
| **WIDTH** MONO..200 %, **MIX**, **OUTPUT** ±24 dB | Stereo spread of the reverb, blend, final level. |
| **FREEZE** | Holds the tail forever; new sound stops going in. Turn it off to let it fade. |
| **BYPASS** | Compare with the dry sound (no clicks). |
| Screens | The **SPACE** picture draws the pre-delay, reflections and decay; VU INPUT / VU OUTPUT, IN / OUT LEDs, tail level. |

---

### 15. EQ 6-Band
**For:** everyday tone shaping with six bands plus low and high cut filters.
**Where:** any track, bus or the master (LINEAR mode for mastering).
**Quick start:** pick a preset (**Clean Lead Vocal**, **808 Weight**, **Banjo Sparkle**, **Hi-Hat Air**...), then
drag the dots on the screen until it sounds right.

| Control | What it does |
|---|---|
| **EQ** (power) | The whole EQ on / off. |
| **BAND 1-6**: TYPE, FREQ, GAIN, Q | TYPE = BELL, LOW SHELF, HIGH SHELF or NOTCH. FREQ = where, GAIN = boost / cut (starts at 0 = nothing), Q = how wide (low = wide and gentle). |
| **HPF / LPF**: ON, FREQ, SLOPE | Cut the lows (HPF 20-1000 Hz) or the highs (LPF 1-20 kHz), 6 to 24 dB per octave. Both start OFF. |
| **MODE** | PARAMETRIC = exact. GRAPHIC = wide for small moves, narrower for big ones. DYNAMIC = each band only acts while its range is loud. LINEAR = no phase shift (about 50 ms delay your DAW makes up). |
| **SHELF SLOPE** 6-24 dB | How steep the two shelves are. |
| **A / B, COPY / PASTE, RESET** | Compare two settings; copy this EQ into another copy of the plugin; everything back to the start. |
| Screen | Drag a dot = FREQ + GAIN, mouse wheel = Q, double-click = GAIN 0. The blue fill is the live sound. |

### 16. Dynamic EQ 6-Band
**For:** cuts that only happen when a problem shows up: a harsh vocal note, a boomy 808 hit, a squealing fiddle.
Quiet parts stay untouched.
**Quick start:** **Vocal Harshness Tamer**, **808 Boom Leveler**, **Fiddle Squeal Guard**. Then lower THRESHOLD until
the orange line on the screen dips on the problem notes.

| Control | What it does |
|---|---|
| **THRESHOLD** -60..0 dB | How loud a band's range must get before it acts. Starts at 0 = never. |
| **RATIO** 1-8:1, **ATTACK**, **RELEASE** | How hard, how fast it grabs, how fast it lets go. These work on every band. |
| **BAND 1-6**: power, FREQ, GAIN, Q | Where each band listens and acts. GAIN = a normal fixed boost / cut underneath (starts at 0). |
| **S** (solo) | Hear only that band's range: sweep FREQ to find the problem spot. |
| **UP** | Upward: the band lifts (max 6 dB) while its range is loud instead of cutting. |
| **DYN / EQ / BYPASS** | Dynamics on / off; the fixed GAIN knobs on / off; hear the dry sound. |
| **MODE** | BELL (all bells), SHELF (band 1 low shelf, band 6 high shelf), NOTCH (narrow surgical bells). |
| **INPUT / OUTPUT** with VU | Level in and out (0 VU = -18 dBFS). |

### 17. Dynamic EQ 8
**For:** the bigger dynamic EQ: eight bands, each with its own threshold and ratio, and an external key.
**Quick start:** **Lead Vocal Control**, **808 + Kick Balance**, **Key Ducked Vocal Pocket** (puts the vocal on the
side-chain so the music makes room only while you sing).

| Control | What it does |
|---|---|
| **B1-B8**: power, FREQ, GAIN, Q, THRESH, RATIO 1-20:1 | Each band only works while its range is louder than its THRESH (starts at 0 = never). |
| **MODE** | DOWNWARD = cut while too loud. UPWARD = lift (max 6 dB). |
| **DETECT** | PEAK (fast, follows hits), RMS (smooth), EXT KEY (listens to the side-chain; the dot lights when a key is there). |
| **ATTACK / RELEASE / KNEE** | Speed of grab and let-go; KNEE 0 = hard, up to 12 dB = gentle start. |
| **INPUT / OUTPUT** faders | Level in and out (-24..+12), with peak meters and held peak numbers. |
| **ACTIVE / BYPASS** | ACTIVE off = only the fixed GAIN knobs (plain EQ). BYPASS = dry sound. |
| **UNDO / REDO / SIZE / HELP** | Top bar: step back / forward, window size, the help page. |

### 18. Tube Preamp
**For:** a vacuum tube gain stage with a tone stack: warmth on vocals, weight on 808s, bite on banjo.
**Quick start:** **Warm Vocal Pre**, **808 Tube Weight**, **Banjo Bite**, **Mix Bus Warmth**. Aim the VU DRIVE
needle around 0.

| Control | What it does |
|---|---|
| **GAIN** -20..+40 dB | How hard the signal goes in. **OUTPUT** -12..+24 brings the level back. |
| **DRIVE** 0-10 | How hard the tube works: 0 = clean wire, up = warmth, then grit. It adds tone, not volume. |
| **TUBE STAGE** | 12AX7 (classic warm), 12AU7 (rounder, more headroom), 6L6 (power tube, fuller). |
| **CHARACTER** | CLEAN, WARM (softer top) or VINTAGE (low bump and rolled top, like an old transformer). |
| **BASS / MID / TREBLE** + their frequency knobs | Boost or cut (start at 0); the small knob picks where. |
| **PRESENCE** 0-10 | A lift around 4.5 kHz for bite and clarity. |
| **HPF / LPF** | Trim the lows and highs (both OFF at the end of their range). |
| Meters | IN / OUT and VU DRIVE; the tubes glow with the drive. About 1 ms of delay (oversampling). |

### 19. Vocal Doubler
**For:** turning one vocal take into a double-tracked one.
**Quick start:** **MIX starts at 0** (just your lead). Turn MIX up to bring the two doubles in, then try MODE WIDE.

| Control | What it does |
|---|---|
| **MIX** | How loud the doubles are under the lead. |
| **VOICE 1 / VOICE 2** ±12 dB + SOLO / MUTE | Each double's level; hear one alone; silence one. |
| **PAN 1 / PAN 2, OFFSET** 0-50 ms | Where each double sits; how late the doubles come in. |
| **WIDTH** 0-200 %, **SPREAD**, **PHASE** | How wide; extra leak to the other side; flip the doubles if it sounds thin. |
| **MODE** | NATURAL (like singing it twice), WIDE (hard left / right), OCTAVE (one down, one up), HARMONY (third and fifth up). |
| **RATE / DEPTH / DETUNE** | A slow timing drift, and how out of tune the doubles sing (cents). |
| **FORMANT SHIFT / BLEND** | The doubles' throat (- deeper, + smaller) without changing the notes; how much of it they use. |
| Meters | VU in / out; the screen shows the lead (cyan) and the doubles (amber). About 32 ms delay, made up by your DAW. |

### 20. ThroatShift
**For:** moving the notes and the "throat" (formants) of a voice separately, plus robot flattening and moving
effects from four modulators.
**Quick start:** **Deep Throat Lead** (bigger voice, same notes), **Pitch Up, Same Voice**, **Robot Flatten**,
**Gentle Tune To A**, **Vibrato**, **Talking Envelope**. Everything starts at 0, so nothing changes until you turn
something.

| Control | What it does |
|---|---|
| **PITCH** ±12 st, **FINE** | Moves the notes; the voice keeps its own throat. FINE = the knob covers ±1 semitone. |
| **FORMANT** ±12 | Throat size: - = deeper / bigger, + = smaller. The notes stay. |
| **LINK OFFSET** ±12 | Moves notes and throat together (chipmunk / giant). |
| **FLATTEN**, **NOTE**, **RANGE** | Pulls each sung note to NOTE (NEAREST = closest semitone, or one key note). RANGE 100 % = dead flat robot, 30-60 % = a gentle tune-up. |
| **M1 / M2 / AM / PT** depth knobs (under PITCH and FORMANT) | How much each modulator moves pitch or formant: 100 % = ±12 semitones. |
| **M1 / M2** | LFO (smooth) or SEQ (steps; M2 has STEPS 1-32). RATE (or SYNC to the song: 4 bars .. 1/32), PHASE, WARP (bends the timing), SMOOTH (glide), LEVEL, SHAPE. |
| **DRAW / ERASE / BROWSE / SAVE / DELETE** | DRAW, then drag on the screen to paint your own shape; ERASE flattens it; BROWSE steps through the shapes; SAVE copies the shape you see into your drawing; DELETE clears it back to SINE. |
| **AM** | Follows how loud the voice is (ATTACK / RELEASE / LEVEL). |
| **PT** | Follows the sung note around middle C (SMOOTH / OFFSET / LEVEL). |
| **LIVE INPUT** (AM, PT) | Off = they follow the side-chain input instead (another track sent into this plugin). |
| **ROUTING**: source, target, DEPTH, ASSIGN / CLEAR | A quick way to set any depth knob. EXPAND = big shape screens (COLLAPSE closes them). |
| **MIX, BYPASS** | How much of the changed voice you hear; the original voice. About 32 ms delay, made up by your DAW. |

### 21. Lead Suite
**For:** a whole lead-vocal chain in one plugin: gate, compressor, EQ, de-esser, saturation, in that order.
**Quick start:** **Rap Lead Upfront**, **Country Lead Warm**, **Clean Dry Close-Mic**. Then lower the COMPRESSOR
THRESHOLD until the GR needle moves 3-6 dB on loud words and set OUTPUT so the level matches BYPASS.

| Control | What it does |
|---|---|
| **INPUT / OUTPUT** faders ±24 dB | Level in and out. OUTPUT is also the makeup after compression. |
| **GATE**: THRESHOLD, ATTACK, HOLD, RELEASE | THRESHOLD all the way down = off. Turn up until breaths and room noise between lines go quiet. The lamp shows OPEN / CLOSED. |
| **COMPRESSOR**: THRESHOLD, RATIO 1.1-12, ATTACK, RELEASE, KNEE | THRESHOLD starts at 0 = nothing squeezed. 2-4:1 is normal on vocals. KNEE SOFT = smooth, HARD = firm. |
| **EQ**: LF, LMF, MF, HMF, HF (ON, FREQ, GAIN ±15, Q / SLOPE) | LF and HF are shelves, the middle three are bells. Drag the dots on the screen too. |
| **DE-ESSER**: FREQ 6-12 kHz, AMOUNT | Tames the "s" sounds; AMOUNT 0 = off. The REDUCTION meter shows how much it is taking. |
| **SATURATION**: DRIVE, TAPE / TUBE / ANALOG / SOLID | DRIVE 0 = clean. TAPE (soft, smooth top), TUBE (warm), ANALOG (gentle), SOLID (edgy). The level stays about the same as you drive. |
| **BYPASS**, **A / B** (bottom bar) | Hear the untouched vocal; compare two settings. About 0.7 ms delay. |

### 22. Stereo Phase Lab
**For:** quick stereo fixes: width, mono low end, left/right balance and flipped or swapped channels.
**Quick start:** **Mix Bus Safe Wide** or **Wide Hats**. Press **MONO** now and then to check nothing disappears.

| Control | What it does |
|---|---|
| **WIDTH** 0-200 % | 100 % = as recorded. 0 = mono, 200 = twice as wide. |
| **MONO BASS** + **ENABLE** 20-500 Hz | Everything below this sits dead centre (808s and kicks stay solid on phones and clubs). 120 Hz is a good start. |
| **BALANCE** | Leans the whole sound left or right without a level jump. |
| **INVERT L / INVERT R** | Flips one side upside down (fixes a mic wired backwards). |
| **SWAP L/R** | Left becomes right. |
| **MONO** | Listen in mono. |
| **OUTPUT** ±24 dB | Level out. |
| Meters | Input and output level, the **correlation** meter (+1 = mono, 0 = wide, below 0 = phase trouble: it will thin out in mono) and the goniometer (a dot cloud: tall and thin = mono, wide = stereo, flat sideways = out of phase). |

### 23. S.I.P.A (Stereo Image & Phase Architect)
**For:** deep stereo work on a mix or a stem: width, phase, depth and mono-safe shine.
**Quick start:** **Bigger Mix**, **Cleaner Low End**, **Vocal Centre Lock**. Watch the correlation bar stay above 0.

| Control | What it does |
|---|---|
| **WIDTH** 0-200 % | Side level. 100 % = as it is. |
| **PAN LAW** ±6 dB | How the middle changes as you widen: -3 keeps loudness even, 0 = no change. |
| **CENTER FOCUS** | Keeps the 200 Hz-5 kHz part (lead vocal, snare) in the middle while the rest gets wider. |
| **DEPTH** | A tiny 12 ms echo on the sides only: front-to-back space that disappears in mono. |
| **MONO BASS** 0-300 Hz | Below this is mono. 0 = off. |
| **PHASE CONTROL**: NORMAL / INVERT L / INVERT R / SWAP L/R | Fixes the recording first. |
| **PHASE ROTATE** ±180° | Turns one side's phase against the other at every frequency. Fixes two mics that fight. |
| **STEREO MODE**: STEREO / MID / SIDE / SIDE ONLY / MONO + **MID/SIDE BALANCE** | Listen to the middle, the sides, or lean between them. |
| **HARMONIC WIDTH** | Adds width from the top-end harmonics that cancels out in mono (mono-safe). |
| **AIR ENHANCE** | Adds shine at 10 kHz, more on the sides than the middle. |
| **HPF SIDE / LPF SIDE** | Filter only the sides (20 Hz / 20 kHz = off). |
| **DYNAMIC WIDTH** | Opens up narrow parts and calms over-wide parts on its own. |
| **MONO CHECK**, **OUTPUT**, **OUTPUT TRIM**, **BYPASS** | Mono listen, level, level, the untouched sound. |
| **FIELD VIEW** VECTOR / POLAR / CORRELATION, **SCOPE VIEW** LEFT / BOTH / RIGHT | Only change the screens. |

### 24. V.P.R.A (Vocal Presence & Resonance Architect)
**For:** making a vocal sit forward and clear, and finding and removing harsh ringing notes automatically.
**Quick start:** **Clean Dry Close-Mic Lead**, **Harsh Note Tamer**, **Boxy Room Fix**. Then set OUTPUT to match BYPASS.

| Control | What it does |
|---|---|
| **LOW CUT** 20-300 Hz | Removes rumble (20 Hz = off). |
| **BODY**, **MUD CONTROL**, **PRESENCE**, **BRIGHTNESS**, **AIR** | The vocal tone: chest, boxiness cut, forwardness, bite, shine. |
| **EQ FOCUS** VOCAL / MUSIC / CUSTOM | Which frequencies those five knobs use. CUSTOM = drag the dots on the curve screen. |
| **RESONANCE CONTROL**: MODE NARROW / DYNAMIC / BROAD, FREQ, Q, AMOUNT | A cut at one spot. DYNAMIC only cuts when that spot pokes out. |
| **DE-RESONATE**: OFF / INTELLIGENT / AGGRESSIVE, FREQ, Q, AMOUNT | Hunts for the most ringing note around FREQ and puts a moving notch on it. AGGRESSIVE finds more and cuts deeper. |
| **SATURATION**: CLEAN / WARM / RICH, DRIVE, MIX | Warmth and grit; the level stays about the same. |
| **STEREO IMAGE** MONO / NATURAL / WIDE, **WIDTH**, **CENTER** | Stereo spread; CENTER keeps the voice's middle frequencies centred. |
| **PROCESSING MODE** NATURAL / MODERN / AGGRESSIVE | Makes every tone move bigger and the automatic parts faster. |
| **OUTPUT**, **BYPASS** | Level; the untouched vocal (32 samples delay, lined up by the DAW). |
| **ANALYZER VIEW** LIVE / AVG / PEAK, **RESONANCE MAP** BODY / PRESENCE / AIR | Only change the screens. |

### 25. VoiceCircuit Channel
**For:** a whole vocal channel: gate, tuning, compressor, de-esser, EQ, saturation, air, space and effects.
**Quick start:** **Clean Dry Close-Mic Lead**, **Rap Lead Punch**, **Country Warm Lead**, **Hard Tune Major**.

| Control | What it does |
|---|---|
| **INPUT** | Level in. |
| **GATE** THRESHOLD, ATTACK, RELEASE | Quiets noise between lines (all the way down = off). |
| **PITCH**, **FORMANT** ±12 st, **LINK**, **PITCH MIX** | Move the voice up or down; FORMANT changes the voice size; LINK moves both together. |
| **KEY**, **SCALE**, **RANGE**, **REFERENCE** 430-450 Hz | Tuning: SCALE OFF = no tuning. RANGE = low / mid / high voice. REFERENCE = what "A" is (440 normal). |
| **COMPRESSOR** THRESHOLD, RATIO, GAIN | Evens out the level; GAIN is the makeup. |
| **DE-ESSER** FREQ, THRESHOLD, RANGE | Tames the "s" sounds. RANGE 0 = off. |
| **EQ** LOW (120 Hz), HIGH (8 kHz) | Bass and treble shelves. |
| **BODY**, **PRESENCE**, **CLARITY** | Chest, forwardness, and a boxiness cleaner. |
| **SATURATION** DRIVE, TONE, MIX | Warm grit (DARK to BRT tone). |
| **AIR** AMOUNT, FREQ, MIX | Shine on top. |
| **DEPTH**, **WIDTH** | Small-room space and stereo spread. |
| **FX**: CHORUS / DELAY / REVERB, RATE, TIME, MIX | One effect at a time. MIX starts at 0. |
| **OUTPUT**, **ACTIVE**, **BYPASS** | Level; ACTIVE off = mute; the untouched vocal (about 35 ms delay, lined up by the DAW). |

### 26. VoiceCircuit Resynth (vocoder + synth)
**For:** robot voices, talk-box leads, vocoder choirs and synth pads played by your voice.
**Quick start:** **Classic Robot**, **Talkbox Lead**, **Daft Choir**. Sing or rap into it. Notes follow your voice
by themselves (AUTO), or play MIDI notes into it (set NOTE SOURCE to MIDI; in FL use a MIDI Out channel or route
the piano roll to the plugin). The on-screen keyboard plays notes too.

| Control | What it does |
|---|---|
| **VOICE**: SOURCE MIC / SIDECHAIN, GATE, GAIN | Which input is the voice, noise gate, level. |
| **CARRIER**: INTERNAL / EXTERNAL, DRIVE, GAIN | What the voice "plays": the built-in synth, or another track on the side-chain. |
| **NOTES**: SOURCE MIDI / AUTO, MIN NOTE, TOLERANCE, CORRECTION, LOCK | AUTO follows your pitch. MIN NOTE ignores anything lower. TOLERANCE stops wobble between notes. CORRECTION snaps to the scale. LOCK holds the last notes. |
| **ROOT**, **SCALE**, **CUSTOM** map | The key; CUSTOM lets you switch single notes on/off. |
| **HARMONY** | Adds a 3rd and 5th above. |
| **ARP** ON, RANGE, DIRECTION, RATE, SYNC | Plays the notes one by one; SYNC follows the song tempo. |
| **ENGINE A / B**: ON, OSC X (wave), OSC Y (noise), CHARACTER, HARMONICS, COARSE, FINE, UNISON 1-7, SPREAD, FILTER, RESO, GAIN | Two 8-voice synths. A TO MIX / B TO MIX, ROUTING PARALLEL or SERIES. |
| **FORMANT** FOCUS, SHIFT, SPEED, DYNAMICS, PAN, GAIN; **BANDS** 16/24/32 | How clear the words are; more bands = clearer. SHIFT changes the voice size. |
| **MIXER**: VOICE, SYNTH, PROCESSED (each with TONE), **LIMITER** | Blend the dry voice, raw synth and vocoded sound. The limiter stops overs. |
| **BREATH**, **CLARITY**, **MIX**, **OUTPUT** | Lets breaths and "s" sounds through, sharpens words, wet/dry, level. |
| **FX RACK**: CHORUS, DELAY (SYNC), REVERB, DRIVE, each with ON and its knobs | Effects after the vocoder. |
| **MIDI OUT**, **BYPASS** | Sends the played notes on to another instrument; the untouched input. |

### 27. AirEmber (aural exciter)
**For:** adding shine and sparkle with new harmonics, not just treble. Great on vocals, banjo, fiddle and hats.
**Quick start:** **Vocal Presence**, **Air & Sparkle**, **Banjo Bite**, **Hi-Hat Shine**.

| Control | What it does |
|---|---|
| **INPUT** ±18 dB | Level into the exciter (more = more harmonics). |
| **EXCITATION MIX** 0-10 | How much new sparkle is added. 0 = nothing. |
| **OUTPUT** ±18 dB | Level out. |
| **ROUTING** TONE PASS / BLEND A / BLEND B / EFFECT ONLY | Three exciter colours (bright and gentle, warm and low, hard and edgy). EFFECT ONLY = only the sparkle, for an aux/send track. |
| **VU SOURCE** INPUT / EXCITATION / OUTPUT, **CALIBRATION** | What the VU meter shows and how hot it reads. |
| **CLIP** lamp + **RESET** | Lights when the output went over 0 dB. |
| **NOISE ON** + **NOISE LEVEL**, **HUM** OFF / 50 / 60 | Vintage tape hiss and mains hum, for an old-gear feel. Off by default. |
| **MASTER BYPASS** | The untouched sound. |

### 28. BandCouncil (six-band dynamics)
**For:** controlling the level of each part of the sound on its own: tame mud, smooth harsh hats, glue a mix.
**Quick start:** **Studio Clean**, **Vocal De-Mud**, **Banjo & Fiddle Tamer**, **Hi-Hat Smoother**, **Mix Bus Glue**.
Every THRESHOLD starts at 0 dB, so nothing happens until you lower one.

| Control | What it does |
|---|---|
| **BAND 2-5** (the 4-way split): THRESHOLD, GAIN, RANGE, ATTACK, RELEASE | Each band squeezes only its own part (4:1). RANGE = the most it may take. GAIN = louder or quieter. |
| **FREE 1 / FREE 6**: FREQ, Q + the same knobs | Two movable bands you can put anywhere (FREE 1 in the lows, FREE 6 in the highs). |
| **BYPASS**, **SOLO**, **LISTEN** per band | Switch one band off, hear only that band, or hear what its detector hears. |
| **SC** INT / EXT | EXT = another track (side-chain) drives that band. Classic: kick ducks the bass. |
| **DETECTOR** FULL RANGE / BAND ONLY | Whether the band reacts to the whole sound or only its own part. |
| **CROSSOVER**: LOW, MID, HIGH XOVER, XOVER Q | Where bands 2-5 split (200 Hz, 500 Hz, 2 kHz). Q above 0.71 overlaps the bands. |
| **MASTER**: THRESHOLD, GAIN, RANGE, ATTACK, RELEASE, RELEASE MODE AUTO/MANUAL, BEHAVIOR SMOOTH/FAST, KNEE SOFT/HARD | A gentle compressor on everything after the bands. AUTO release lets go fast after a hit and slow after long loud parts. |
| **OUTPUT** fader, meters, **CLIP** lamps + **R** reset | Level out. |
| **MASTER BYPASS** | The untouched sound. |
| Screen | The input spectrum; amber = the set curve, cyan = what it is doing right now. Drag the numbered dots. |

### 29. BassBeacon (bass you can hear on phones)
**For:** making bass and 808s come through on phones, laptops and small speakers. It adds the bass's own harmonics
(higher copies your ear fills in), so the low end is "heard" even where the speaker can't play it.
**Quick start:** **Bass Enhancement**, **808 On Phones**, **Fodera Growl**, **Kick Knock**, **Small Speaker Sub**.
INTENSITY starts at OFF, so a fresh BassBeacon adds nothing.

| Control | What it does |
|---|---|
| **FREQUENCY** 32-256 Hz | The bass under this is reinforced. 80 Hz suits most 808s; 100-120 Hz for bass guitar. |
| **INTENSITY** OFF to +24 dB | How loud the added harmonics are. 0 dB = as loud as the bass itself; -6 to +4 is the usual range. |
| **DRY BASS** IN / OUT | IN = keep the real bass and add the harmonics. OUT = take the deep bass away so only the harmonics carry it (clears room in a busy mix, or shows how it sounds on a phone). |
| **OUTPUT GAIN** | Level out. Bring it down a little when INTENSITY is up. |
| Meters | DRY BASS = the bass band, ADDED HARMONICS = what is added, OUTPUT with a peak hold. The red lamp lights over 0 dBFS; **CLIP RESET** clears it. |
| **MASTER BYPASS** | The untouched sound. No delay is added. |

### 30. EchoForge (stereo echo)
**For:** echoes with tape, analog or digital character: slap-backs, ping-pong banjo, dotted-eighth fiddle, dub
throws. **Starts DRY:** turn **WET / DRY** up to hear the echoes.
**Quick start:** **Vocal Forge**, **Slap Back**, **Banjo Ping Pong**, **Fiddle Dotted Eighth**, **Tape Echo**,
**Lofi Dub**, **Wide Stereo Eighths**.

| Control | What it does |
|---|---|
| **LEFT / RIGHT DELAY** note + ms | Pick a note value (synced to the tempo), or turn the ms knob for a free time (this switches SYNC MODE to MS). |
| **SYNC MODE** HOST / BPM / MS | HOST = your song's tempo. BPM = the BPM box (+ / -, or click **TAP** in time). MS = free time. |
| **DUAL LINK** | Turning one side moves the other too. |
| **PING PONG** + **DIRECTION** | Echoes bounce between the speakers; DIRECTION says which side starts. |
| **POLARITY L / R** | Flips one side's echoes: a wider, hollow sound. |
| **FEEDBACK** 0-200 % | How many repeats. Over 100 % they build up on purpose (self-oscillation), held by a soft limiter. |
| **MODULATION DEPTH / RATE** | Wobble on the echoes: slow = chorus / tape wow, very fast = metallic FM. |
| **HIGH PASS / LOW PASS**, **LINK**, **OFF** | Filters on the echoes, so each repeat gets thinner or darker. LINK keeps their spacing; OFF bypasses them. |
| **CHARACTER** OFF / 1-4 | 1 tape, 2 analog (dark, warm), 3 12-bit digital, 4 dirty. |
| **LOFI** | Old-sampler crunch on the echoes. |
| **WET / DRY**, **OUTPUT** | How much echo, and the level out. Meters show the output with a peak hold; **RESET** clears it. |
| **MIDI LEARN** | Click LEARN, move a control on the plate, then move a knob on your MIDI controller (up to 8). In FL Studio send the controller to this plugin's MIDI input; in Reaper arm the track for MIDI. |
| **MASTER BYPASS** | The untouched sound. No delay is added to the dry signal. |

### 31. BusFoundry (bus compressor)
**For:** glue on drum, music and mix buses. **Starts neutral:** THRESHOLD at 0 dB touches nothing.
**Quick start:** **Mix Glue**, **Drum Bus Smash**, **808 & Kick Bus**, **Vocal Bus Control**,
**Banjo & Fiddle Bus**, **Master Gentle**, **Kick Ducks The Bus**.

| Control | What it does |
|---|---|
| **THRESHOLD** -40 to +10 dB | Lower it until the VUs (set to GR) dip 1-3 dB on a mix bus, 4-8 dB on drums. |
| **RATIO** 1.5 / 2 / 3 / 4 / 6 / 10 / INF | How hard it squeezes. |
| **ATTACK** 0.03-30 ms | Slower lets the hits through (more punch). |
| **RELEASE** 0.05-2 s or **VAR** + knob | How fast it lets go. VAR = set it yourself with the knob (50 ms - 3 s). |
| **KNEE** HARD / MEDIUM / SOFT | HARD = firm, SOFT = gentle. |
| **DETECTOR WEIGHT** NORMAL / MEDIUM / STRONG | NORMAL follows loudness, STRONG grabs every hit. |
| **TOPOLOGY** FEEDBACK / FEEDFORWARD | FEEDBACK = smooth vintage glue, FEEDFORWARD = tight and precise. |
| **STEREO LINK** IND / 50-100 | 100 = both sides move together (the image stays put), IND = each side on its own. |
| **LINK FILTER** OFF / HP / LP / BP | HP stops the kick or 808 pumping everything; LP / BP make the body or the mids drive it. |
| **AUTO MAKEUP** AUTO / MANUAL, **OUTPUT MAKEUP** | AUTO puts back the lost level; OUTPUT MAKEUP trims on top. |
| **ANALOG** | Warm saturation. |
| **COMP IN** OUT / IN | OUT = hear it without compression. |
| **EXT SIDECHAIN** | Another track (the kick) drives it (feed-forward only). See Part 1, side-chain. |
| **VU** IN / GR / OUT, **CLIP** + **RESET** | What the VUs show; the lamp lights over 0 dBFS. |
| **MASTER BYPASS** | The untouched sound. No delay. |

### 32. DrumKey (drum tuner)
**For:** retuning the tone of drums (kick, snare body, toms, 808s) while the attack stays as it was.
**Starts neutral:** FORMANT SHIFT 0 = no change.
**Quick start:** **Studio Clean**, **Kick Down A Tone**, **808 Up A Fifth**, **Snare Body Up**, **Tom Tuner**,
**Rim & Perc Up An Octave**, **Low Latency Live**.

| Control | What it does |
|---|---|
| **FOCUS LOW / HIGH** (the two amber handles) | The band that holds the drum's tone. Press **MONITOR** (LISTEN) and drag them until you hear just the "boom". FOCUS shows the pitch it finds there, with the note name. |
| **FORMANT SHIFT** -1200 to +1200 cents | +100 = up a semitone, +1200 = up an octave, -200 = down a whole tone. |
| **THRESHOLD** | Lower it until DETECTION lights on every hit. |
| **SPEED** 15-50 ms | How fast the retune fades in and out on each hit. |
| **PROCESSED TRIM** ±6 dB, **FULL OUTPUT** | The retuned band's level, and the whole output. |
| **MODE** QUALITY / LOW LATENCY | QUALITY = cleanest (21 ms delay), LOW LATENCY = 5 ms for playing live. Your DAW lines the delay up. |
| Meters, **PEAK** lamps, **CLIP RESET** | Input and output; the lamps light over 0 dBFS. |
| **MASTER BYPASS** | The untouched sound. |

### 33. BandMotion (six-band dynamic EQ with filters)
**For:** six EQ bands that only cut (or boost) while a problem is actually there: mud on a vocal, a harsh banjo
pick, a fiddle squeal, a boomy 808 note. Plus high-pass and low-pass filters.
**Starts neutral:** every GAIN and RANGE at 0, so nothing moves.
**Quick start:** **Studio Clean**, **Vocal De-Mud & De-Harsh**, **808 Under Control**, **Banjo Pick Tamer**,
**Fiddle Squeal Fix**, **Hi-Hat Smoother**, **Mix Bus Wide Air**, **Mono Lows**, **Kick Ducks Bass**.

| Control | What it does |
|---|---|
| **BAND SELECT** HP / 1-6 / LP (or click a node) | Which band the knobs below work on. |
| Node on the screen | Drag left / right = FREQUENCY, up / down = GAIN (a fixed boost or cut). Mouse wheel = Q (narrow or wide). |
| **RANGE** | How far the band may dip (or rise) when the problem shows up, e.g. -6 dB. |
| **THRESHOLD** | Lower it until **MOVING NOW** shows the band working on the loud bits. |
| **ATTACK / RELEASE**, **RELEASE MODE** AUTO / MANUAL | How fast it dips and comes back. AUTO lets short peaks go faster. |
| **CHANNEL MODE** STEREO / MID / SIDE | Both sides, only the centre (vocal, kick, bass) or only the width. |
| **SIDECHAIN** INTERNAL / EXTERNAL | Listen to this track, or to the side-chain input (e.g. the kick ducks band 1 of the bass). |
| **DETECTOR** BAND ONLY / FULL RANGE, **SC SOLO** | Listen around the band's frequency or to everything; SC SOLO = hear what it listens to. |
| **HP / LP**: enable, FREQUENCY, SLOPE 6-24 dB/oct, channel, **SOLO** | The filters. SOLO = hear what the filter removes. |
| **LINK ALL BANDS** | Moves every band together. |
| **ANALYZER**: source PRE / POST / SC / OFF, channel, PEAK / RMS, averaging, tilt, fill | Only changes what the screen shows. |
| **MIX**, **OUTPUT** | Blend with the untouched sound; level out. |
| **MASTER BYPASS** | The untouched sound. |

### 34. ChamberPlate (tape echo, echo chamber and plate)
**For:** two classic studio ambiences in a row: a tape echo feeding an echo chamber, then a plate reverb.
**Starts dry:** both WET / DRY knobs at 0. Turn up the one you want.
**Quick start:** **Ambient Space**, **Studio Echo Chamber**, **Tape Into Chamber (STEED)**, **Vocal Plate**,
**Dark Long Plate**, **Banjo Slap Room**, **Fiddle Hall**, **Vintage Lo-Fi Chamber**, **808 Safe Space**.

| Control | What it does |
|---|---|
| **CHAMBER INPUT L / R** | Level going into the chamber. |
| **INPUT FILTER**: TOP CUT, BASS CUT, BELL FREQ + GAIN | Shapes what is sent. Cut the bass so 808s stay out of the room. |
| **TAPE DELAY LEFT / RIGHT**, **LINK**, **SYNC** | Echo times. LINK = same on both sides, SYNC = lock to the song tempo. |
| **FEEDBACK**, **DRIVE**, **MODULATION** (0-10) | More repeats, tape grit, tape wow. |
| **FEEDBACK FILTER**: TOP CUT, BASS CUT, MID GAIN | Darkens or thins each repeat. |
| **ROOM** A small / B medium / C large, **TIME MULTIPLIER** | The room size, and how much longer or shorter it rings. |
| **SPEAKER TYPE**, **FACING**, **MIC TYPE**, **MIC POSITION** | How the room is played into and recorded: different tones and distances. |
| **TAPE ON**, **CHAMBER ON**, **CHAMBER / TAPE** | Switch each part; set the mix of the two. |
| **CHAMBER WET / DRY**, **CHAMBER OUTPUT** | How much chamber you hear, and its level. |
| **PLATE INPUT L / R** (+ LINK) | Level into the plate. |
| **CHARACTER** A-D | Four plate sounds. |
| **DAMPER** 0-10 | Shortens the plate (0 = longest). |
| **PREDELAY** 0-200 ms | A short wait before the plate starts (keeps vocals clear). |
| **BASS CUT**, **TREBLE**, **DRIVE** | Shape and warm the plate. |
| **ANALOG NOISE** | Vintage hiss and hum. Off at 0. |
| **CROSSTALK** | Blends the plate's two sides. |
| **PLATE WET / DRY**, **PLATE OUTPUT L / R** (+ LINK) | How much plate you hear, and the level out. |
| **CLIP** lamps + **RESET** | Light over 0 dBFS. |
| **MASTER BYPASS** | The untouched sound. |

### 35. ChoirForge (eight-voice harmonizer)
**For:** turning one sung line into up to eight harmony voices, from a simple third to a full choir.
**Starts with only your voice:** the eight HARMONY faders at the bottom are down. Raise a fader to hear that voice.

| Control | What it does |
|---|---|
| **KEY**, **CHORD** AUTO / MAJOR / MINOR / SUS4 / 7TH / MAJ7 / MIN7 / POWER, **SCALE LOCK** (GLOBAL page) | Set them to the song. **GENERATE NOTES** makes a ready chord from them. |
| Voice select 1-8 (or **<** **>**) | Which voice the voice controls work on. |
| **PITCH** per voice (or drag its dot on the screen) | Up = higher; sideways on the screen = pan. |
| **MAPPING MODE** SEMITONES / SCALE STEPS / MIDI NOTES (MAPPING page) | How PITCH counts: half-steps, steps in the key (2 = a third), or the notes you play on a MIDI keyboard. |
| **FIXED NOTE** | Makes a voice sing one exact note. |
| **FORMANT** per voice, **GLOBAL FORMANT** | The voice's size: deeper or smaller throat. |
| **FORMANT COMP** | Keeps voices natural when they are pitched far away. |
| **DELAY**, **FEEDBACK**, **FILTER** per voice | Echoes on a voice; darker or thinner. |
| **TIME TOLERANCE**, **CENTS TOLERANCE** | How long / how far you must move before a harmony changes note (stops wobbly harmonies). |
| **GLIDE** (+ **GLIDE SYNC**) | Slides between notes (in ms, or in note values with SYNC). |
| **GLOBAL PITCH**, **SPREAD** | Moves every voice together; spreads them wider in the stereo field. |
| **CORRECTION** OFF / SOFT / STRONG / TO NOTES | Tunes your own lead: gently, hard, or to the keys you hold. |
| **SOURCE INPUT**, **OUTPUT** | Your lead's level in the mix, and the level out. |
| **MODULATION** page: source LFO 1-4 / ENV 1-2 / LOUD / TRACK / SPREAD, DEPTH, ASSIGN TO, LFO RATE + SHAPE, ENV ATTACK + RELEASE | Make voices move by themselves (vibrato, swells, follow your loudness). |
| **SNAPSHOT** 01-08 + **ADD** | ADD stores the current voicing. Pick a snapshot (or automate it) to switch chords during the song. |
| HARMONY faders, mute / solo (MIXER page) | Each voice's level. |
| **MASTER BYPASS** | The untouched sound. |

### 36. EmberStrip (warm channel strip)
**For:** a quick channel: warm saturation, tone, an expander / gate and a one-knob compressor.
**Starts neutral:** everything at 0, the sound passes unchanged.
**Quick start:** **Vocal Warmth**, **Banjo Bite**, **808 Glow**, **Fiddle Smooth**, **Drum Room Gate**,
**Hi-Hat Tame**, **Hot Tape Strip**.

| Control | What it does |
|---|---|
| **SENSITIVITY**, **DRIVE** | How hard the sound hits the saturation, and how much glow / grit (the level stays the same). |
| **HP** 60 / 110 Hz | Removes rumble. |
| **POLARITY** | Flips the wave (fixes a mic that fights another). |
| **TONE**: BASS and HIGH (shelf or bell), MID GAIN + MID FREQ | The EQ. |
| **EXPAND** (+ **GATE** mode) | Turns down what is quiet (room, bleed). GATE closes fully between hits. |
| **COMPRESS** (+ **AGGRESSIVE**) | Evens the level out; AGGRESSIVE = harder and faster. The activity bars show how much each works. |
| **SIGNAL PATH** | Tone before or after the dynamics. |
| **VU** + **CALIBRATION**, **CLIP** + **RESET** | 0 VU = the CALIBRATION level; the lamp lights over 0 dBFS. |
| **OUTPUT** fader | The final level. |
| **MASTER BYPASS** | The untouched sound. |

### 37. GlowLevel (optical leveler)
**For:** smooth, musical levelling with two big knobs, like the classic studio levelers. Lovely on vocals and bass.
**Starts neutral:** GAIN 0 and COMPRESSION 0.
**Quick start:** **Vocal Smooth**, **Bass Leveler**, **Banjo Even**, **Fiddle Glue**, **Hard Limit**, **Auto Ride**.

| Control | What it does |
|---|---|
| **COMPRESSION** (peak reduction) | Turn up until the VU on GAIN REDUCTION moves 3-6 dB on loud parts. |
| **GAIN** 0 to +30 dB, **AUTO MAKEUP** | Brings the level back after the reduction; AUTO does it for you, slowly. |
| **MODE** COMPRESS / LIMITER | Gentle 3:1, or a firm 20:1 that stops peaks. |
| **HI FREQ EMPHASIS** | FLAT (full right) = normal. Turn left and bright, harsh parts get pulled down more. |
| **MIX**, **POST-MIX TRIM** | Blend with the untouched sound (parallel), then the final level. |
| **ANALOG NOISE** (50 / 60 Hz) | Faint hum and hiss for a vintage feel. OFF = clean. |
| **VU** INPUT / GAIN REDUCTION / OUTPUT, **CLIP** + **RESET** | 0 VU = -18 dBFS. The lamp lights over 0 dBFS. |
| **MASTER BYPASS** | The untouched sound. |

### 38. HitContour (transient designer)
**For:** making the start of each hit punchier or softer, and the tail longer or shorter. Drums, 808s, banjo picks.
**Starts neutral:** both AMOUNTs at 0.
**Quick start:** **808 Punch**, **Hi-Hat Snap**, **Banjo Pick**, **Tighten Room**, **Soften Hits**,
**Fat Sustain**, **Parallel Smack**.

| Control | What it does |
|---|---|
| **ATTACK AMOUNT** | + = more punch / snap, - = softer hits. |
| **SUSTAIN AMOUNT** | + = longer tails / more room, - = tighter. |
| **SENSITIVITY** | How quiet a hit can be and still get shaped (dashed lines on the screen). |
| **SHAPE**: attack NEEDLE / NAIL / BLUNT; sustain LINEAR / NONLINEAR / SOFT | The kind of change: thin spike to wide push; whole tail or only the deep tail. |
| **DURATION** attack 0.5-500 ms, sustain 30-1000 ms | How long each region lasts. |
| **MIX**, **OUTPUT** | Blend with the untouched sound; level out. |
| **GUARD** CLIP / LIMIT / OFF | Keeps the output safe: soft clip at 0 dBFS, or a clean limiter at -0.3 dBFS. |
| **OVER**, **REDUCTION**, **RESET** | Times the level went over 0 dBFS, and the guard's biggest grab. |
| Screen | Grey = input, cyan = output, amber = the gain change, over the last 1.6 seconds. |

### 39. ImpactCrown (bigger and louder)
**For:** making a mix or instrument bigger and louder: tuned low end, excitement, punch, then a safe final stage.
**Starts neutral:** every amount at 0 (the -1 dBFS OUTPUT PEAK ceiling only catches overs).
**Quick start:** **Crown Master**, **808 Weight**, **Banjo Sparkle**, **Vocal Forward**, **Wide Hook**,
**Loud + Clipped**, **Trap Knock**.

| Control | What it does |
|---|---|
| **LOW** + **NOTE** D1-D#2 | A low boost tuned to the song's key note. |
| **BODY**, **HIGH**, **FOCUS** | Warmth, air, mids forward. |
| **ENHANCE** | Fresh high harmonics (sparkle) on loud parts. |
| **DYNAMIC PUNCH** | More smack on each hit. |
| **SENSITIVITY** (+ DETECTOR light) | The level where ENHANCE and PUNCH wake up; HIGH = reacts to quiet parts too. |
| **STEREO IMAGE** | Wider sides; mono stays mono. |
| **ENABLE** buttons | Switch each band in / out to compare. |
| **DRIVE GAIN**, final stage LIMIT / CLIP, **OUTPUT PEAK** | Push into the final stage: LIMIT = clean, CLIP = harder and louder. OUTPUT PEAK = the ceiling. |
| **OUTPUT ATTENUATION** | Turns the result down to match levels when comparing. |
| **PEAK** + **RESET** | The loudest output so far. |

### 40. ImpactGuide (resonance tamer)
**For:** finding harsh, ringing frequencies moment by moment and turning only those down. Harsh vocals, ringing
banjo, fiddle squeal, boomy low mids.
**Starts with THRESHOLD at NONE** = no processing.
**Quick start:** **Tame Harsh Vocal**, **Banjo Ring Control**, **Fiddle Squeal**, **Smooth Master**,
**Boomy Low Mids**, **De-Harsh Highs**, **Live Low Latency**.

| Control | What it does |
|---|---|
| **THRESHOLD** NONE to -36 dB | Turn left: how deep it may cut. |
| GAIN REDUCTION screen | What is being cut right now, at every frequency. |
| **FOCUS BAND** (drag the F dot) | Up (+) = listen harder there (cut more), down (-) = leave that area alone. |
| **SHAPE** BELL / LO SHELF / HI SHELF | The focus around the frequency, everything below it, or everything above it. |
| **TILT** DARK / BRIGHT | DARK cuts highs more easily, BRIGHT keeps the highs. |
| **SPEED** SLOW / FAST, **KNEE** HARD / SOFT | Smooth or quick; exact or gentle. |
| **WET / DRY** | Blend with the original. |
| **AUTO GAIN**, **LEVEL MATCH**, **OUTPUT GAIN** | Put back the lost level; LEVEL MATCH sets OUTPUT GAIN once so before and after are equally loud. |
| **MODE** QUALITY / LOW LATENCY | 43 ms (finest) or 11 ms (for live playing). Your DAW lines the delay up. |

### 41. MasterCouncil (five-module mastering chain)
**For:** a full mastering chain: INPUT > TONE > DYNAMICS > FILTER > OUTPUT. **Starts neutral.**
**Quick start:** **Studio Clean**, **Country Trap Master**, **Glue Bus (B)**, **Peak Catcher**, **Mono Bass Width**,
**Vintage Tape Feel**, **Mid Focus (M/S)**.

| Control | What it does |
|---|---|
| Module **POWER** | Puts the module in or out of the chain. |
| Module **ENABLE** | Off = standby: it keeps running so you can compare without a jump. |
| Module **EXPAND** | The METER BRIDGE shows that module's own in / out. |
| **STEREO / DUAL / M/S** + **LINK** | Work on L+R together, on L and R separately, or on mid and side. With LINK off only L (or M) is processed. |
| **INPUT**: gain, TAPE EQ (NAB / IEC), polarity, swap, balance, 90-degree PHASE | Level and repair before anything else. TAPE EQ fixes a tape playback mismatch. |
| **TONE**: four bands with shape, ON, SOLO | EQ; SOLO = hear just that band. |
| **DYNAMICS**: A clean / B smooth optical / LIMIT, AMOUNT, SIDECHAIN filter + LISTEN | Compression or peak catching; the filter stops the lows driving it. |
| **FILTER**: HIGH PASS, PRESENCE, LOW PASS (+ quick buttons) | Rumble, presence, top. |
| **OUTPUT**: WIDTH, MONITOR, L / R faders + link | MONITOR checks L, R, mid, mono or side. **Set it back to STEREO before bouncing.** |
| **METER BRIDGE**: PPM, VU, CORRELATION | Peaks, average, and phase (+1 mono, -1 out of phase). |

### 42. MonitorSphere (speakers on headphones)
**For:** hearing your mix on headphones as if it played through speakers in a room. **Monitoring only: bypass it
before you export.**
**Quick start:** **Studio Stereo Pair**, **Near-field Wide**, **7.1 Upmix Check**, **5.1 Upmix Check**,
**Mono Center Check**, **Closed-back Corrected**, **In-Ear Corrected**.

| Control | What it does |
|---|---|
| **MONITOR SYSTEM** 2.0 / 5.1 / 7.1 | How many speakers around you. |
| **INPUT FORMAT** STEREO / MONO / SURROUND / AMBIX | Normal mixes = STEREO. SURROUND spreads a stereo mix over the whole layout. AMBIX = a first-order pair (W left, Y right). |
| Per speaker: level, **S**, **M** | Solo or mute single speakers. The room picture shows where each one is. |
| **ROTATION** | Turns you in the room. |
| **HEAD TRACKING** (MIDI CC 16-18 or 1-3, or host automation), **CENTER CALIBRATE**, **RATE**, **LOCK** | Follow a head tracker. CALIBRATE = "I'm looking straight ahead now"; RATE smooths it; LOCK stops one axis. |
| **HEAD SIZE**, **EAR-TO-EAR** | Your own head (tape measure round the forehead, and ear to ear round the back). |
| **AMBIENCE**, **SPREAD** | A small room around the speakers; how far apart they stand. |
| **HEADPHONE PROFILE** + **CORRECTION** | Generic EQ for your headphone type. |
| **SCENES A / B / C** | Remember three layouts. |

### 43. StrikeClamp (FET compressor)
**For:** fast, punchy compression for vocals, drums, 808s and plucked strings.
**Starts neutral:** INPUT 0 / OUTPUT 0, nothing under 0 dBFS is touched.
**Quick start:** **Vocal Punch**, **Vocal Grab**, **Drum Smash**, **808 Clamp**, **Banjo Snap**, **Peak Catch**,
**Auto Even**.

| Control | What it does |
|---|---|
| **INPUT** | Drives the sound into the compressor. More INPUT = more squeeze; watch GR on the VU. |
| **OUTPUT** ±24 dB, **AUTO MAKEUP** | Sets the level back after the squeeze, or AUTO does it for you. |
| **ATTACK / RELEASE** 1-7 | 1 = slow, 7 = fast (attack 800 to 20 microseconds, release 1.1 s to 50 ms). |
| **RATIO** 4 / 8 / 12 / 20 / **MAX** | How hard it clamps. MAX = "all buttons in": wild over-compression with grit. |
| **MODEL** MODE A / MODE B | A = gritty colour that grows as it compresses, B = cleaner and smoother. |
| **COMPRESSION OFF** | Takes the gain cell out (colour only). |
| **MIX**, **TRIM** | Blend in the dry sound (parallel); final level. |
| **ANALOG NOISE** (50 / 60 Hz) | Faint hum and hiss. |
| **CLIP** + **RESET** | Output went over 0 dBFS. |

### 44. VoicePress (gate, compressor, ceiling)
**For:** finishing a vocal with three faders: GATE, then COMPRESSION, then an OUTPUT CEILING.
**Starts neutral:** GATE off, COMPRESSION 0, CEILING -1 dB (only stops overs).
**Quick start:** **Vocal Control**, **Rap Lead**, **Soft Ballad**, **Podcast Voice**, **Doubles Tight**,
**Ad-lib Punch**, **Gate Only**.

| Control | What it does |
|---|---|
| **GATE** | Raise until breaths and room noise between lines go quiet, but every word still comes through. |
| **COMPRESSION** | Pull down to even the vocal out: -8 gentle, -12 to -18 a typical lead, -24 heavy. |
| **OUTPUT CEILING** | The loudest any peak can be. -1 dB is safe for streaming. |
| **COMP + CEILING LINK** | Brings the pressed vocal back up so its loudest peaks sit on the ceiling. |
| **SIGNAL PATH** GATE / COMPRESS / LIMIT | Click a stage to switch it in or out. |
| Meters + **RESET** | INPUT LEVEL, how much each stage takes off, TOTAL, OUTPUT PEAK. |

### 45. SilkContour (passive-style tone shaper)
**For:** two classic passive-style tone sections in a row: BROADBAND, then MIDRANGE. Smooth, musical EQ.
**Starts flat:** every BOOST / ATTEN / DIP at 0. Turn a knob, then pick its frequency.
**Quick start:** **Vocal Silk**, **808 Low Trick**, **Banjo Air**, **Fiddle Sweet**, **Slide Body**, **Bass Warm**,
**Mix Polish**.

| Control | What it does |
|---|---|
| **LOW BOOST + LOW ATTEN** at **LOW FREQ** | Each on its own, or both together for the old trick: a deep bump with the mud dipped out above it. |
| **HIGH BOOST** at **HIGH FREQ**, **BANDWIDTH** SHARP / WIDE | Air or presence, narrow or broad. |
| **HIGH ATTEN** at **ATTEN FREQ** 5 / 10 / 20 kHz | Softens the very top. |
| **LOW-MID BOOST**, **MID DIP**, **HIGH-MID BOOST** (MIDRANGE) | Body; clean out boxiness or honk; bite. |
| Per section: **EQ IN / OUT**, **NOISE FILTER** 50 / 60 Hz, **OUTPUT TRIM**, **BYPASS** | Compare, remove hum, set the level, switch the section off. |
| **VU**, **CLIP** + **CLIP RESET** | Each section's output (0 VU = -18 dBFS); lamp over 0 dBFS. |

### 46. MotionField (chorus, delay, reverb + morph)
**For:** chorus, delay and reverb in a row, with a MORPH SLIDER that moves any one control for you.
**Starts dry:** WET / DRY 0. Turn it up to hear the effects.
**Quick start:** **Ambient Space**, **Vocal Throw**, **Banjo Shimmer**, **Fiddle Hall**, **Swell Rider**,
**Wide Chorus**, **Dub Echo**.

| Control | What it does |
|---|---|
| Per effect: **ENABLE**, **INPUT GAIN** | Switch it in; how much of your sound goes in. |
| **CHORUS** TYPE 1 / 2, INTENSITY, WIDTH | Classic two-voice or thick four-voice; depth; stereo spread. |
| **DELAY** SYNC (1/16 - 1/1) or ms, FEEDBACK, HP / LP, MOD, PING PONG | Echo time, repeats, the tone of each repeat, tape wobble, left-right bounce. |
| **REVERB** HUGE / PLATE, DECAY, PREDELAY | Big hall or dense bright plate; how long; the gap before it starts. |
| **ROUTING**: CHORUS TO DELAY, DELAY TO REVERB | Feed one effect into the next. |
| **MORPH**: ASSIGN, RANGE MIN / MAX, slider, **A / B** | Pick a control, set the range, then move the slider (or press A / B). |
| **AUTO** + SENSITIVITY, ATTACK, RELEASE | Your playing moves the morph: louder = further along. |
| **GLOBAL REVERSE**, **RESET PARAM** | Flip the slider; set the range back to 0-100 %. |
| **WET / DRY** | How much effect you hear. |

### 47. ReelAura (tape machine + tape echo)
**For:** tape colour, saturation, wow, flutter and hiss, with a tape echo after it.
**Starts clean:** SATURATION 0, no wow / flutter / noise, echo levels at -INF (the tape's own tone is still there).
**Quick start:** **Ambient Space**, **Warm Bus Tape**, **Vintage 7.5**, **Slapback Vocal**, **Banjo Echo**,
**Hot 808 Tape**, **Echo Return**.

| Control | What it does |
|---|---|
| **INPUT / OUTPUT** faders, **INVERSE LINK** | Drive the tape; level after. INVERSE LINK moves them against each other (more drive, same loudness). |
| **TAPE CHARACTER** A / B / C | Modern and clean, classic and warm, vintage thick and gritty. |
| **SPEED** 15 / 7.5 IPS, **BIAS** | 15 = tight lows, open highs; 7.5 = bigger low bump, softer top. BIAS +3 / +5 = cleaner, duller. |
| **SATURATION**, **WOW**, **FLUTTER**, **NOISE ON** | How hard the tape is hit; slow drift; fast shimmer; hiss. |
| **TRACK SELECT** A / B / A+B | Left only, right only, or stereo. |
| **VU** INPUT / OUTPUT, **CALIBRATION**, **CLIP** + **RESET** | 0 VU = -18 dBFS + calibration. |
| **DELAY**: SLAP / FEEDBACK / PING PONG, LEFT / RIGHT time + **LEVEL**, **SYNC**, **LINK** | One echo, repeats, or bouncing repeats. Turn up LEVEL to hear them. SYNC snaps to notes at the song tempo. |
| **ROUTING** INSERT / SEND - RETURN | Tape + echo, or echo only (for an effects return track). |

### 48. PeakCitadel (look-ahead limiter)
**For:** making the mix louder while no peak ever goes over the OUTPUT CEILING. Put it last on the master.
**Starts with THRESHOLD 0** = no extra loudness.
**Quick start:** **Streaming -1 TP**, **Analog Glue**, **CD 16-bit**.

| Control | What it does |
|---|---|
| **THRESHOLD** | Pull it down: -6 = 6 dB louder, the limiter holds the peaks. |
| **OUTPUT CEILING**, **LINK** | The highest a peak may reach (-1 dBFS is safe for streaming). LINK moves THRESHOLD and CEILING together. |
| **MODE** BASIC / ADVANCED / MULTIBAND | One limiter; band GAINs only change what it listens to; or 5 bands sharing the work. |
| **SHARE**, **ISOLATION** (MULTIBAND) | SHARE high = that band gives way more. ISOLATION 0 = every band ducks the same (safe), 100 = the busiest bands do the work. |
| Per band: GAIN ±18 dB, RELEASE (or LINK to MASTER RELEASE), meters; drag 1-4 on the screen | Band levels, recovery, crossovers. |
| **RELEASE BEHAVIOR** MANUAL / AUTO / AUTO 2 | Set times; quick peaks recover fast; heavy limiting recovers slower. |
| **PROFILE** TRANSPARENT / PUNCH / AGGRESSIVE | 5 ms look-ahead; 1.5 ms keeps the attack; 0.5 ms + soft clip in front. |
| **DOMAIN** DIGITAL / TRUE PEAK / ANALOG | Sample peaks; also between samples (streaming); soft rounded knee. |
| **DITHER**, **QUANTIZE**, **NOISE SHAPING** | Only for the final export (16-bit CD: TYPE A + MEDIUM). |
Latency is 6 ms, reported to your DAW.

### 49. ToneCompass (tone matcher)
**For:** listening to your track and gently steering its tone toward a target shape.
**Starts with AMOUNT 0** = nothing changes. Pick INSTRUMENT and CATEGORY, then raise AMOUNT.
**Quick start:** **Vocal Clean**, **Rap Vocal Forward**, **Mix Polish**, **Warm Mix**, **Banjo Sparkle**,
**Fiddle Smooth**, **808 Focus**, **Hi-Hat Air**, **Make Room (side-chain)**.

| Control | What it does |
|---|---|
| **INSTRUMENT**, **CATEGORY** | What the track is, and the flavour of target. |
| **AMOUNT** | How far it steers toward the target. |
| **LEARN**, **TARGET 1-5**, **LOCK TARGET** | Play a reference you love, press LEARN, let it play, press LEARN again: saved in TARGET 1-5. |
| **CUT / BOOST** | The most it may cut or boost anywhere. |
| **HEAR CHANGE** | Plays only what the cuts (or boosts) are doing. |
| **DYNAMIC - STATIC**, **ATTACK / RELEASE** | 0 follows the music moment to moment, 100 sets one fixed curve. |
| **ZONE LIMITS** (lows, low-mids, high-mids, highs), **DETAIL** | How far it may go in each zone; 100 = precise, 0 = broad. |
| Nodes 1-8, **SELECTED NODE**, **TILT**, **OFFSET**, **HP / LP** | Your own EQ on top. Drag nodes on the screen. |
| **MIX AWARE** + **LEVEL** | Feed the rest of the mix to the side-chain: it makes room where the mix is busy. |
| **STEREO** LINKED / SPLIT L/R / M/S | One curve, or two. |
| **AUTO MAKEUP**, **LIMITER** | Keeps the loudness; stops overs. No latency. |

### 50. StemCouncil (console channel on every stem)
**For:** turning your session into one console. Put one on **every** stem: each becomes one channel of the same desk,
and the strip row at the bottom shows every StemCouncil in the song.
**Quick start:** **Studio Clean**, **Kick Punch**, **808 Solid**, **Hats Crisp**, **Lead Vocal**, **Banjo Bright**,
**Fiddle Smooth**, **Drum Bus Glue**.

| Control | What it does |
|---|---|
| **CHANNEL** 1-16 + name | Where this channel sits on the desk. |
| Strip row | Every StemCouncil's fader, pan, M and S. Move any of them from any plate. |
| Stage chips INPUT > EQ > DYNAMICS > INSERT > OUTPUT | Switch whole stages in or out. |
| **INPUT**: LINE / MIC / ANALOG, TRIM, PAD -20, POLARITY, NOISE (hum 50 / 60 Hz), HPF / LPF | Colour, level and cleanup. |
| **EQ**: LF / LMF / HMF / HF (shelf or bell, GAIN, FREQ, Q), **SOLO** | Four bands; SOLO = hear only what the EQ changes. |
| **DYNAMICS**: gate GATE / EXPAND / DUCK (THRESH OFF = not used), compressor COMPRESSOR / CONSOLE / FAST (THRESHOLD 0 = not used), SIDECHAIN EQ, EXT SC, LISTEN | Gate, then compressor. EXT SC keys from the side-chain input; LISTEN plays the key. |
| **STEREO** STEREO / DUAL / M/S | How dynamics listen: linked, L + R, or mid + side. |
| **INSERT**: TAPE / TUBE / CLIPPER / EXCITER / DE-ESSER / TRANSIENT, AMOUNT, EXPAND (TONE) | One colour processor. AMOUNT 0 = untouched. |
| **GROUP** 1-8, **ASSIGN**, **RENAME**, **LOCK**, **CLEAR**, **CHANNEL LINK** | Groups: LOCK + CHANNEL LINK make the group's faders move together. |
| **TRACK ORDER** UP / DOWN, **BANK**, **VIEW** | Move this channel in the strip row; show 1-8 or 9-16; show only this group. |
| **MASTER**: WIDTH, MAX WIDTH, PAN, PROTECT LOWS, REVERSE, MONITOR, VU CAL / SOURCE | Stereo and checks. PROTECT LOWS = mono under the set frequency. |
| **OUTPUT** L / R faders (LINKED), VU, PEAK + **CLR**, **FADER**, **MUTE**, **SOLO** | Level out. SOLO is solo-in-place across every StemCouncil. |
| **MASTER BYPASS** | The untouched sound. No latency. |

### 51. StackLock (vocal stack alignment)
**For:** locking doubles, harmonies and ad-libs to the lead, in time and in pitch. Put one StackLock on **every**
vocal track: lead, doubles, harmonies, ad-libs. They find each other and all show in the **TRACKS** list.
A fresh StackLock just passes the sound through until you capture a take.

**How to use it (3 steps):**
1. On the lead press **REF**. Each **REF GROUP** (A-D) has one reference: e.g. A = the lead stack, B = the ad-lib
   stack. Give every other track the group it belongs to.
2. Press **CAPTURE ALL** (or **CAP** on single tracks), play the section once, then stop. Every track is captured
   against the song position.
3. Each take is analysed and locked to its reference. While the song plays over a captured part, the aligned take
   plays instead of the original. Edited a take? Capture it again (play over just that part to punch it in).

**Quick start:** **Tight Doubles**, **Loose Natural Doubles**, **Stacked Harmony**, **Ad-lib Follow**, **Time Only**,
**Pitch Only**, **Gang Vocal Width**.

| Control | What it does |
|---|---|
| **TRACKS** list: REF, name / state, CAP, S, M, LVL | Every StackLock in the song. Click REF, CAP, S or M on any row; drag LVL left / right. **1-8 / 9-16** pages. |
| **CAPTURE ALL**, status, TRACKS n / 16, REFERENCES n / 4 | Arms every track. The status says CAPTURING, ANALYSING, ALIGNING, SYNC READY or what is missing. |
| **TIME ON** + **LOCK** (GLOBAL ALIGN) | How far the timing is pulled onto the reference (100 = all the way). |
| **PITCH ON** + **LOCK** | How far the tuning is pulled. Harmonies keep their interval (a third stays a third) and follow the reference's melody. |
| **GLOBAL LINK** | Shares the GLOBAL ALIGN settings, RESOLUTION, STEREO MODE, SOLO MODE and SKIP REF with every linked track. |
| **TIME MODE** A TIGHT / B LOOSE | Tight follows every little push; loose keeps the singer's feel and only fixes the bigger drifts. |
| **PITCH MODE** NATURAL / VIBRATO | NATURAL fixes the pitch line but keeps each singer's own vibrato; VIBRATO copies the reference's wobble too. |
| **TRANSPOSE** ±12 st, **FINE** ±100 cents, **FORMANT** ±12 st | Move the take's pitch; FORMANT changes the voice's colour (bigger / smaller) without changing the note. |
| **NOISE FILTER** AUTO / ON / OFF | Lowers the take's own noise floor between words (ON = stronger). |
| **LVL**, **REF**, **CAP**, **S**, **M** | This track's level and buttons (the same as its row in the list). |
| **TIMELINE**: reference lane (amber) + this track (grey = captured, cyan = aligned) | Drag to select a **region**; double-click = no region; mouse wheel / **SCROLL** to move. |
| **MARKERS**, **OVERLAY** | Show phrase markers; draw the reference over this track. |
| **SPLIT** | Press at two playhead positions to mark a region between them. |
| **SKIP REF** | Leaves the take alone wherever the reference is silent (ad-libs that sing over gaps). |
| **BYPASS REGION** | The selected region plays exactly as sung. |
| **ZOOM - / +**, **FIT**, **RESOLUTION** LOW / MEDIUM / HIGH | View; RESOLUTION = how fine the timing match is (HIGH = finest). |
| **SELECTED REGION**: TIME, PITCH, TIME MODE, TRANSPOSE, FORMANT, FINE | Inside the region these replace the track's own settings. **CLEAR REGION** removes it. |
| **LINK TO PLAYHEAD** | The region follows the phrase being played. |
| **STEREO MODE** SUM / DUAL / MID-SIDE | SUM = one mono take (vocals), DUAL = left and right kept, MID-SIDE = the side is moved in time only. |
| **SOLO MODE** NORMAL / EXCLUSIVE | Several solos at once, or only the newest one. |
| **AUTO SCROLL**, **TOOLTIPS**, **WARNINGS** | The timeline follows the playhead; help lines; problem notes (no song position, no reference, missed samples). |
| **EXPORT CAPTURE** | Writes the aligned take as a WAV to Documents\HEM StackLock (its name says where it starts in the song). |
| **CLEAR CAPTURE**, **CLEAR CACHE** | Forget this track's take; work the alignment out again. |
| **SHORTCUTS** | Opens the help page. |
| **BYPASS** | The untouched sound. No latency. |

**Good to know:** captures live in memory and are **not saved with the project**: after reopening a song, press
CAPTURE ALL and play the part once more. StackLock needs a DAW that sends the song position while it plays (FL Studio, Reaper, Ableton, Cubase,
Studio One do). If yours does not (a simple audio editor may not), the plate warns "host sends no song position".
Capture up to 10 minutes per track.

## Part 4. A good order on a vocal and on a mix

**Vocal:** LevelPilot -> Parametric EQ -> Compressor or Optical Compressor -> Tube Compressor or Tape Saturator
(light) -> sends to Stereo Delay and Reverb (or put them last on the track with a low MIX). Or the one-plugin way:
Lead Suite, then Dynamic EQ 6-Band for the odd harsh note, Vocal Doubler for a double.
**808:** Sub-Bass & 808 Architect (kick on the side-chain) -> Analog Tube Saturator (**808 Harmonics**) ->
Parametric EQ if needed.
**Banjo / slide / fiddle / harmonica:** Transient Shaper or VCA Compressor -> Analog Tube Saturator (light) ->
Stereo Delay -> Reverb.
**Drums:** Transient Shaper -> Tape Saturator -> MixBond or VCA Compressor on the drum bus.
**Mix bus:** MixBond (2-3 dB) -> Tape Saturator (light) -> Parametric EQ (gentle, LINEAR PHASE) ->
Master Limiter (last).

**Vocal stack:** StackLock on every vocal track (lead = REF), then VoicePress or GlowLevel on each, ChoirForge for
extra harmonies, and EchoForge / ChamberPlate on sends.
**Whole session as a console:** StemCouncil on every stem, BusFoundry on the buses, MasterCouncil then PeakCitadel
on the master.

You never need them all. Add one when you hear the problem it solves.

## Part 5. If something goes wrong
- **The plugin does not show up:** check the `.vst3` folders are in `C:\Program Files\Common Files\VST3`, then
  rescan (Part 1). In Audacity, make sure you clicked Enable in the Plugin Manager.
- **No sound changes:** check the plugin isn't bypassed or powered off, and that MIX / DRY-WET isn't at 0 % (the
  delay and the reverb start at DRY on purpose). On the compressors, turn THRESHOLD down: at 0 nothing is touched.
- **"EXT" or "MUSIC DETECT" does nothing:** the side-chain isn't connected (Part 1, side-chain). The plate tells you
  "no side-chain signal".
- **Too loud / crunchy:** lower OUTPUT / TRIM, and keep the Master Limiter last on the master.

All plugins are free for everyone. Made by The Hybrid Elite Mafia.
