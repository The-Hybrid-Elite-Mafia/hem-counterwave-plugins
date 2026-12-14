// HEM Haze Clean - VST3 factory.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HazeController.h"
#include "HazeIds.h"
#include "HazeProcessor.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#define stringPluginName "HEM Haze Clean"

using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::haze::kProcessorUID), PClassInfo::kManyInstances, kVstAudioEffectClass, stringPluginName,
           Vst::kDistributable, PlugType::kFxRestoration, FULL_VERSION_STR, kVstVersionString, hem::haze::HazeProcessor::createInstance)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::haze::kControllerUID), PClassInfo::kManyInstances, kVstComponentControllerClass,
           stringPluginName "Controller", 0, "", FULL_VERSION_STR, kVstVersionString, hem::haze::HazeController::createInstance)

END_FACTORY
