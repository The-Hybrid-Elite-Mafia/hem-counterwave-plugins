// HEM DepthMatrix - VST3 class ids (the parameters, ranges and presets are in DepthMatrixParams.h).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "DepthMatrixParams.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace hem::dmatrix {

static_assert(sizeof(Steinberg::Vst::ParamID) == sizeof(std::uint32_t));

static const Steinberg::FUID kProcessorUID(0x48454D33, 0x444D5458, 0x4C595244, 0x50524F43); // "HEM3" "DMTX" "LYRD" "PROC"
static const Steinberg::FUID kControllerUID(0x48454D33, 0x444D5458, 0x4C595244, 0x43545231);

} // namespace hem::dmatrix
