// HEM Elite Rack - VST3 factory for one rack plugin. Include once, in the plugin's Plugin.cpp, after pluginInfo().
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackController.h"
#include "RackProcessor.h"
#include "rack_version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

namespace hem::rack {
inline Steinberg::FUnknown* createRackProcessor(void*) {
    return static_cast<Steinberg::Vst::IAudioProcessor*>(new RackProcessor(pluginInfo()));
}
inline Steinberg::FUnknown* createRackController(void*) {
    return static_cast<Steinberg::Vst::IEditController*>(new RackController(pluginInfo()));
}
} // namespace hem::rack

// NAME: string literal; PUID/CUID: four hex words each; CAT: VST3 sub-category literal
#ifdef HEM_RACK_NO_FACTORY
#define HEM_RACK_FACTORY(...)
#else
#define HEM_RACK_FACTORY(NAME, P0, P1, P2, P3, C0, C1, C2, C3, CAT)                                                                   \
    BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)                                                      \
    DEF_CLASS2(INLINE_UID(P0, P1, P2, P3), Steinberg::PClassInfo::kManyInstances, kVstAudioEffectClass, NAME,                        \
               Steinberg::Vst::kDistributable, CAT, RACK_FULL_VERSION_STR, kVstVersionString, hem::rack::createRackProcessor)        \
    DEF_CLASS2(INLINE_UID(C0, C1, C2, C3), Steinberg::PClassInfo::kManyInstances, kVstComponentControllerClass, NAME " Controller", 0, \
               "", RACK_FULL_VERSION_STR, kVstVersionString, hem::rack::createRackController)                                       \
    END_FACTORY
#endif
