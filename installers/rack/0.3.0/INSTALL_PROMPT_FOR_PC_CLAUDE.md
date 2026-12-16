# Paste this into Claude on your Windows PC

Install my HEM Elite Rack VST3 plugins (version 0.3.0, batches 1 and 2, 14 plugins). Do exactly this, in
PowerShell, and tell me what happened at each step:

1. Download both zips from my public repo into my Downloads folder:
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-j3evbg/installers/rack/0.3.0/HEM_Elite_Rack_Batch1_win.zip`
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-j3evbg/installers/rack/0.3.0/HEM_Elite_Rack_Batch2_win.zip`
   Check their SHA-256:
   - Batch1: `4753c337a3749eb859e3634bbd099147c0e17f2f18a423f94b58735c6ecc8c33`
   - Batch2: `b6a55b484f73967f24cb6cfaf6b267cf3d2e6ac22e7d282f7a88b509aef9aa92`
   If either does not match, stop and tell me.
2. Unzip both to `%USERPROFILE%\Downloads\HEM_Elite_Rack_0.3.0`.
3. Copy these 14 bundle folders (each is a folder ending in `.vst3`; copy the whole folder) into
   `C:\Program Files\Common Files\VST3` (this needs an administrator PowerShell; ask me to approve the UAC prompt):
   - Batch 1: HEM_ParamEq.vst3, HEM_MasterLimiter.vst3, HEM_Sub808Architect.vst3, HEM_TransientShaper.vst3,
     HEM_MixBond.vst3, HEM_TapeSaturator.vst3, HEM_LevelPilot.vst3
   - Batch 2: HEM_Compressor.vst3, HEM_VcaCompressor.vst3, HEM_OpticalCompressor.vst3, HEM_TubeCompressor.vst3,
     HEM_AnalogTubeSaturator.vst3, HEM_StereoDelay.vst3, HEM_Reverb.vst3
   If an older copy of any of them is already there, replace it (close my DAW / Audacity first).
   Each folder holds a 64-bit plug-in (Contents\x86_64-win) and a 32-bit one (Contents\x86-win). Copy the whole
   folder; do not split them.
4. Download the manual next to the zips:
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-j3evbg/rack/HEM_Elite_Rack_Manual.md`
5. List what is now in `C:\Program Files\Common Files\VST3` whose name starts with `HEM_` and show me.
6. Do not change anything else on my PC, do not touch my other plugins, and do not upload anything anywhere.

Then tell me how to rescan plugins:
- Audacity: Effect menu > Plugin Manager > select the new HEM entries (or "Select All") > Enable > OK, then restart Audacity.
- REAPER: Options > Preferences > Plug-ins > VST > "Re-scan".
- FL Studio: Options > Manage plugins > "Find installed plugins".
- Ableton Live: Settings > Plug-Ins > "Use VST3 Plug-In System Folders" on, then "Rescan".
The plugins appear under the vendor "Hybrid Elite Mafia".

## What is in 0.3.0 (HEM Elite Rack)
Batch 1: Parametric EQ, Master Limiter, Sub-Bass & 808 Architect, Transient Shaper, MixBond, Tape Saturator,
LevelPilot. Batch 2 (new): Compressor, VCA Compressor, Optical Compressor, Tube Compressor, Analog Tube Saturator,
Stereo Delay, Reverb. Also new: lit buttons show white lettering that fits inside the button. The delay and the reverb
start at MIX = DRY (no effect until you turn MIX up); the compressors start with THRESHOLD at 0 (nothing squeezed
until you turn it down). Every test and the official VST3 validator passed on both 64-bit and 32-bit builds
(GitHub Actions run 49806736412). If 0.2.0 is installed, these files simply replace it.
