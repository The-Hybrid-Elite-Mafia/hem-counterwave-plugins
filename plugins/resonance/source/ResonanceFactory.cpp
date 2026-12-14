// HEM Resonance Guard - VST3 factory.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ResonanceController.h"
#include "ResonanceIds.h"
#include "ResonanceProcessor.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#define stringPluginName "HEM Resonance Guard"

using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::res::kProcessorUID), PClassInfo::kManyInstances, kVstAudioEffectClass, stringPluginName,
           Vst::kDistributable, PlugType::kFxRestoration, FULL_VERSION_STR, kVstVersionString, hem::res::ResonanceProcessor::createInstance)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::res::kControllerUID), PClassInfo::kManyInstances, kVstComponentControllerClass,
           stringPluginName "Controller", 0, "", FULL_VERSION_STR, kVstVersionString, hem::res::ResonanceController::createInstance)

END_FACTORY
