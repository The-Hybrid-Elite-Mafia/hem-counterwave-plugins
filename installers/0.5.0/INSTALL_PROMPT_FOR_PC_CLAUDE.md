# Paste this into Claude on your Windows PC

Install my HEM VST3 plugins (version 0.5.0). Do exactly this, in PowerShell, and tell me what happened at each step:

1. Download the zip from my public repo into my Downloads folder:
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-oozzxp/installers/0.5.0/HEM_CounterWave_Plugins_win64.zip`
   Then check its SHA-256 is `dd7b3161f3c6a94093bb691a0d501126340a15666d4d037323a6d259bd5766d5`.
   If it does not match, stop and tell me.
2. Unzip it to `%USERPROFILE%\Downloads\HEM_Plugins_0.5.0`.
3. Copy these 11 bundle folders (each is a folder ending in `.vst3`, copy the whole folder) into
   `C:\Program Files\Common Files\VST3` (this needs an administrator PowerShell; ask me to approve the UAC prompt):
   - HEM_ChannelMatrix.vst3  (NEW)
   - HEM_ConsoleCore.vst3
   - HEM_DepthMatrix.vst3
   - HEM_GraphicForge.vst3
   - HEM_CounterWave_Render.vst3
   - HEM_Sibilance_Zero.vst3
   - HEM_Hum_Null.vst3
   - HEM_Resonance_Guard.vst3
   - HEM_Haze_Clean.vst3
   - HEM_Declip_Live.vst3
   - HEM_Analysis_Meters.vst3
   If an older copy of any of them is already there, replace it (close my DAW / Audacity first).
4. Copy `HEM_CounterWave_Render_Tool.exe` to `%USERPROFILE%\Documents\HEM CounterWave` (create the folder).
5. List what is now in `C:\Program Files\Common Files\VST3` whose name starts with `HEM_` and show me.
6. Do not change anything else on my PC, do not touch my other plugins, and do not upload anything anywhere.

Then tell me how to rescan plugins:
- Audacity: Effect menu > Plugin Manager > select the new HEM entries (or "Select All") > Enable > OK, then restart Audacity.
- REAPER: Options > Preferences > Plug-ins > VST > "Re-scan".
- FL Studio: Options > Manage plugins > "Find installed plugins".
- Ableton Live: Settings > Plug-Ins > "Use VST3 Plug-In System Folders" on, then "Rescan".
The plugins appear under the vendor "Hybrid Elite Mafia". GraphicForge is in the EQ category, DepthMatrix in the Delay category, ConsoleCore and ChannelMatrix are channel strips.

## What is new in 0.5.0
- NEW: HEM ChannelMatrix, a modular channel strip: PRE (saturation, HP / LP, slope, resonance, low bump), 4-band EQ,
  DUAL DYNAMICS (two bands, comp / expand / limit), COMPRESSOR (4 characters, side-chain filter, parallel mix), GATE
  (gate / expand, close level, key filters) and an INSERT slot that runs any VST3 effect installed on this PC (click
  the INSERT screen to open its window). Drag the coloured tabs to reorder the six modules. MASTER: width, monitor,
  limiter, polarity, input / output faders, output meter, VU. CHANNEL LINK / COPY between ChannelMatrix copies,
  10 presets, A/B, undo/redo, SAVE and help pages. Audacity has no side-chain input, so leave KEY SOURCE on INT there.
- All the other plugins only change their version number.
