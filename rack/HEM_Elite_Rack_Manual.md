# HEM Elite Rack: the complete manual

Free plugins from The Hybrid Elite Mafia. Each one does one job, and every knob, button and meter on its plate
really works. This one manual covers all of them.

**Batch 1 (in this download):** Parametric EQ, Master Limiter, Sub-Bass & 808 Architect, Transient Shaper,
MixBond, Tape Saturator, LevelPilot. More plates follow in later batches, and each gets its chapter here.

**New in version 0.2.0:** every plate now uses photoreal 3D controls (knobs, faders, buttons, lights and VU meters
rendered in Blender), a double-resolution frame that stays sharp on 4K and 200 % screens, and smoky glass with the
circuit board faintly behind it. Every dial and slider now **starts at 0** unless the job needs a set value (a
frequency, a time, a ratio, MIX at 100 %, the limiter's -1 dB ceiling). So a fresh plugin does nothing until you
turn something up.

---

## Part 1. Install (Windows, 64-bit and 32-bit)

Each plugin is a folder ending in `.vst3`, for example `HEM_MixBond.vst3`. One folder holds both the 64-bit and the
32-bit version, and your DAW picks the right one by itself.

### The easy way: let Claude on your PC do it
Open `INSTALL_PROMPT_FOR_PC_CLAUDE.md` (it comes with the zip), copy all of it, paste it into Claude on your Windows
PC and send it. Say yes when Windows asks "allow changes". Then do the "find them in your DAW" step below.

### By hand
1. Unzip `HEM_Elite_Rack_win.zip`.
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
MixBond, Transient Shaper, LevelPilot and the Sub-Bass & 808 Architect have a second input called **side-chain**:
another track (usually the kick or the beat) can control them.
- **FL Studio:** on the track you want to feed in, right-click the send knob to the target mixer track and choose
  **Sidechain to this track only**. Then, in the plugin's wrapper menu, under **Processing**, set the input port of
  the side-chain to that track.
- **Reaper:** on the plugin's **2 in 2 out** pin button, connect inputs 3/4. Send the kick track to channels 3/4 of
  this track.
- **Ableton / Cubase / Studio One:** pick the source track in the plugin's side-chain menu at the top of the
  plugin window.
- **Audacity** has no side-chain. Those plugins work there anyway; only the "EXT" / "MUSIC DETECT" features need it.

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

---

## Part 4. A good order on a vocal and on a mix

**Vocal:** LevelPilot -> Parametric EQ -> (your compressor or MixBond with fast attack) -> Tape Saturator (light).
**808:** Sub-Bass & 808 Architect (kick on the side-chain) -> Parametric EQ if needed.
**Drums:** Transient Shaper -> Tape Saturator -> MixBond on the drum bus.
**Mix bus:** MixBond (2-3 dB) -> Tape Saturator (light) -> Parametric EQ (gentle, LINEAR PHASE) ->
Master Limiter (last).

You never need them all. Add one when you hear the problem it solves.

## Part 5. If something goes wrong
- **The plugin does not show up:** check the `.vst3` folders are in `C:\Program Files\Common Files\VST3`, then
  rescan (Part 1). In Audacity, make sure you clicked Enable in the Plugin Manager.
- **No sound changes:** check the plugin isn't bypassed, and that MIX / DRY-WET isn't at 0 %.
- **"EXT" or "MUSIC DETECT" does nothing:** the side-chain isn't connected (Part 1, side-chain). The plate tells you
  "no side-chain signal".
- **Too loud / crunchy:** lower OUTPUT / TRIM, and keep the Master Limiter last on the master.

All plugins are free for everyone. Made by The Hybrid Elite Mafia.
