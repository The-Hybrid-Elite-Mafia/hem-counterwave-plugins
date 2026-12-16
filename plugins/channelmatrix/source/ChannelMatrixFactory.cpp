// HEM ChannelMatrix - VST3 factory.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChannelMatrixController.h"
#include "ChannelMatrixIds.h"
#include "ChannelMatrixProcessor.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#define stringPluginName "HEM ChannelMatrix"

using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)

// Not kDistributable: the processor and controller share the INSERT plug-in, so they must live in one process.
DEF_CLASS2(INLINE_UID_FROM_FUID(hem::cmatrix::kProcessorUID), PClassInfo::kManyInstances, kVstAudioEffectClass, stringPluginName, 0,
           PlugType::kFxChannelStrip, FULL_VERSION_STR, kVstVersionString, hem::cmatrix::ChannelMatrixProcessor::createInstance)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::cmatrix::kControllerUID), PClassInfo::kManyInstances, kVstComponentControllerClass,
           stringPluginName "Controller", 0, "", FULL_VERSION_STR, kVstVersionString, hem::cmatrix::ChannelMatrixController::createInstance)

END_FACTORY
