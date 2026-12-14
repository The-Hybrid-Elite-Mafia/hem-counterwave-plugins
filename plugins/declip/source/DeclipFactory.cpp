// HEM Declip Live - VST3 factory.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DeclipController.h"
#include "DeclipIds.h"
#include "DeclipProcessor.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#define stringPluginName "HEM Declip Live"

using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::declip::kProcessorUID), PClassInfo::kManyInstances, kVstAudioEffectClass, stringPluginName,
           Vst::kDistributable, PlugType::kFxRestoration, FULL_VERSION_STR, kVstVersionString, hem::declip::DeclipProcessor::createInstance)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::declip::kControllerUID), PClassInfo::kManyInstances, kVstComponentControllerClass,
           stringPluginName "Controller", 0, "", FULL_VERSION_STR, kVstVersionString, hem::declip::DeclipController::createInstance)

END_FACTORY
