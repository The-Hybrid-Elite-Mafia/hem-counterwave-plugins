// HEM GraphicForge - VST3 factory.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "GraphicForgeController.h"
#include "GraphicForgeIds.h"
#include "GraphicForgeProcessor.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#define stringPluginName "HEM GraphicForge"

using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::gforge::kProcessorUID), PClassInfo::kManyInstances, kVstAudioEffectClass, stringPluginName,
           Vst::kDistributable, PlugType::kFxEQ, FULL_VERSION_STR, kVstVersionString, hem::gforge::GraphicForgeProcessor::createInstance)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::gforge::kControllerUID), PClassInfo::kManyInstances, kVstComponentControllerClass,
           stringPluginName "Controller", 0, "", FULL_VERSION_STR, kVstVersionString, hem::gforge::GraphicForgeController::createInstance)

END_FACTORY
