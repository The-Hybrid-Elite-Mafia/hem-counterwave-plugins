// HEM DepthMatrix - VST3 factory.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DepthMatrixController.h"
#include "DepthMatrixIds.h"
#include "DepthMatrixProcessor.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#define stringPluginName "HEM DepthMatrix"

using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::dmatrix::kProcessorUID), PClassInfo::kManyInstances, kVstAudioEffectClass, stringPluginName,
           Vst::kDistributable, PlugType::kFxDelay, FULL_VERSION_STR, kVstVersionString, hem::dmatrix::DepthMatrixProcessor::createInstance)

DEF_CLASS2(INLINE_UID_FROM_FUID(hem::dmatrix::kControllerUID), PClassInfo::kManyInstances, kVstComponentControllerClass,
           stringPluginName "Controller", 0, "", FULL_VERSION_STR, kVstVersionString, hem::dmatrix::DepthMatrixController::createInstance)

END_FACTORY
