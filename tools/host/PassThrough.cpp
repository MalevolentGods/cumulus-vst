// Private timing control. Match the host's class-name and delay checks,
// use distinct IDs, and never stage this bundle in a scan directory.
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include <cmath>
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace {
const FUID processor(0xFE01BA42,0x202C4DBD,0xB6BBF012,0xF17452A1);
const FUID controller(0xBE340E5A,0x8FC7408B,0x857D3636,0x1ABB4B32);
class Pass final : public AudioEffect {
    float ring[2][384]{};
    uint32 pos{},delay=192;
public:
    Pass(){setControllerClass(controller);}
    static FUnknown* create(void*) {return static_cast<IAudioProcessor*>(new Pass);}
    tresult PLUGIN_API initialize(FUnknown* host) override {
        auto rc=AudioEffect::initialize(host);
        if(rc!=kResultOk) return rc;
        addAudioInput(STR16("Stereo In"),SpeakerArr::kStereo);
        addAudioOutput(STR16("Stereo Out"),SpeakerArr::kStereo);
        return kResultOk;
    }
    tresult PLUGIN_API setupProcessing(ProcessSetup& s) override {
        auto n=std::lround(s.sampleRate*.004);
        if(n<1 || n>384 || s.symbolicSampleSize!=kSample32) return kResultFalse;
        delay=n; pos=0;
        for(auto& channel:ring) for(auto& v:channel) v=0;
        return AudioEffect::setupProcessing(s);
    }
    tresult PLUGIN_API setProcessing(TBool) override {return kResultOk;}
    uint32 PLUGIN_API getLatencySamples() override {return delay;}
    tresult PLUGIN_API process(ProcessData& d) override {
        for(int i=0;i<d.numSamples;++i) {
            for(int c=0;c<2;++c) {
                auto v=d.inputs[0].channelBuffers32[c][i];
                d.outputs[0].channelBuffers32[c][i]=ring[c][pos];
                ring[c][pos]=v;
            }
            if(++pos==delay) pos=0;
        }
        return kResultOk;
    }
};
FUnknown* edit(void*) {return static_cast<IEditController*>(new EditController);}
}
BEGIN_FACTORY_DEF("Timing control","","")
DEF_CLASS2(INLINE_UID_FROM_FUID(processor),PClassInfo::kManyInstances,kVstAudioEffectClass,
    "Cumulus",kDistributable,"Fx","0.1",kVstVersionString,Pass::create)
DEF_CLASS2(INLINE_UID_FROM_FUID(controller),PClassInfo::kManyInstances,kVstComponentControllerClass,
    "Control",0,"","0.1",kVstVersionString,edit)
END_FACTORY
