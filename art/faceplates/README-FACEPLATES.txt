HEM CounterWave Plugins - faceplate art from Steve (made with ChatGPT). For the plugin project.
LOOK: 3D-rendered like all HEM plugins (see "How every plugin must look" in the project instructions).
Rule: fix small art flaws in code on the Claude side. Do NOT send the art back to ChatGPT.

WHICH CONTROLS SHEET GOES WITH WHICH PLUGIN (matched by the parts on each sheet)
- Render:           plate 2, finished look 1, controls sheet 3 (ANALYZE / RENDER buttons)
- Analysis Meters:  plate 4, finished look 5, controls sheet 21 (LUFS / dB / % readouts)
- Declip Live:      plate 7, finished look 8, controls sheet 6 (clipped-wave scope, 1.3 ms readout)
- Haze Clean:       plate 10, finished look 11, controls sheet 9 (green/cyan knobs, star scope, "0.74" readout)
- Resonance Guard:  plate 13, finished look 14, controls sheet 12 (LOCK button)
- Hum Null:         plate 18, finished look 16, controls sheet 15 (NULL LOCK button)
- Sibilance Zero:   plate 19, finished look 17, controls sheet 20 (AUTO button)
(File names 6, 12 and 15 were guessed before matching; this list is the right one.)
ALL 21 PICTURES ARE HERE (7 plugins x empty plate, finished look, controls sheet).
Note: the readouts and screens on sheet 21 show sample numbers/pictures (-14.2 LUFS, 11.5 dB, 0.62 dB, 94.8 %, spectrogram, curves). Use only the empty frames; draw real values in code.

FLAWS SEEN IN THE ART (fix in code)
- Render: two knobs are both labelled THRESHOLD; the Resonance knob's end label reads "M6".
- Haze Clean finished look: spectrum labels read "4 kHz 8 kHz 18 kHz 18 kHz" (18 kHz twice). Its plate's screen is empty, so draw labels in code.
- Resonance Guard plate: screen scale starts "+4dB" above "+18" (baked into the plate; cover it in code).
- Hum Null finished look: frequency axis reads "20 50 100 120 180 200 250 200 300 300" and the top label "00". Its plate (18) has the same wrong axis numbers baked in; cover them in code.
- Meters, scopes and number readouts in every "finished look" are pictures only. Draw real values in code.
