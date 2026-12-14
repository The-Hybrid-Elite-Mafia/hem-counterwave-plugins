# HEM CounterWave Plugins

**Hybrid Elite Mafia** restoration plugins (VST3, Windows x64) built on the HEM CounterWave engines.
Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.

100% offline: no telemetry, no internet, no accounts.

## The plugins

| # | Plugin | Kind | Status |
|---|--------|------|--------|
| 1 | **HEM CounterWave Render** | Offline clip restoration: capture, ANALYZE, approve, RENDER | Built and verified (see below) |
| 2 | HEM Sibilance Zero | Real-time | Next |
| 3 | HEM Hum Null | Real-time | Planned |
| 4 | HEM Resonance Guard | Real-time | Planned |
| 5 | HEM Haze Clean | Real-time | Planned |
| 6 | HEM Declip Live | Real-time, low latency | Planned |
| 7 | HEM Analysis Meters | Read-only meters | Planned |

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
| DE-HUM | Hum Null (mains hum families, steady whines) |
| SPECTRAL | The Gentle / Deep cleaning stage (haze, shimmer, sibilance, resonance) |
| CLEAN MODE | GENTLE or DEEP settings for the spectral stage |
| RESTORATION DEPTH | Master strength for every module (0 = nothing changes) |
| BUDGET GUARD | Correction Budget on / off (Musical DNA always guards) |
| OUTPUT GAIN | -12 to +12 dB |
| SPACE RECLAIM | **Not built yet.** The de-reverb engine arrives with CounterWave v1.2.0. The knob is marked NOT BUILT and is not a parameter. |

Meters (left): **MUSICAL DNA** shows PASS (share of the DNA checks the restored clip passes) and MARGIN (how far the
worst check is from its limit). **CORRECTION BUDGET** shows USED (largest share of any budget item spent) and CHANGE
(energy of what was changed, -60 dB to 0 dB re song). All are measured after RENDER; nothing is simulated.

Limits: one clip per instance, up to 10 minutes; the captured clip is not saved with the project (render again after
reopening). ARA2 is not built yet; capture-then-render works in every host.

## Verification (run on every build)

- `hem_plugin_tests`: the plugin core gives **bit-identical** output to the app engine (`continuum::analyze` + `approve`
  + `execute`) on the same clip; pass-through is bit-identical in every state; the audio-thread calls make zero heap
  allocations; capture stops on transport jumps.
- `render_plugin_tests`: drives the real VST3 processor like a DAW. Default load and bypass are bit-identical; the full
  workflow through host parameters reproduces the app engine exactly; each module knob reaches its own engine and only
  that engine; OUTPUT GAIN and MONITOR are exact.
- Steinberg VST3 validator, extensive mode.

## Building

CMake 3.25+, C++23 (MSVC 2022 or GCC 13). The Steinberg VST3 SDK is fetched at configure time.

```
cmake -S . -B build
cmake --build build --config Release
```

`tools/make_render_assets.py` rebuilds the faceplate resources from `art/faceplates` (Steve's art).
`engine_kit/` is a read-only copy of the CounterWave engines (commit 959786ce, v1.1.1).

## Licence notes before anything is sold

- The forward/backward AR gap method relates to patent US 5,673,210 (Etter). It is not the default and these plugins do not enable it.
- The AI Rebuild models were trained on non-commercial MoisesDB data. AI Rebuild is not in these plugins.

VST is a trademark of Steinberg Media Technologies GmbH.
