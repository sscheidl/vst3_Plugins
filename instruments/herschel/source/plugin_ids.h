#pragma once

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace taureon::herschel {

// Generated once. Never change them: hosts find the plug-in in saved projects
// by these IDs.
static const Steinberg::FUID kProcessorUID(0x9CA37524, 0x865C4737, 0xB037ADC2, 0x84622415);
static const Steinberg::FUID kControllerUID(0xBFE071FE, 0x28A84EA9, 0xBDD8AB8D, 0x50C99087);

Steinberg::FUnknown* CreateProcessorInstance(void*);
Steinberg::FUnknown* CreateControllerInstance(void*);

} // namespace taureon::herschel
