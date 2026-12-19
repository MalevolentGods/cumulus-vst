#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <set>

using namespace Steinberg;
using namespace Steinberg::Vst;
#define REQUIRE(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

void moduleContract(PlugProvider& provider) {
    FUID id;
    REQUIRE(provider.getComponentUID(id) == kResultOk);
    REQUIRE(id == FUID(0x7044BEB7,0xD99844DD,0x80E7D12F,0x065A7357));
    REQUIRE(provider.getClassInfo().subCategoriesString() == "Fx|Delay");
    auto component = provider.getComponentPtr();
    auto controller = provider.getControllerPtr();
    REQUIRE(component && controller);
    TUID cid{};
    REQUIRE(component->getControllerClassId(cid) == kResultOk);
    REQUIRE(FUID::fromTUID(cid) == FUID(0xAB44F18F,0x7A6F408E,0x8A289DB9,0x8B74C260));
    REQUIRE(FUnknownPtr<IConnectionPoint>(component));
    REQUIRE(FUnknownPtr<IConnectionPoint>(controller));
    REQUIRE(controller->getParameterCount() == 20);
    constexpr double defaults[] = {.2,.4,.5,.2,.5,.45,.35,0,0,0,0,0,0,0,.5,.5,.5,0,0,.5};
    std::set<ParamID> seen;
    for (int i=0; i<20; ++i) {
        ParameterInfo info{};
        REQUIRE(controller->getParameterInfo(i, info)==kResultOk);
        REQUIRE(info.id>=100 && info.id<=119 && seen.insert(info.id).second);
        REQUIRE(std::abs(info.defaultNormalizedValue-defaults[info.id-100])<1e-7);
        REQUIRE(info.stepCount==(info.id<109 || info.id>113 ? 0 : info.id==111 ? 3 : 1));
        REQUIRE(info.flags & ParameterInfo::kCanAutomate);
        REQUIRE(bool(info.flags & ParameterInfo::kIsBypass)==(info.id==112));
    }
    for (auto dir : {kInput,kOutput}) {
        BusInfo bus{};
        REQUIRE(component->getBusCount(kAudio,dir)==1);
        REQUIRE(component->getBusInfo(kAudio,dir,0,bus)==kResultOk);
        REQUIRE(bus.channelCount==2 && bus.busType==kMain);
    }
    FUnknownPtr<IAudioProcessor> audio(component);
    REQUIRE(audio && audio->getTailSamples()==kInfiniteTail);
    REQUIRE(audio->canProcessSampleSize(kSample32)==kResultTrue);
    REQUIRE(audio->canProcessSampleSize(kSample64)!=kResultTrue);
    SpeakerArrangement mono=SpeakerArr::kMono, stereo=SpeakerArr::kStereo;
    REQUIRE(audio->setBusArrangements(&mono,1,&mono,1)!=kResultTrue);
    REQUIRE(audio->setBusArrangements(&stereo,1,&stereo,1)==kResultTrue);
    for (double rate : {44100.,48000.,96000.}) {
        ProcessSetup setup{kRealtime,kSample32,128,rate};
        REQUIRE(audio->setupProcessing(setup)==kResultOk);
        setup.sampleRate=0;
        REQUIRE(audio->setupProcessing(setup)!=kResultOk);
        REQUIRE(audio->getLatencySamples()==std::lround(.004*rate));
    }
}

void stateContract(PlugProvider& provider) {
    auto component=provider.getComponentPtr();
    auto controller=provider.getControllerPtr();
    MemoryStream saved, restored;
    REQUIRE(component->getState(&saved)==kResultOk && saved.getSize()>16);
    saved.seek(0,IBStream::kIBSeekSet,nullptr);
    REQUIRE(component->setState(&saved)==kResultOk);
    REQUIRE(component->getState(&restored)==kResultOk);
    REQUIRE(saved.getSize()==restored.getSize());
    REQUIRE(!std::memcmp(saved.getData(),restored.getData(),saved.getSize()));
}

#include "pluginterfaces/gui/iplugview.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
void editorContract(PlugProvider& provider) {
    auto controller=provider.getControllerPtr();
    auto view=owned(controller->createView(ViewType::kEditor));
    REQUIRE(view);
    ViewRect size;
    REQUIRE(view->getSize(&size)==kResultOk && size.getWidth()>0 && size.getHeight()>0);
    FUnknownPtr<IConnectionPoint> link(controller);
    auto probe=owned(new HostMessage);
    probe->setMessageID("CMLS/1/probe");
    REQUIRE(link->notify(probe)==kResultOk);
}
