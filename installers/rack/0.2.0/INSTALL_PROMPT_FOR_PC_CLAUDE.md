# Paste this into Claude on your Windows PC

Install my HEM Elite Rack VST3 plugins (version 0.2.0, batch 1). Do exactly this, in PowerShell, and tell me what
happened at each step:

1. Download the zip from my public repo into my Downloads folder:
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-j3evbg/installers/rack/0.2.0/HEM_Elite_Rack_win.zip`
   Then check its SHA-256 is `6bf71913098b11be7fb294f9e5479ca15aaab8bf448cb1398c17ea9eeeecab10`.
   If it does not match, stop and tell me.
2. Unzip it to `%USERPROFILE%\Downloads\HEM_Elite_Rack_0.2.0`.
3. Copy these 7 bundle folders (each is a folder ending in `.vst3`; copy the whole folder) into
   `C:\Program Files\Common Files\VST3` (this needs an administrator PowerShell; ask me to approve the UAC prompt):
   - HEM_ParamEq.vst3
   - HEM_MasterLimiter.vst3
   - HEM_Sub808Architect.vst3
   - HEM_TransientShaper.vst3
   - HEM_MixBond.vst3
   - HEM_TapeSaturator.vst3
   - HEM_LevelPilot.vst3
   If an older copy of any of them is already there, replace it (close my DAW / Audacity first).
   Each folder holds a 64-bit plug-in (Contents\x86_64-win) and a 32-bit one (Contents\x86-win). Copy the whole
   folder; do not split them.
4. Download the manual next to the zip:
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-j3evbg/rack/HEM_Elite_Rack_Manual.md`
5. List what is now in `C:\Program Files\Common Files\VST3` whose name starts with `HEM_` and show me.
6. Do not change anything else on my PC, do not touch my other plugins, and do not upload anything anywhere.

Then tell me how to rescan plugins:
- Audacity: Effect menu > Plugin Manager > select the new HEM entries (or "Select All") > Enable > OK, then restart Audacity.
- REAPER: Options > Preferences > Plug-ins > VST > "Re-scan".
- FL Studio: Options > Manage plugins > "Find installed plugins".
- Ableton Live: Settings > Plug-Ins > "Use VST3 Plug-In System Folders" on, then "Rescan".
The plugins appear under the vendor "Hybrid Elite Mafia".

## What is in 0.2.0 (HEM Elite Rack, batch 1)
Parametric EQ, Master Limiter, Sub-Bass & 808 Architect, Transient Shaper, MixBond (bus compressor),
Tape Saturator and LevelPilot (automatic vocal rider). New in 0.2.0: photoreal 3D controls rendered in Blender
(knobs, faders, buttons, LEDs, VU meters), a double-resolution crown frame for 4K / 200 % screens, smoky glass with
the circuit board faintly behind it, and every dial/slider starting at 0 unless it needs a set value. If 0.1.0 is
installed, these files simply replace it. Every test and the official VST3 validator passed on both 64-bit and 32-bit
builds (GitHub Actions run 49783530983).
