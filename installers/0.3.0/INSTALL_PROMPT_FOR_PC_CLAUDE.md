# Paste this into Claude on your Windows PC

Install my HEM VST3 plugins (version 0.3.0). Do exactly this, in PowerShell, and tell me what happened at each step:

1. Download the zip from my public repo into my Downloads folder:
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-oozzxp/installers/0.3.0/HEM_CounterWave_Plugins_win64.zip`
   Then check its SHA-256 is `2b0ef31ca4b5c90f140f2013135f17df6d9484ea41e42a15429c2dbf4f954d18`.
   If it does not match, stop and tell me.
2. Unzip it to `%USERPROFILE%\Downloads\HEM_Plugins_0.3.0`.
3. Copy these 9 bundle folders (each is a folder ending in `.vst3`, copy the whole folder) into
   `C:\Program Files\Common Files\VST3` (this needs an administrator PowerShell; ask me to approve the UAC prompt):
   - HEM_DepthMatrix.vst3  (NEW)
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
The plugins appear under the vendor "Hybrid Elite Mafia". GraphicForge is in the EQ category, DepthMatrix in the Delay category.

## What is new in 0.3.0
- NEW: HEM DepthMatrix, a layered delay and reverb: 4 tape delays (DUAL ECHO, TRIGGER ECHO for dub throws,
  SLAPBACK with tape speed, ENSEMBLE), 4 reverbs (PLATE, ROOM, HALL, HUGE), a routing matrix that sends each delay
  into any reverb, an 8-strip mixer (fader, HP, LP, EN, SOLO, MUTE), host tempo SYNC, WET / DRY with LOCK MIX,
  10 presets, A/B, undo/redo, SAVE for your own presets and a HELP page (the ? button).
- HEM GraphicForge and the 7 CounterWave plugins only change their version number.
