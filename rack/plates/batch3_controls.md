# Elite Rack batch 3: every control on the Plate Vault plates (read 2026-12-16 from Drive)

Zero-default rule: every dial/slider starts at 0 unless it must sit on a specific number.

## EQ 6-Band (HEM EQ 6-BAND.png)
EQ power | A / B | COPY / PASTE | RESET | 6 bands: TYPE (BELL / LOW SHELF / HIGH SHELF / NOTCH), FREQ, GAIN +-18, Q |
HPF ON / FREQ 20-1000 / SLOPE 6-24 dB/Oct | LPF ON / FREQ 1k-20k / SLOPE | MODE PARAMETRIC / GRAPHIC / DYNAMIC /
LINEAR | SHELF SLOPE 6-24 dB | response screen with draggable band dots + live spectrum.

## Dynamic EQ 6-Band (HEM DYNAMIC EQ 6-BAND.png)
INPUT / OUTPUT +-24 with VU meters | DYN on | EQ on | BYPASS | MODE BELL / SHELF / NOTCH |
6 bands: power, S (solo), UP (upward), FREQ, GAIN +-18, Q, DYN readout | THRESHOLD -60..0 | RATIO 1-8:1 |
ATTACK 0.1-100 ms | RELEASE 10-2000 ms | screen with static + live curve and spectrum.

## Dynamic EQ 8 (HEM DYNAMIC EQ 8.png)
UNDO / REDO / SIZE / HELP | INPUT / OUTPUT faders -24..+12 with L/R peak meters + held peak | ACTIVE | BYPASS |
MODE DOWNWARD / UPWARD | DETECT PEAK / RMS / EXT KEY (+ key lamp) | ATTACK | RELEASE | KNEE 0-12 dB |
8 bands: power, FREQ, GAIN, Q, THRESH, RATIO 1-20:1 | screen with dots, live curve, spectrum.

## Tube Preamp (HEM TUBE PREAMP.png)
GAIN -20..+40 | BASS / MID / TREBLE +-12 each with its frequency knob | OUTPUT -12..+24 | TUBE STAGE 12AX7 / 12AU7 /
6L6 | DRIVE 0-10 | CHARACTER CLEAN / WARM / VINTAGE | PRESENCE 0-10 | HPF 20 (off)-160 | LPF 5k-20k (off) |
IN / OUT meters | VU DRIVE | two glowing triodes.

## Vocal Doubler (HEM VOCAL DOUBLER.png)
VOICE 1 / VOICE 2 +-12 each with SOLO + MUTE | PAN 1 / PAN 2 | OFFSET 0-50 ms | WIDTH 0-200 % | SPREAD | MIX |
PHASE | MODE NATURAL / WIDE / OCTAVE / HARMONY | MODULATION RATE / DEPTH / DETUNE | FORMANT SHIFT / BLEND |
VU INPUT + VU OUTPUT | lead / doubles waveform screen.

## ThroatShift (HEM THROATSHIFT.png; "HEM NOTEFORGE.png" is a second picture of it)
FLATTEN on + NOTE (NEAREST, C..B) + RANGE | PITCH +-12 with FINE and M1 / M2 / AM / PT depth knobs | CENTER
readout (note, pitch, formant) + LINK OFFSET | FORMANT +-12 with M1 / M2 / AM / PT depth knobs | MIX | BYPASS |
M1 and M2: LFO / SEQ, SYNC, SHAPE (sine, triangle, saw up, saw down, square, random, drawn), shape screen,
DRAW / ERASE / BROWSE / SAVE / DELETE, RATE, PHASE, WARP, SMOOTH, LEVEL (M2 also STEPS) | AM: LIVE INPUT,
envelope screen, ATTACK, RELEASE, LEVEL | PT: LIVE INPUT, pitch screen, SMOOTH, OFFSET, LEVEL |
ROUTING: source M1 / M2 / AM / PT, target PITCH / FORMANT, DEPTH, ASSIGN, CLEAR, EXPAND / COLLAPSE |
UNDO / REDO / SIZE / HELP.

## Lead Suite (HEM LEAD SUITE.png)
INPUT +-24 | GATE THRESHOLD (-80 = off), ATTACK 0.1-50, HOLD 0-200, RELEASE 10-1000 + open lamp | COMPRESSOR GR
needle, RATIO 1.1-12, THRESHOLD -60..0, ATTACK 0.1-30, RELEASE 10-300, KNEE SOFT / HARD | EQ LF / LMF / MF / HMF /
HF: ON, FREQ, GAIN +-15, Q | DE-ESSER FREQ 6-12 kHz, AMOUNT + reduction meter | SATURATION DRIVE 0-100, TAPE /
TUBE / ANALOG / SOLID | OUTPUT +-24 | A / B (bottom bar) | BYPASS | spectrum + EQ curve | IN / OUT meters.

Plate ambiguities chosen: LeadSuite has no separate makeup knob, so OUTPUT is the makeup (the presets set it);
ThroatShift's NOTEFORGE picture is not a separate plugin; Vocal Doubler MIX starts at 0 (just the lead).
