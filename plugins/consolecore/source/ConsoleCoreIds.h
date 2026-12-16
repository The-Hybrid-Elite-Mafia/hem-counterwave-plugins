// HEM ConsoleCore - VST3 class ids (the parameters, ranges and presets are in ConsoleCoreParams.h).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ConsoleCoreParams.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace hem::ccore {

static_assert(sizeof(Steinberg::Vst::ParamID) == sizeof(std::uint32_t));

static const Steinberg::FUID kProcessorUID(0x48454D34, 0x43434F52, 0x45535452, 0x50524F43); // "HEM4" "CCOR" "ESTR" "PROC"
static const Steinberg::FUID kControllerUID(0x48454D34, 0x43434F52, 0x45535452, 0x43545231);

} // namespace hem::ccore
