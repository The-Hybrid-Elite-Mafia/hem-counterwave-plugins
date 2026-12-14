// HEM Hum Null - VST3 factory.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HumController.h"
#include "HumIds.h"
#include "HumProcessor.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#define stringPluginName "HEM Hum Null"

using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::hum::kProcessorUID), PClassInfo::kManyInstances, kVstAudioEffectClass, stringPluginName,
           Vst::kDistributable, PlugType::kFxRestoration, FULL_VERSION_STR, kVstVersionString, hem::hum::HumProcessor::createInstance)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::hum::kControllerUID), PClassInfo::kManyInstances, kVstComponentControllerClass,
           stringPluginName "Controller", 0, "", FULL_VERSION_STR, kVstVersionString, hem::hum::HumController::createInstance)

END_FACTORY
