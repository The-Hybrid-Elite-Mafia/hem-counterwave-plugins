# Batch 6 control lists (read from the Plate Vault navy plates, 2026-12-17)

## EmberStrip - saturating channel processor (HEM EMBERSTRIP.png)
INPUT / TONE: POLARITY (phase flip), HP (Hz) OFF / 60 / 110, SENSITIVITY -12..+12 dB (input), DRIVE 0-100.
BASS SHELF -12..+12 + shelf/bell shape button; MID SECTION: MID FREQ 100-5k, MID GAIN -12..+12; HIGH SHELF -12..+12 +
shape button. DYNAMICS: EXPAND 0-100 with GATE / EXPAND mode, EXPANSION ACTIVITY meter; COMPRESS 0-100 with AGGRESSIVE
toggle, COMPRESSION ACTIVITY meter. SIGNAL PATH order buttons INPUT -> EQ -> DYNAMICS -> OUTPUT (EQ / DYNAMICS swap).
OUTPUT: VU meter, CLIP lamp + RESET, CALIBRATION (VU 0 reference), OUTPUT fader -48..+12, MASTER BYPASS.

## GlowLevel - optical-style leveling (HEM GLOWLEVEL.png)
GAIN 0-100 (input / makeup gain), COMPRESSION 0-100 (peak reduction), VU meter + METER IN / GR / OUT, CLIP + RESET,
MODE COMPRESS / LIMITER, AUTO MAKEUP OFF / ON, HI FREQ (detector emphasis) 0-100 (100 = FLAT), MIX 0-100 %,
POST-MIX TRIM -18..+18 dB, ANALOG NOISE OFF / 50 Hz / 60 Hz, MASTER BYPASS.

## HitContour - transient shaping (HEM HITCONTOUR.png)
Scrolling screen: INPUT, OUTPUT, SENSITIVITY line, GAIN CHANGE curve, ms time scale. ATTACK: AMOUNT -100..+100,
SENSITIVITY 0-100, SHAPE NEEDLE / NAIL / BLUNT, DURATION 0.5-500 ms. SUSTAIN: AMOUNT -100..+100, SENSITIVITY 0-100,
SHAPE LINEAR / NONLINEAR / SOFT LINEAR, DURATION 30-1000 ms. MIX 0-100, OUTPUT -24..+24, GUARD OFF / CLIP / LIMIT, GUARD
METER (output level + reduction), OVER / REDUCTION readouts, MASTER BYPASS.

## ImpactCrown - enhancement & loudness (HEM IMPACTCROWN.png)
INPUT GAIN -24..+24 dB, SENSITIVITY ladder LOW / MED / HIGH (detector level readout + button). ENHANCEMENT: LOW 0-100,
BODY 0-100, ENHANCE 0-100 (big), HIGH 0-100, each with ENABLE; NOTE / FREQ stepper (G1 = 49 Hz, range D1-D#2: the low
band's tuned note), FOCUS 0-100, DYNAMIC PUNCH 0-100, STEREO IMAGE 0-100. FINAL STAGE: DRIVE GAIN 0-24 dB, CLIP / LIMIT,
GAIN REDUCTION / CLIPPING meter, OUTPUT ATTENUATION fader 0..-24 dB, OUTPUT PEAK ceiling -20..+6 with peak readout +
RESET. MASTER BYPASS. (Preset, SAVE, A/B, UNDO, REDO, SIZE, HELP = studio / tool bars.)

## ImpactGuide - adaptive spectral dynamics (HEM IMPACTGUIDE.png)
INPUT SPECTRUM screen, GAIN REDUCTION screen (per frequency). THRESHOLD (NO PROCESSING .. -36 dB). FOCUS BAND:
FREQUENCY 20-20k, GAIN -12..+12, SHAPE BELL / LOW SHELF / HIGH SHELF, focus curve screen (draggable node). TILT
DARK..BRIGHT, SPEED SLOW..FAST (ms), KNEE HARD / MED / SOFT, WET / DRY 0-100, OUTPUT GAIN -24..+24, AUTO GAIN (power) +
LEVEL MATCH, MODE QUALITY / LOW LATENCY. INPUT / OUTPUT VU meters with PEAK + CLIP lamps. MASTER BYPASS.

## MasterCouncil - modular mastering chain (HEM MASTERCOUNCIL.png)
Five modules (INPUT, TONE, DYNAMICS, FILTER, OUTPUT), each with power, ENABLE, EXPAND, STEREO / DUAL / M/S, LINK.
INPUT: INPUT GAIN -24..+24, TAPE EQ FLAT / NAB->IEC / IEC->NAB, SPEED 7.5 / 15 IPS, L/R POLARITY (L, R, BOTH), SWAP
L<->R, BALANCE L..R, PHASE STEREO / L +90 / R +90. TONE: 4 bands LOW / LOW-MID / HIGH-MID / HIGH, each FREQ, GAIN +-18,
SHAPE (Low Shelf / Wide / Medium / Narrow / High Shelf), ENABLE, SOLO. DYNAMICS: CHARACTER A / B / LIMIT, RELEASE 1-6,
RATIO, AMOUNT, MAKEUP, MIX, GR meter; SIDECHAIN HP / BELL / LP, LISTEN, FREQ, GAIN, Q. FILTER: HIGH PASS (20-300 list +
knob), PRESENCE FREQ + GAIN, LOW PASS (5k-20k list + knob). OUTPUT: WIDTH 0-200 %, MONITOR L / STEREO / R / M / MONO / S,
L / R output faders + link. METER BRIDGE: METER TYPE PPM / VU / CORRELATION, INPUT, GR, OUTPUT meters, CORRELATION
meter, INSTANCE name. MASTER BYPASS.

## MonitorSphere - binaural reference monitoring (HEM MONITORSPHERE.png)
SCENE A / B / C, MONITOR SYSTEM (7.1 Surround, ...), ROTATION < > + RESET, INPUT FORMAT (MONO / STEREO / SURROUND /
AMBIX), CHANNEL LEVELS L R C LFE Ls Rs Lr Rr (dB knob + S + M each), room view with speakers, HEAD TRACKING OFF / ON,
DEVICE, RESTART, CENTER CALIBRATE, RATE, LOCK AXES X Y Z, HEAD MODEL: HEAD SIZE 50-65 cm (CM / IN), EAR-TO-EAR 20-40,
USER PRESET + SAVE + DELETE, AMBIENCE, CENTER TRIM, FRONT SPREAD, SIDE SPREAD, REAR SPREAD (deg), HEADPHONE PROFILE,
CORRECTION OFF / ON, EQ ONLY / SOLO, OUTPUT GAIN L / R, OUTPUT METERS + PEAK RESET, "MONITORING ONLY - bypass before
export" warning, MASTER BYPASS.
Choices: VST3 here is stereo in / stereo out (all hosts), so SURROUND / AMBIX formats decode a stereo-carried source
(stereo -> virtual 7.1 upmix; AMBIX = first-order B-format carried as W+Y on the pair). Head tracking from a device
can't be read inside a VST3 offline-only plugin with no network/USB access: TRACKING = manual yaw (ROTATION) + slow
LFO "listen around" test; DEVICE list shows "none found" honestly.
