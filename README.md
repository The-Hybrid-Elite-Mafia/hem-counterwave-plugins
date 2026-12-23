# HEM CounterWave Plugins

**Hybrid Elite Mafia** restoration plugins (VST3, Windows x64) built on the HEM CounterWave engines.
Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.

100% offline: no telemetry, no internet, no accounts.

## The plugins

| # | Plugin | Kind | Latency (48 kHz) | Status |
|---|--------|------|------------------|--------|
| 1 | **HEM CounterWave Render** | Offline clip restoration: capture, ANALYZE, approve, RENDER | 0 (renders the captured clip) | Built and verified |
| 2 | **HEM Sibilance Zero** | Real-time de-esser (app stage 3) | 53-107 ms (LOOKAHEAD knob) | Built and verified |
| 3 | **HEM Hum Null** | Real-time hum and whine remover | 0 | Built and verified |
| 4 | **HEM Resonance Guard** | Real-time resonance / whistle tamer (app stage 4) | 107 ms (FAST) / 171 ms | Built and verified |
| 5 | **HEM Haze Clean** | Real-time haze and shimmer remover (app stage 2) | 149 ms | Built and verified |
| 6 | **HEM Declip Live** | Real-time, low-latency clip repair (app stage 5b) | 12.7 ms | Built and verified |
| 7 | **HEM Analysis Meters** | Read-only: Artifact Map, Musical DNA, Correction Budget, loudness | 0 | Built and verified |

Every plugin loads dead flat: the default output is the input (delayed by the reported latency), bit for bit, and so
are BYPASS and 0 % / MIX 0. Nothing allocates, locks or touches files on the audio thread.

## HEM mixing plugins (new engines, same faceplate treatment)

Built from Steve's four mockups: every painted control is cut out of the art and put back as a real, working
control. These use brand-new engines (the CounterWave engines only clean and repair).

| Plugin | Kind | Latency | Status |
|--------|------|---------|--------|
| **HEM GraphicForge** | Ten-band graphic EQ (31 Hz-16 kHz, +-12 dB), ANALOG saturation, polarity, output trim, peak meters | 0 | Built and verified |
| **HEM DepthMatrix** | Layered delay & reverb: 4 tape delays + 4 reverbs, routing matrix, 8-strip mixer | 0 | Built and verified |
| **HEM ConsoleCore** | Console channel strip: preamp + THD, HP / LP, compressor, gate / expander, 4-band EQ, width, VU, side-chain | 0 | Built and verified |
| **HEM ChannelMatrix** | Modular channel strip: PRE, EQ, dual-band dynamics, compressor, gate and a real VST3 INSERT slot in any order, MASTER, channel link | 0 + the insert's | Built and verified |

### HEM GraphicForge: how to use it

- **Sliders** (31 Hz .. 16 kHz, -12 to +12 dB). The ten bells are solved together, so the sound really lands on the
  number in each box (tested with sine tones: within 0.4 dB on musical curves, 0.24 dB for one slider on its own).
  Double-click = 0 dB, wheel = 0.5 dB, Shift = fine. Matched filters keep the 16 kHz band's shape at 44.1 kHz.
- **EQ IN / OUT**, **ANALOG** (warm saturation: about 1 % harmonics at -6 dBFS, quiet parts untouched, anti-aliased),
  **POLARITY L / R**, **OUTPUT** (-18 to +18 dB), **MASTER BYPASS** (lit = processing). Switches crossfade over 10 ms.
- **TRIM**: shows the highest output peak since RESET; click the number to set OUTPUT so that peak lands at -1 dBFS.
- **OUTPUT PEAK**: live needles in dBFS; the red lamp lights over 0 dBFS (CLIP RESET).
- **PRESET** arrows (13 factory presets: EQ Clean, 808 Weight, Banjo Sparkle, Fiddle Air, Hi-Hat Crisp ...), **SAVE**
  (a new User preset file in `%APPDATA%\HEM\GraphicForge\Presets`), **A / B**, **UNDO / REDO** (64 steps), **FLAT**, **HELP**.
- Default load is the input bit for bit; nothing allocates on the audio thread; about 0.6 % of one core at 48 kHz.

### HEM DepthMatrix: how to use it

Signal flow: input -> the four delays (mixer strips 1-4) -> **ROUTING MATRIX** (each delay sends to PLATE, ROOM, HALL,
HUGE and/or straight to the OUTPUT) -> the four reverbs come back on strips 5-8 -> **WET / DRY** -> **OUTPUT**.

