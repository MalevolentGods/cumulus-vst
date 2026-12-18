#pragma once
#ifdef CUMULUS_NATIVE_TRACE
#include "host/NativeTrace.h"
#endif
#ifdef CUMULUS_EVENT_PROFILE
#include "host/EventProfile.h"
#endif
#include <mutex>
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "engine/Engine.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

namespace cumulus {
using namespace Steinberg;
using namespace Steinberg::Vst;
inline const FUID processorId(0x7044BEB7,0xD99844DD,0x80E7D12F,0x065A7357);
inline const FUID controllerId(0xAB44F18F,0x7A6F408E,0x8A289DB9,0x8B74C260);

class Processor final : public AudioEffect {
    // Serialize non-audio state snapshots. DSP never enters this mutex.
    std::mutex stateReaders;
    // Keep queued audio, its controls and the command flag together.
    Engine engine;
    float pendingInput{},pendingOutput{};
    uint32 delay=192;
    Session session;
    Exchange exchange;
    Displays displays;
    Session incoming;
    std::atomic<bool> running{},loading{},recovery{};
    std::atomic<int64> requested{};
    std::atomic<uint64_t> dismissed{UINT64_MAX};
    int64 applied=0;
    void applyState();
    void publishDisplay(float in,float out);
    void events(ProcessData&);
    void applyPoint(IParamValueQueue&,int);
    bool singleFrame(IParameterChanges&,int);
    std::atomic<uint64_t> started{},dropped{},invalid{},flags{};
#ifdef CUMULUS_NATIVE_TRACE
    NativeTrace trace;
#endif
#ifdef CUMULUS_EVENT_PROFILE
    EventProfile profile;
#endif
public:
    tresult PLUGIN_API getState(IBStream*) override;
    tresult PLUGIN_API setState(IBStream*) override;
    tresult PLUGIN_API notify(IMessage*) override;
    Processor(){ setControllerClass(controllerId); }
    static FUnknown* create(void*) { return static_cast<IAudioProcessor*>(new Processor); }
    tresult PLUGIN_API initialize(FUnknown*) override;
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement*,int32,SpeakerArrangement*,int32) override;
    tresult PLUGIN_API setupProcessing(ProcessSetup&) override;
    tresult PLUGIN_API setProcessing(TBool) override;
    uint32 PLUGIN_API getLatencySamples() override { return delay; }
    uint32 PLUGIN_API getTailSamples() override { return kInfiniteTail; }
    tresult PLUGIN_API process(ProcessData&) override;
};

class Controller final : public EditController {
    int64 sequence{}, echoed{}, waiting{};
    Display last;
    bool marking{};
    const char* failure="Command unavailable";
    void synchronize(const Display&);
public:
    tresult PLUGIN_API setComponentState(IBStream*) override;
    tresult PLUGIN_API notify(IMessage*) override;
    IPlugView* PLUGIN_API createView(FIDString) override;
    bool probe();
    bool pending() const {return waiting!=0;}
    const char* error() const {return failure;}
    const Display& display() const {return last;}
    bool emptyHold() const {return last.frozen && !last.valid;}
    const Display& poll();
    bool request(const char* operation,int quality=-1);
    static FUnknown* create(void*) { return static_cast<IEditController*>(new Controller); }
    tresult PLUGIN_API initialize(FUnknown*) override;
};
}
