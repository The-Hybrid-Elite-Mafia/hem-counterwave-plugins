# Paste this into Claude on your Windows PC

Install my HEM VST3 plugins (version 0.5.2). Do exactly this, in PowerShell, and tell me what happened at each step:

1. Download the zip from my public repo into my Downloads folder:
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-oozzxp/installers/0.5.2/HEM_CounterWave_Plugins_win64.zip`
   Then check its SHA-256 is `b29feaf672b779f43398aa0e3677f88f3c9c3abe4640a3970f3a84535619d4d5`.
   If it does not match, stop and tell me.
2. Unzip it to `%USERPROFILE%\Downloads\HEM_Plugins_0.5.2`.
3. Copy these 11 bundle folders (each is a folder ending in `.vst3`, copy the whole folder) into
   `C:\Program Files\Common Files\VST3` (this needs an administrator PowerShell; ask me to approve the UAC prompt):
   - HEM_ChannelMatrix.vst3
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
   Each bundle folder holds a 64-bit plug-in (Contents\x86_64-win) and a 32-bit one (Contents\x86-win). Copy the whole
   folder: 64-bit DAWs load the first, 32-bit DAWs the second, by themselves. Do not split them.
4. Copy `HEM_CounterWave_Render_Tool.exe` to `%USERPROFILE%\Documents\HEM CounterWave` (create the folder).
5. List what is now in `C:\Program Files\Common Files\VST3` whose name starts with `HEM_` and show me.
6. Do not change anything else on my PC, do not touch my other plugins, and do not upload anything anywhere.

Then tell me how to rescan plugins:
- Audacity: Effect menu > Plugin Manager > select the new HEM entries (or "Select All") > Enable > OK, then restart Audacity.
- REAPER: Options > Preferences > Plug-ins > VST > "Re-scan".
- FL Studio: Options > Manage plugins > "Find installed plugins".
- Ableton Live: Settings > Plug-Ins > "Use VST3 Plug-In System Folders" on, then "Rescan".
The plugins appear under the vendor "Hybrid Elite Mafia". GraphicForge is in the EQ category, DepthMatrix in the Delay category, ConsoleCore and ChannelMatrix are channel strips.

## What is new in 0.5.2
- Every dial and slider now loads at 0 ("do nothing") unless it needs a working number (frequencies, times, Q,
  ratios of 1:1). A fresh plugin changes nothing until you turn something.
- ChannelMatrix and ConsoleCore: the first preset is now "Neutral"; the old starting sound is kept as the last preset,
  "Studio Clean". DepthMatrix WET now starts at 0 % (its presets set their own amount).
- Hum Null uses less CPU (a 32-bit slowdown found on the test machines is fixed).
- Still 64-bit and 32-bit in every bundle; all tests and the official VST3 validator passed on both.