- **DELAY EDITOR** tabs pick which delay the knobs show. **TIME 1** = left echo, **TIME 2** = right echo (1 ms-2 s,
  measured to the sample); **SYNC** puts them on the song tempo in notes (1/64 .. 2/1, dotted and triplet; the box under
  SYNC = TIME 1's note). **FEEDBACK** (tape-toned, soft-saturated: stable even at 100 %), **OFFSET** (pulls left/right
  apart), **MOD DEPTH / RATE** (tape wow and flutter).
  - **DUAL ECHO** stereo echo; **TRIGGER ECHO** only the hits (AUTO: a 6 dB jump over the recent level) or only while
    you hold **MANUAL** (dub throws), ENABLE off = everything; **SLAPBACK** one tape slap, **VSO** 7.5 / 15 / 30 IPS =
    dark / classic / bright; **ENSEMBLE** six moving voices 5-40 ms behind, **NARROW .. WIDE**.
- **REVERB EDITOR** tabs: PLATE, ROOM, HALL, HUGE (8-line feedback delay networks). **RT** = decay time to -60 dB
  (0.1-20 s, measured within 20 %), **RT LOW** below 250 Hz, **RT HIGH** above 4 kHz, **PREDELAY** 0-500 ms, **SIZE**
  50-200 % (the mockup printed "HUGE DECAY" on this knob for every reverb; it is the room size).
- **ROUTING MATRIX**: 20 send knobs, OFF (fully left) or -48 .. +6 dB.
- **Mixer strips**: fader +12 .. -48 dB (the mockup's scale printed -24 twice; fixed), bottom = silent; **HP** 20 Hz-1 kHz,
  **LP** 1-20 kHz; **EN** off = that engine is switched off (no CPU); **SOLO** (solo in place), **MUTE**.
- **INPUT / OUTPUT** -24 .. +24 dB with peak meters, **WET / DRY** (0 % = the input, bit for bit; it loads at 0 %), **LOCK MIX** (presets
  and A/B keep your WET / DRY), **MASTER BYPASS**, 10 factory presets (Dub Throw, Country Slap, Banjo Space, Vocal Plate,
  Fiddle Hall, Wide Ensemble ...), **SAVE**, **A / B**, **UNDO / REDO**, **HELP** (the ? button or HELP).
- All 132 sound controls are proved wired through a simulated host. About 6-8 % of one core with all 8 engines running.

### HEM ConsoleCore: how to use it

Signal flow: **INPUT** preamp, then the four blocks in the **SIGNAL ORDER** row at the bottom (FILTER, DYNAMICS, EQ,
OUTPUT; drag a block onto another place to reorder them).

- **INPUT**: **LINE GAIN** -20 .. +20 dB (clean), **PAD** -20 dB, **POLARITY**, **ANALOG THD** 0-10 % (measured on a
  1 kHz tone at -6 dBFS: 1 / 3 / 10 % land on 1.00 / 3.00 / 9.97 %), **PRE DRIVE** (the mockup's MIC GAIN: how hard the
  analog stage is hit, with the level held, so it only changes the grit). **HP** (fully left = OFF, then 20 Hz-1 kHz) and
  **LP** (1-20 kHz, fully right = OFF): -3 dB exactly on the number. **FAMILY MODE** CLASSIC = HP 18 / LP 12 dB per octave,
  EXTENDED = 24 / 24. **FILTER SPLIT** ON = the filters are their own block, OFF = they run inside the EQ block.
- **COMPRESSOR**: THRESHOLD, RATIO 1:1 .. INF:1, FAST ATTACK (0.5 ms; off = 10 ms), RELEASE 10 ms-2 s, soft knee.
  **GATE / EXPAND**: GATE drops the quiet parts by RANGE (0-60 dB); EXPAND turns them down 2 dB per dB under THRESHOLD.
  Each has its own GR meter. **DYNAMICS ENABLE**, **POST EQ** (lit = dynamics after the EQ; it swaps the two blocks).
- **ROUTING** = what the dynamics listen to: PRE (the preamp), INS (their own input), POST (the compressor listens to its
  own output, the softer vintage feel). **EXT SC** / **INT-EXT** = the host's side-chain input (falls back to INT when the
  host has nothing connected). **EQ TO SC** = the EQ shapes what the dynamics hear instead of the sound.
