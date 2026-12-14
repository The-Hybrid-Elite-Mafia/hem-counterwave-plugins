# HEM CounterWave Engine Kit (for the HEM plugin project)

Copied from The-Hybrid-Elite-Mafia/hem-counterwave, commit 959786ce47580b7754ade305e522a476a7091723 (v1.1.1 tuning branch, 2026-12-14).
Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved (see LICENSE).
This is a read-only copy. The CounterWave app keeps developing in its own repo; do not send changes back.

## What is in here
- core/ : WAV I/O (audio/), engine contract (engine/Engine.h), FFT/STFT/StreamingStft/AR maths (numerics/),
  analysis, Musical DNA (preservation/), Correction Budget (budget/), residual ledger, Continuum, ground-truth lab (lab/), benchmark, validation.
- engines/ : declick (Impulse Zero), decrackle, dethump, declip (A-SPADE), denoise, defizz, air, hum (Hum Null),
  warble, stereo, clean (Gentle/Deep auto-chain: haze, sibilance, resonance), stems, neural (AI Rebuild, ONNX, optional).
- tests/ + reference_python/ + validation/ : the test suite and the ground-truth lab, used to prove a plugin port matches or beats the app engine.
- docs/ : ARCHITECTURE, STATUS, SBOM, THIRD_PARTY_NOTICES, USER_MANUAL.

Not included yet: 14 Space Reclaim (dereverb) and the resonance harmonic gate. Both are still in progress in the app and land in v1.2.0.

## Key facts
- C++23 (std::expected), CMake, builds on GCC 13 and MSVC 2022. No JUCE.
- Every engine works on the whole song (realtimeCapable = false). A live VST3 needs a streaming port built on core/numerics/StreamingStft.
- Engines are neutral by default (strength 0 means bit-identical output).
- The fwd/bwd AR gap method relates to patent US 5,673,210 (Etter). Keep it non-default and check it before selling.
- AI Rebuild models are trained on non-commercial MoisesDB data. Check this before selling anything that uses them.
