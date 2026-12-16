// HEM ChannelMatrix - VST3 class ids and the messages between processor and controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ChannelMatrixParams.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <cstdint>
#include <memory>

namespace hem::cmatrix {

static_assert(sizeof(Steinberg::Vst::ParamID) == sizeof(std::uint32_t));

static const Steinberg::FUID kProcessorUID(0x48454D35, 0x434D5458, 0x53545250, 0x50524F43); // "HEM5" "CMTX" "STRP" "PROC"
static const Steinberg::FUID kControllerUID(0x48454D35, 0x434D5458, 0x53545250, 0x43545231);

// messages (processor and controller live in the same process: the class is not distributable)
inline constexpr const char* kMsgLoad = "hem.cm.load";       // controller -> processor: "path", "uid", "name"
inline constexpr const char* kMsgUnload = "hem.cm.unload";   // controller -> processor
inline constexpr const char* kMsgHello = "hem.cm.hello";     // controller -> processor: send me the insert
inline constexpr const char* kMsgInsert = "hem.cm.insert";   // processor -> controller: "id" (0 = none), "name", "latency", "error"
inline constexpr const char* kMsgDirty = "hem.cm.dirty";     // processor -> controller: the insert's own controls moved

class HostedInsert;
// The loaded inserts by number, so the controller can reach the one its processor runs (UI thread only).
std::int64_t registerInsert(std::shared_ptr<HostedInsert> insert);
void unregisterInsert(std::int64_t id);
std::shared_ptr<HostedInsert> findInsert(std::int64_t id);

} // namespace hem::cmatrix