- **FOUR-BAND EQ**: LF and HF shelf or bell, LMF and HMF bells with Q, +-18 dB (gains land exactly on the number).
  **CHARACTER** A keeps the bell width, B narrows it as you boost. **EQ SOLO** = hear only what the EQ changes.
- **MASTER**: **OUTPUT** fader +18 .. -36 dB, bottom = silent, with the output peak meter beside it (the mockup's scale was
  uneven; it is now even). **WIDTH** 0-200 % above **PROTECT LOWS** (the lows stay put), **MAX WIDTH** = the widest it can
  go while staying mono-safe, **REVERSE L/R** (the mockup's glyph was unclear), **VU SOURCE** IN / OUT, **CLIP** lamp
  (over 0 dBFS, held until **CLIP RESET**; the mockup had a dead PRESET plaque there), **MASTER BYPASS**.
- **VU**: 0 VU = -18 dBFS sine, 300 ms ballistics, a real VU scale (the mockup's numbers were in the wrong places).
- **PRESETS**: 11 factory (Neutral = the default, every dial at 0; 808 Keeper, Banjo Bite, Vocal Up Front, Fiddle Air, Harmonica Tame, Slide Guitar
  Sheen, Trap Hats Crisp, Bus Glue, Analog Warmth, Studio Clean = the painted setting), **SAVE** (`%APPDATA%\HEM\ConsoleCore\Presets`), **A / B**,
  **UNDO / REDO**, **HELP**.
- All 44 sound controls are proved wired through a simulated host (VU SOURCE proved silent: it only picks the meter).
  Default load peaks well under 0 dBFS, MASTER BYPASS = the input bit for bit, about 1.5 % of one core, nothing
  allocates on the audio thread.

### HEM ChannelMatrix: how to use it

Signal flow: **INPUT** fader, then six modules left to right in the coloured tabs (PRE, EQ, DUAL DYNAMICS, COMPRESSOR,
GATE, INSERT by default; drag a tab onto another place to reorder, 720 orders), then **MASTER** (WIDTH, LIMITER, OUTPUT).

- **Every module**: power button = **ENABLE** (dark = skipped, no CPU); **EXPAND** = make it the CURRENT module (click its
  tab does the same; the arrows at the ends of the tab row move the CURRENT module); **STEREO / DUAL / M/S** (DUAL =
  left and right dynamics work on their own, so it is greyed on PRE, EQ and INSERT).
- **PRE**: SATURATION amount + ODD / EVEN / DENSE / EXTREME, **HP** and **LP** (fully left / right = OFF), **SLOPE** 6-24 dB
  per octave, **RESONANCE**, **LOW BUMP** off / +2 / +4 dB.
- **EQ**: four bands with FREQ, GAIN (+-18 dB), Q; LOW / HIGH SHELF or BELL, LOW-MID / HIGH-MID WIDE, NARROW or PARAM.
- **DUAL DYNAMICS**: BAND 1 (lows below FREQ) and BAND 2 (highs above FREQ), each COMP / EXPAND / LIMIT at THRESH with
  OUTPUT, a GR meter and a headphone LISTEN button.
- **COMPRESSOR**: THRESHOLD, RATIO, ATTACK, RELEASE, MIX (parallel), OUTPUT, CHARACTER VCA / FET / OPT / SOFT, SIDECHAIN
  filter LOW SHELF / BELL / HP with FREQ and Q, LISTEN.
- **GATE**: GATE or EXPAND, THRESHOLD (opens), CLOSE (shuts; the mockup's third knob), FLOOR, ATTACK, RELEASE, SC HP /
  SC LP filters with their FREQ knobs, LISTEN, LINK (listens through the compressor's side-chain filter).
- **INSERT**: pick any VST3 effect installed on the computer (the list comes from the standard VST3 folders; SCAN looks
  again). It runs inside the strip with its own latency reported to the host; click the INSERT screen to open its own
  window (Windows). DRY/WET + MIX blends it, SIDECHAIN MAIN / EXT, LISTEN = hear only what it changes. The inserted
  plug-in and its settings are saved with the project; a missing plug-in is named on the screen instead of failing.
- **MASTER**: WIDTH 0-200 %, MONITOR STEREO / MONO / L / R / M / S, LIMITER (-0.3 dBFS ceiling), POLARITY, INPUT and
  OUTPUT faders (+18 .. -24 dB, bottom = silent), the output meter (the top mark is 0 dBFS; held peaks until PEAK RESET),
  VU with IN / OUT / GR source and **VU CAL** (the mockup's unlabelled knob), MASTER BYPASS (lit = processing).
- **CHANNEL LINK** (bottom row): every ChannelMatrix open in the same program gets a CH number. LINK + GROUP A-D ties
  channels together live; LINK SCOPE (ALL, EQ, DYN, GATE, COMP, INSERT), EXCLUDE SIDECHAIN and FOCUS CURRENT / ALL pick
  what follows. **COPY** FROM / TO copies once (this channel's scope decides what). **EXT SIDECHAIN**: KEY SOURCE INT /
  EXT, CHANNEL L+R / L / R / M / S, key HP (100 Hz) and LP (8 kHz). The four tabs open help pages.
- **PRESETS**: 11 factory (Neutral = the default, every dial at 0; 808 Sub Control, Banjo Pop, Fiddle Silk, Harmonica Smooth, Slide Guitar Glide,
  Trap Hat Shine, Lead Vocal Forward, Bagpipe Tame, Mix Bus Glue, Studio Clean = the painted setting), click the name for the list, **SAVE**
  (`%APPDATA%\HEM\ChannelMatrix\Presets`), **A / B**, **UNDO / REDO** (64 steps), **HELP**.
- All 85 controls are proved wired through a simulated host with a real VST3 (HEM GraphicForge) in the INSERT: 82 change
  the sound exactly as the engine does, 3 only change meters or routing. MASTER BYPASS = the input bit for bit; the
  insert's latency (HEM Sibilance Zero, 5119 samples) is reported and the dry path is aligned with it.

## HEM Analysis Meters: how to use it

Put it last on the cleaned track. For the DNA verdict, the Correction Budget and the residual, send the **untouched
original** (the same audio before the cleaning chain) to its side-chain input, named "Original (side-chain)".
Without it the panel still shows the map, loudness, peak, crest and the DNA summary of the track.

- **ARTIFACT MAP**: the last 8 s as a time x frequency map; amber marks = clicks the app's song analyser found, red =
  hard-clipped runs the app's declip detector found. DISPLAY MODE up = each band's average and maximum.
- **MUSICAL DNA**: long-term spectra (cyan = this track, amber = original, grey = residual), DNA WEIGHTING changes only
  how they are drawn (A, C, FLAT, MUSICAL = +3 dB per octave). Text lines = the app's DNA and Budget verdicts.
- **Needles**: left = METER SCALE (VU, LUFS, PEAK, K-14) over the TIME WINDOW (3 s, 1 s, since RESET, 400 ms);
  right = crest (peak minus RMS over 3 s).
- **CORRECTION BUDGET & METERS**: input peak / RMS, the budget's worst item (100 % line), residual vs the original.
  BUDGET TARGET sets the tonal-balance item's limit (app Normal = 1.0 dB). DNA USED = worst DNA check as a share of its limit.
- **REF TONE BALANCE** crossfades what you hear toward the original (100 % = the original, bit for bit); **MONITOR**
  plays only the residual; **RESET MAX / HOLD** clears peak hold, integrated loudness and the analysis.

## HEM CounterWave Render: how to use it

1. Put it on the track with the clip.
2. Press **ANALYZE** (the lamp blinks) and play the clip from its start. The plugin records what it hears.
3. Press **ANALYZE** again when the clip is done (or just stop the transport). The real CounterWave Continuum
   scan runs on the clip; the screen shows what it found. Hover the screen to read the full plan.
4. Press **RENDER** to approve the plan. The whole clip is restored with the unchanged CounterWave engines,
   guarded by Musical DNA and (with BUDGET GUARD on) the Correction Budget.
5. Play the clip again: you hear the restored version at exactly the same place on the timeline.
   Flip **MONITOR** up to hear only what was removed. **BYPASS** gives you the input, bit for bit.

Controls (all start at zero, so a fresh instance changes nothing):

| Control | Engine it drives |
|---|---|
| DE-NOISE | Steady hiss removal (MMSE-LSA; abstains when hiss is not confirmed) |
| DE-CLIP | A-SPADE declipper |
| DE-CLICK | Impulse Zero declick |
| DE-HUM | Hum Null (mains hum families, steady whines). A low tone that rests, is struck again or moves in level is left alone as bass, and so is one it cannot judge; the status line says so |
| SPECTRAL | The Gentle / Deep cleaning stage (haze, shimmer, sibilance, resonance) |
| CLEAN MODE | GENTLE or DEEP settings for the spectral stage |
| RESTORATION DEPTH | Master strength for every module (0 = nothing changes) |
| BUDGET GUARD | Correction Budget on / off (Musical DNA always guards) |
| OUTPUT GAIN | -12 to +12 dB |
| SPACE RECLAIM | The app's Space Reclaim (de-reverb, app v1.3.0): turns down diffuse room / reverb sound that is decorrelated between left and right; keeps attacks, centred dry parts and everything below 120 Hz. Turning it up is the switch, and it cuts even when the room sounds intended (the app's 'force'), so set it by ear. Mono clips: report only. Since 0.1.1. |

Meters (left): **MUSICAL DNA** shows PASS (share of the DNA checks the restored clip passes) and MARGIN (how far the
worst check is from its limit). **CORRECTION BUDGET** shows USED (largest share of any budget item spent) and CHANGE
(energy of what was changed, -60 dB to 0 dB re song). All are measured after RENDER; nothing is simulated.

Limits: one clip per instance, up to 10 minutes; the captured clip is not saved with the project (render again after
reopening). ARA2 is not built yet; capture-then-render works in every host.

## Verification (run on every build)

Each plugin has a core test (the live engine against the app engine on the CounterWave lab material) and a plugin test
(the real VST3 processor driven like a DAW: every control is sent as a host parameter and must reach the engine), plus
the Steinberg VST3 validator in extensive mode. Linux and Windows (MSVC, GitHub Actions) both run all of them.

| Plugin | App engine | Path | Measured, app vs plugin | Verdict |
|---|---|---|---|---|
| Render | Continuum analyze + approve + execute | Offline render | Bit-identical to the app; lab song SDR 24.1 -> 24.8 dB | Same as the app |
| Sibilance Zero | Stage 3 sibilance | Streaming STFT | Burst error reduced 0.60 dB app / 0.60 dB plugin; clean material untouched (-300 dB) | Matches |
| Hum Null | Hum Null | Zero-latency tracking notches | Listens for 10 s first and leaves alone what rests, stops or moves in level (bass). Hum left after 14 s at -35 dB: voice -15.5 app / -14.8 plugin, mix 50 Hz -11.3 / -0.1 (not sure, left alone), 60 Hz -12.8 / -8.5; at -22 dB up to 10 dB less removed than the app | Works, weaker than the app; a bass held level for over 10 s on a mains frequency cannot be told from hum |
| Resonance Guard | Stage 4 resonance | Streaming STFT | Whistle removed 2.9/2.9 dB (Gentle), 5.4/5.4 dB (Deep); voice Deep 9.0 app / 8.6 plugin (budget) | Matches |
| Haze Clean | Stage 2 shimmer / haze | Streaming STFT | Voice 2.41/2.42 dB (Gentle), 4.57/4.59 dB (Deep) | Matches |
| Declip Live | Stage 5b declip runs (LSAR) | Low-latency block repair | 0 differing samples on 6 lab cases; voice -6 dB SDR 11.6 -> 14.2 dB | Same as the app's stage; A-SPADE (Render) is 3-4 dB better |
| Analysis Meters | SongAnalyzer, declip detector, Musical DNA, Correction Budget, BS.1770 | Analysis (worker thread) | Integrated loudness identical; clicks 36/36, clip runs 523/523, DNA and budget values identical | Same as the app |

## Building

CMake 3.25+, C++23 (MSVC 2022 or GCC 13). The Steinberg VST3 SDK is fetched at configure time.

```
cmake -S . -B build
cmake --build build --config Release
```

`tools/make_<plugin>_assets.py` rebuild each faceplate's resources from `art/faceplates` (Steve's art);
`tools/<plugin>_editor_shot.cpp` draw the real editor offscreen to a PNG on Linux.
`engine_kit/` is a read-only copy of the CounterWave engines (commit 959786ce, v1.1.1).

## Licence notes

These plugins are free for everyone; Steve does not sell them. Neither item below is in them.

- The forward/backward AR gap method relates to patent US 5,673,210 (Etter). It is not the default and these plugins do not enable it.
- The AI Rebuild models were trained on non-commercial MoisesDB data. AI Rebuild is not in these plugins.

VST is a trademark of Steinberg Media Technologies GmbH.
