// HEM Elite Rack - tests have no window: the controller's editor factory returns nothing.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackController.h"

namespace hem::rack {
Steinberg::IPlugView* makeRackEditor(RackController*) { return nullptr; }
} // namespace hem::rack
