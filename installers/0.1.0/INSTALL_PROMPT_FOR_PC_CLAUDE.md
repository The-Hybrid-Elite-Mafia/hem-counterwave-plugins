# Paste this into Claude on your Windows PC

Install my HEM CounterWave VST3 plugins (version 0.1.0). Do exactly this, in PowerShell, and tell me what happened at each step:

1. Download the zip from my public repo into my Downloads folder:
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/main/installers/0.1.0/HEM_CounterWave_Plugins_win64.zip`
   Then check its SHA-256 matches the one in
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/main/installers/0.1.0/SHA256SUMS.txt`.
   If it does not match, stop and tell me.
2. Unzip it to `%USERPROFILE%\Downloads\HEM_CounterWave_Plugins_0.1.0`.
3. Copy these 7 bundle folders (each is a folder ending in `.vst3`, copy the whole folder) into
   `C:\Program Files\Common Files\VST3` (this needs an administrator PowerShell; ask me to approve the UAC prompt):
   - HEM_CounterWave_Render.vst3
   - HEM_Sibilance_Zero.vst3
   - HEM_Hum_Null.vst3
   - HEM_Resonance_Guard.vst3
   - HEM_Haze_Clean.vst3
   - HEM_Declip_Live.vst3
   - HEM_Analysis_Meters.vst3
   If an older copy of any of them is already there, replace it (close my DAW first).
4. Copy `HEM_CounterWave_Render_Tool.exe` to `%USERPROFILE%\Documents\HEM CounterWave` (create the folder).
5. List what is now in `C:\Program Files\Common Files\VST3` whose name starts with `HEM_` and show me.
6. Do not change anything else on my PC, do not touch my other plugins, and do not upload anything anywhere.

Then tell me to rescan plugins in my DAW:
- REAPER: Options > Preferences > Plug-ins > VST > "Re-scan" (or "Clear cache/re-scan").
- FL Studio: Options > Manage plugins > "Find more plugins" (or "Find installed plugins").
- Ableton Live: Settings > Plug-Ins > turn on "Use VST3 Plug-In System Folders", then "Rescan".
- Studio One: Options > Locations > VST Plug-Ins > "Reset blocklist" then restart.
- Cubase / Nuendo: Studio > VST Plug-in Manager > "Update Plug-in Information".
The plugins appear under the vendor "Hybrid Elite Mafia" (Restoration and Analyzer categories).

Analysis Meters needs a side-chain to give the DNA and budget verdicts: route the untouched original (the track before
cleaning) to its "Original (side-chain)" input. Without it, it still shows the map, loudness, peak and crest.
