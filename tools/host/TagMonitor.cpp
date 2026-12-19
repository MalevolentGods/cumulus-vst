// Private C6 track insert. Decode a stereo frame number before silencing
// the monitor. No clock reads, allocation or file access in process().
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "pluginterfaces/base/ibstream.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstdio>
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace {
const FUID processor(0xF521F760,0x85C44B77,0x910417EC,0x75DC5BA2);
const FUID controller(0x33B3820B,0x07474810,0xAF914D38,0x239E1347);
class Monitor final : public AudioEffect {
    // Only the opt-in save control uses these. Never touch them in process().
    const bool control=std::getenv("CUMULUS_C6_COPY")!=nullptr;
    struct Write { int32 size; long long ns; };
    Write writes[256]{};
    unsigned next{};
    char payload[261864]{};
    unsigned run{},best{},bestStart{};
    unsigned first{},last{},frames{},errors{},wrongBlock{},silence{},gaps{};
public:
    Monitor(){setControllerClass(controller);}
    ~Monitor() override {
        for(unsigned i=0;i<next;++i)
            std::fprintf(stderr,"C6_COPY %u %d %lld\n",i,writes[i].size,writes[i].ns);
        if(frames) std::fprintf(stderr,"C6_TAG %u %u %u %u %u %u %u %u\n",first,last,frames,errors,wrongBlock,gaps,bestStart,best);
    }
    static FUnknown* create(void*) {return static_cast<IAudioProcessor*>(new Monitor);}
    tresult PLUGIN_API initialize(FUnknown* host) override {
        auto rc=AudioEffect::initialize(host);
        if(rc!=kResultOk) return rc;
        addAudioInput(STR16("Tag"),SpeakerArr::kStereo);
        addAudioOutput(STR16("Silent"),SpeakerArr::kStereo);
        return kResultOk;
    }
    tresult PLUGIN_API getState(IBStream* stream) override {
        if(!control) return AudioEffect::getState(stream);
        if(!stream || next>=256) return kResultFalse;
        // Component state v4: default, one held and two held sounds
        // (tools/host/journey.py COPY_SIZES).
        constexpr int32 sizes[]={146,131031,261864};
        const int32 size=sizes[next%3];
        std::memcpy(payload,&next,sizeof next);
        int32 written{};
        using namespace std::chrono;
        const auto start=steady_clock::now();
        const auto rc=stream->write(payload,size,&written);
        const auto ns=duration_cast<nanoseconds>(steady_clock::now()-start).count();
        if(rc!=kResultOk || written!=size) return kResultFalse;
        writes[next++]={size,ns};
        return kResultOk;
    }
    tresult PLUGIN_API process(ProcessData& d) override {
        if(!d.numSamples) return kResultOk;
        if(!d.numInputs || !d.numOutputs || d.symbolicSampleSize!=kSample32 ||
           d.inputs[0].numChannels!=2 || d.outputs[0].numChannels!=2) return kResultFalse;
        for(int i=0;i<d.numSamples;++i) {
            float l=d.inputs[0].channelBuffers32[0][i]*32768;
            float r=d.inputs[0].channelBuffers32[1][i]*32768;
            d.outputs[0].channelBuffers32[0][i]=d.outputs[0].channelBuffers32[1][i]=0;
            if(l==0 && r==0) {if(frames) ++silence; continue;}
            if(!(l>=1 && l<=16384 && r>=1 && r<=16384 && l==std::round(l) && r==std::round(r))) {
                run=0;
                ++errors;
                continue;
            }
            unsigned tag=(unsigned(l)-1)+16384*(unsigned(r)-1);
            if(!frames) first=tag;
            else if(tag!=last+1) ++errors;
            if(silence || tag!=last+1) run=0;
            if(++run>best) {best=run; bestStart=tag+1-run;}
            gaps+=silence;
            silence=0;
            last=tag;
            ++frames;
            if(d.numSamples!=64 || processSetup.sampleRate!=96000) ++wrongBlock;
        }
        d.outputs[0].silenceFlags=3;
        return kResultOk;
    }
};
FUnknown* edit(void*) {return static_cast<IEditController*>(new EditController);}
}
BEGIN_FACTORY_DEF("C6 diagnostics","","")
DEF_CLASS2(INLINE_UID_FROM_FUID(processor),PClassInfo::kManyInstances,kVstAudioEffectClass,
    "C6Tag",kDistributable,"Fx","0.1",kVstVersionString,Monitor::create)
DEF_CLASS2(INLINE_UID_FROM_FUID(controller),PClassInfo::kManyInstances,kVstComponentControllerClass,
    "C6Tag Controller",0,"","0.1",kVstVersionString,edit)
END_FACTORY
