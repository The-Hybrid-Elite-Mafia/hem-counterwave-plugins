// HEM ConsoleCore - VST3 factory.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ConsoleCoreController.h"
#include "ConsoleCoreIds.h"
#include "ConsoleCoreProcessor.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#define stringPluginName "HEM ConsoleCore"

using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::ccore::kProcessorUID), PClassInfo::kManyInstances, kVstAudioEffectClass, stringPluginName,
           Vst::kDistributable, PlugType::kFxChannelStrip, FULL_VERSION_STR, kVstVersionString, hem::ccore::ConsoleCoreProcessor::createInstance)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::ccore::kControllerUID), PClassInfo::kManyInstances, kVstComponentControllerClass,
           stringPluginName "Controller", 0, "", FULL_VERSION_STR, kVstVersionString, hem::ccore::ConsoleCoreController::createInstance)

END_FACTORY
