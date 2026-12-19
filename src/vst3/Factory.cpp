#include "Plugin.h"
#include "public.sdk/source/main/pluginfactory.h"
using namespace Steinberg;
using namespace Steinberg::Vst;
BEGIN_FACTORY_DEF("Malevolent Gods","","")
DEF_CLASS2(INLINE_UID_FROM_FUID(cumulus::processorId),PClassInfo::kManyInstances,
    kVstAudioEffectClass,"Cumulus",kDistributable,"Fx|Delay","0.1.0",kVstVersionString,
    cumulus::Processor::create)
DEF_CLASS2(INLINE_UID_FROM_FUID(cumulus::controllerId),PClassInfo::kManyInstances,
    kVstComponentControllerClass,"Cumulus Controller",0,"","0.1.0",kVstVersionString,
    cumulus::Controller::create)
END_FACTORY
