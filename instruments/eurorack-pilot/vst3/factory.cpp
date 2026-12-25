#include "identity.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/main/pluginfactory.h"

namespace eurorack_pilot {
Steinberg::FUnknown* CreateProcessor(void*);
Steinberg::FUnknown* CreateController(void*);
}

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace eurorack_pilot;

BEGIN_FACTORY_DEF(PILOT_VENDOR, "", "")

DEF_CLASS2(INLINE_UID_FROM_FUID(profile::processor), PClassInfo::kManyInstances,
           kVstAudioEffectClass, PILOT_PRODUCT_NAME, Vst::kDistributable,
           Vst::PlugType::kInstrumentSynth, PILOT_VERSION, kVstVersionString, CreateProcessor)

DEF_CLASS2(INLINE_UID_FROM_FUID(profile::controller), PClassInfo::kManyInstances,
           kVstComponentControllerClass, PILOT_PRODUCT_NAME " Controller", 0,
           "", PILOT_VERSION, kVstVersionString, CreateController)

END_FACTORY
