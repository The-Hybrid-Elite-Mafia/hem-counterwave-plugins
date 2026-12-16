# HEM Elite Rack: the complete manual

Free plugins from The Hybrid Elite Mafia. Each one does one job, and every knob, button and meter on its plate
really works. This one manual covers all of them.

**Batch 1:** Parametric EQ, Master Limiter, Sub-Bass & 808 Architect, Transient Shaper, MixBond, Tape Saturator,
LevelPilot.
**Batch 2 (0.3.0):** Compressor, VCA Compressor, Optical Compressor, Tube Compressor, Analog Tube Saturator,
Stereo Delay, Reverb.
**Batch 3 (0.4.0):** EQ 6-Band, Dynamic EQ 6-Band, Dynamic EQ 8, Tube Preamp, Vocal Doubler, ThroatShift,
Lead Suite.
**Batch 4 (new in 0.5.0):** Stereo Phase Lab, S.I.P.A, V.P.R.A, VoiceCircuit Channel, VoiceCircuit Resynth,
AirEmber, BandCouncil. More plates follow in later batches, and each gets its chapter here.

**New in version 0.5.0:** the seven batch-4 plugins (chapters 22-28). Each batch comes in its own zip
(`HEM_Elite_Rack_Batch1_win.zip` up to `..._Batch4_win.zip`) so the downloads stay small; install all of them.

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
Optical Compressor, Dynamic EQ 8, ThroatShift, VoiceCircuit Resynth and BandCouncil have a second input called **side-chain**:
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
