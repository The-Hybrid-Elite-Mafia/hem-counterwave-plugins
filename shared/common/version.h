// HEM CounterWave Plugins - shared version information.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "pluginterfaces/base/fplatform.h"

#define MAJOR_VERSION_STR "0"
#define MAJOR_VERSION_INT 0
#define SUB_VERSION_STR "5"
#define SUB_VERSION_INT 5
#define RELEASE_NUMBER_STR "5"
#define RELEASE_NUMBER_INT 5
#define BUILD_NUMBER_STR "1"
#define BUILD_NUMBER_INT 1

#define FULL_VERSION_STR MAJOR_VERSION_STR "." SUB_VERSION_STR "." RELEASE_NUMBER_STR "." BUILD_NUMBER_STR
#define VERSION_STR MAJOR_VERSION_STR "." SUB_VERSION_STR "." RELEASE_NUMBER_STR

#define stringOriginalFilename "HEM CounterWave.vst3"
#if SMTG_PLATFORM_64
#define stringFileDescription "HEM CounterWave VST3 (64Bit)"
#else
#define stringFileDescription "HEM CounterWave VST3"
#endif
#define stringCompanyName "Hybrid Elite Mafia"
#define stringCompanyWeb ""
#define stringCompanyEmail ""
#define stringLegalCopyright "Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia"
#define stringLegalTrademarks "VST is a trademark of Steinberg Media Technologies GmbH"
