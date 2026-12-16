# Paste this into Claude on your Windows PC

Install my HEM Elite Rack VST3 plugins (version 0.4.0, batches 1, 2 and 3, 21 plugins). Do exactly this, in
PowerShell, and tell me what happened at each step:

1. Download all three zips from my public repo into my Downloads folder:
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-j3evbg/installers/rack/0.4.0/HEM_Elite_Rack_Batch1_win.zip`
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-j3evbg/installers/rack/0.4.0/HEM_Elite_Rack_Batch2_win.zip`
   `https://github.com/The-Hybrid-Elite-Mafia/hem-counterwave-plugins/raw/claude/project-thread-j3evbg/installers/rack/0.4.0/HEM_Elite_Rack_Batch3_win.zip`
   Check their SHA-256:
   - Batch1: `edcc71e947f9893ab37707cdfd115764c78b5aef57feb52a7bad4a2ee41c4207`
   - Batch2: `363b9df08bd85c51ae930daf6e4214401a7cc4d9f2e182f85864a8b3a2136b1a`
   - Batch3: `1eea8b4f715a6bc71955cabe33c17d82ebb2795612be203793d9b011e656855b`
   If any does not match, stop and tell me.
2. Unzip all three to `%USERPROFILE%\Downloads\HEM_Elite_Rack_0.4.0`.
3. Copy these 21 bundle folders (each is a folder ending in `.vst3`; copy the whole folder) into
   `C:\Program Files\Common Files\VST3` (this needs an administrator PowerShell; ask me to approve the UAC prompt):
   - Batch 1: HEM_ParamEq.vst3, HEM_MasterLimiter.vst3, HEM_Sub808Architect.vst3, HEM_TransientShaper.vst3,
     HEM_MixBond.vst3, HEM_TapeSaturator.vst3, HEM_LevelPilot.vst3
   - Batch 2: HEM_Compressor.vst3, HEM_VcaCompressor.vst3, HEM_OpticalCompressor.vst3, HEM_TubeCompressor.vst3,
     HEM_AnalogTubeSaturator.vst3, HEM_StereoDelay.vst3, HEM_Reverb.vst3
   - Batch 3: HEM_Eq6Band.vst3, HEM_DynEq6.vst3, HEM_DynEq8.vst3, HEM_TubePreamp.vst3, HEM_VocalDoubler.vst3,
     HEM_ThroatShift.vst3, HEM_LeadSuite.vst3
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

## What is in 0.4.0 (HEM Elite Rack)
Batch 1: Parametric EQ, Master Limiter, Sub-Bass & 808 Architect, Transient Shaper, MixBond, Tape Saturator,
LevelPilot. Batch 2: Compressor, VCA Compressor, Optical Compressor, Tube Compressor, Analog Tube Saturator,
Stereo Delay, Reverb. Batch 3 (new): EQ 6-Band, Dynamic EQ 6-Band, Dynamic EQ 8, Tube Preamp, Vocal Doubler,
ThroatShift (pitch + formant), Lead Suite (whole vocal chain). Every plugin starts neutral (no change until you turn
something). Every test and the official VST3 validator passed on both 64-bit and 32-bit builds (GitHub run
49920153587). Manual chapters 15-21 cover the new ones.
