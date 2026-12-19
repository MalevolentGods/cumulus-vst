// Tempo sync and scatter through the built bundle (BEADS_UPDATE.md).
#include "Rig.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "public.sdk/source/common/memorystream.h"
#include <cstring>

namespace {
struct Clocked : Rig {
    ProcessContext context{};
    using Rig::Rig;
    void transport(double tempo,double beats,bool playing) {
        context={};
        context.sampleRate=rate;
        context.tempo=tempo;
        context.projectTimeMusic=beats;
        context.state=ProcessContext::kTempoValid|ProcessContext::kProjectTimeMusicValid|
                      (playing?ProcessContext::kPlaying:0);
        data.processContext=&context;
    }
    // Plays `blocks` callbacks of 128 frames, advancing the host position.
    void play(int blocks,double tempo,double& beats,bool playing=true,float level=.2f) {
        for(int b=0;b<blocks;++b) {
            transport(tempo,beats,playing);
            run(128,level,0,true);
            if(playing) beats+=128*tempo/60./rate;
        }
    }
};
}

void motionModule(const VST3::Hosting::PluginFactory& factory,const VST3::Hosting::ClassInfo& info) {
    // Hosts that honor process-context requirements supply only what the
    // plug-in asks for. Sync needs tempo, musical position and transport.
    {
        Rig r(factory,info);
        FUnknownPtr<IProcessContextRequirements> needs(r.provider->getComponentPtr());
        VERIFY(needs);
        auto flags=needs->getProcessContextRequirements();
        using F=IProcessContextRequirements::Flags;
        VERIFY((flags&F::kNeedTempo) && (flags&F::kNeedProjectTimeMusic) && (flags&F::kNeedTransportState));
    }
    // Granular, frozen, Density at the far left (1/32 with Sync). At 120 BPM
    // and 48 kHz a 1/32 step is 3000 frames, so 96000 frames hold 32 steps.
    for(int rate:{44100,48000,96000}) {
        Clocked r(factory,info,rate);
        double beats=0;
        r.play(int(rate*1.2/128),120,beats);
        r.point(109,1); r.point(103,.02); r.point(113,1);
        r.play(1,120,beats);
        auto before=r.status("starts");
        // Start on a bar line so the count is exact.
        double next=std::ceil(beats);
        r.play(int((next-beats)*rate/2/128),120,beats);
        while(beats<next) r.play(1,120,beats);
        before=r.status("starts");
        auto from=beats;
        while(beats-from<8-1e-9) r.play(1,120,beats);
        auto steps=r.status("starts")-before;
        VERIFY(steps>=63 && steps<=65);
        // Without Sync the same Density starts grains far more often.
        r.point(113,0);
        r.play(1,120,beats);
        before=r.status("starts");
        from=beats;
        while(beats-from<8-1e-9) r.play(1,120,beats);
        VERIFY(r.status("starts")-before>4*steps);
        // Sync at the center: only Trigger starts grains.
        r.point(113,1); r.point(103,.5);
        r.play(1,120,beats);
        before=r.status("starts");
        r.play(400,120,beats);
        VERIFY(r.status("starts")==before);
        // Stopped transport: the grid keeps running at the tempo. 1/4 at
        // 90 BPM is two thirds of a second, so four seconds hold six steps.
        r.point(103,.47*(1-2.5/8));
        r.play(1,90,beats,false);
        before=r.status("starts");
        r.play(int(4.*rate/128),90,beats,false);
        auto stopped=r.status("starts")-before;
        VERIFY(stopped>=5 && stopped<=7);
    }

    // Sync and scatter survive a state round trip.
    {
        Clocked r(factory,info,48000);
        r.point(113,1); r.point(114,.9); r.point(115,.2); r.point(116,.75);
        r.run(64,.1f);
        FUnknownPtr<IComponent> component(r.provider->getComponentPtr());
        auto saved=owned(new MemoryStream);
        VERIFY(component->getState(saved)==kResultOk);
        int64 size=0;
        saved->seek(0,IBStream::kIBSeekEnd,&size);
        VERIFY(size==16+2+3+72+4+1+24+16+8);
        Clocked other(factory,info,48000);
        FUnknownPtr<IComponent> second(other.provider->getComponentPtr());
        saved->seek(0,IBStream::kIBSeekSet,nullptr);
        VERIFY(second->setState(saved)==kResultOk);
        other.run(64,.1f);
        auto again=owned(new MemoryStream);
        VERIFY(second->getState(again)==kResultOk);
        VERIFY(again->getSize()==saved->getSize() &&
               !std::memcmp(again->getData(),saved->getData(),size_t(size)));
        // Controller mirrors the loaded values.
        auto controller=other.provider->getControllerPtr();
        saved->seek(0,IBStream::kIBSeekSet,nullptr);
        VERIFY(controller->setComponentState(saved)==kResultOk);
        VERIFY(controller->getParamNormalized(113)==1);
        VERIFY(std::abs(controller->getParamNormalized(114)-.9)<1e-12);
        VERIFY(std::abs(controller->getParamNormalized(115)-.2)<1e-12);
        VERIFY(std::abs(controller->getParamNormalized(116)-.75)<1e-12);
    }
}
