# Elite Rack batch 2: every control on the Plate Vault plates (read 2026-12-16 from Drive)

Zero-default rule: every dial/slider starts at 0 unless it must sit on a specific number.

## Compressor (HEM COMPRESSOR.png)
THRESHOLD -60..0 dB | RATIO 1:1 2:1 4:1 8:1 12:1 20:1 inf:1 | ATTACK 0.1-100 ms | RELEASE 10 ms-2.0 s |
KNEE HARD..SOFT | MAKEUP 0..+24 dB | MIX 0-100 % | MODE CLEAN / PUNCH / VINTAGE (toggles) |
SIDECHAIN OFF / HPF / EXT (toggles) | IN + OUT LED meters | COMPRESSION needle meter -30..0 | GAIN REDUCTION bar 0..-20.

## VCA Compressor (HEM VCA COMPRESSOR.png)
THRESHOLD -60..0 dB | RATIO 1:1 1.5 2 4 6 10 20:1 | ATTACK 0.1-30 ms | RELEASE 10-500 ms | KNEE HARD..SOFT |
MAKEUP -12..+24 dB | MIX 0-100 % | MODE CLEAN / PUNCH / VINTAGE | SIDECHAIN INT / HPF / EXT |
VU INPUT + VU OUTPUT | IN + OUT LED meters | GAIN REDUCTION bar 0..-20.

## Optical Compressor (HEM OPTICAL COMPRESSOR.png)
THRESHOLD -40..0 dB | RATIO 1.5:1 2 4 8 12:1 | ATTACK 1-300 ms | RELEASE 10 ms-3 s | KNEE SOFT / MED / HARD |
MAKEUP -12..+24 dB | MIX 0-100 % | MODE CLEAN / SMOOTH / VINTAGE | SIDECHAIN INT / HPF / EXT |
OPTICAL CELL lamp + PHOTO RESISTOR lamp + centre lamp (glow = light in the opto cell) | VU INPUT + VU OUTPUT |
IN + OUT LED meters | GAIN REDUCTION bar 0..24.

## Tube Compressor (HEM TUBE COMPRESSOR.png)
THRESHOLD -50..0 dB | RATIO 1.5:1 .. 20:1 | ATTACK 0.1-100 ms | RELEASE 30 ms-2.5 s | KNEE SOFT..HARD |
DRIVE 0-10 | MIX 0-100 % | power | BYPASS | TUBE / OPTO / FET (character) | OVERSAMPLE (toggle + lamp) |
AUTO GAIN | A/B | settings gear | VU L + VU R | GAIN REDUCTION bar 0..20 | INPUT L/R + OUTPUT L/R meters |
two tubes + centre tube display (glow follows drive / signal).

## Analog Tube Saturator (HEM ANALOG TUBE SATURATOR.png)
INPUT -24..+24 dB | DRIVE 0-10 | SATURATION 0-100 | TONE -12..+12 | MIX 0-100 | OUTPUT -24..+24 |
power | BYPASS | TUBE TYPE 12AX7 / 12AU7 / ECC83 | MODE OD / DIST / FUZZ | FILTER HPF (20 Hz..) + LPF (..20 kHz) |
waveform scope | VU L + VU R | INPUT L/R + OUTPUT L/R meters | three tubes (glow).

## Stereo Delay (HEM STEREO DELAY.png)
TIME L + TIME R 1/64..4 (notes; ms when not synced) | FEEDBACK L + FEEDBACK R 0-100 % | display "< 1/8 SYNC >" |
STEREO / PING PONG | DELAY MODE NORMAL / PING PONG / DUAL / WIDE | TEMPO/SYNC: SYNC, BPM, 120.0 with up/down |
FILTER HPF 20 Hz-1 kHz, LPF 1 kHz-20 kHz | MIX | WIDTH | MOD DEPTH | MOD RATE 0.01-5 Hz | DIFFUSION | DAMPING |
IN + OUT LED meters.

## Reverb (HEM REVERB.png)
PRE-DELAY 0-200 ms | SIZE 0.5-10 | DECAY 0.2-10 s | DAMPING 1k-20k Hz | DIFFUSION 0-100 % |
EARLY REFLECTIONS 0-100 % | MODULATION 0-2 Hz | MIX 0-100 % | OUTPUT -24..+24 dB |
ALGORITHM HALL / PLATE / ROOM / CHAMBER / SPRING (+ display with < >) | REVERB EQ LOW CUT 20 Hz-1 kHz, HIGH CUT 4k-20k |
WIDTH 0-100 % | FREEZE | BYPASS | VU INPUT + VU OUTPUT | IN + OUT LED meters.
