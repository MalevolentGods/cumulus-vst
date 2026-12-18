#include "Rig.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/common/memorystream.h"
#include <array>
#include <algorithm>
#include <cstring>

void projectModule(const VST3::Hosting::PluginFactory& f,const VST3::Hosting::ClassInfo& info) {
    for(int mode=0;mode<4;++mode) {
        Rig live(f,info),offline(f,info),prefetch(f,info);
        auto reconfigure=[](Rig& r,int process,int rate) {
            auto c=r.provider->getComponentPtr();
            VERIFY(r.audio->setProcessing(false)==kResultOk && c->setActive(false)==kResultOk);
            ProcessSetup setup{process,kSample32,128,double(rate)};
            VERIFY(r.audio->setupProcessing(setup)==kResultOk);
            VERIFY(r.audio->getLatencySamples()==std::lround(rate*.004));
            r.data.processMode=process;
            VERIFY(c->setActive(true)==kResultOk && r.audio->setProcessing(true)==kResultOk);
        };
        reconfigure(offline,kOffline,48000);
        reconfigure(prefetch,kPrefetch,48000);
        auto view=owned(live.provider->getControllerPtr()->createView(ViewType::kEditor));
        ProcessContext context{};
        context.sampleRate=48000;
        context.state=ProcessContext::kPlaying;
        live.data.processContext=&context;
        for(auto r:{&live,&offline,&prefetch}) {
            r->point(111,mode/3.); r->point(105,1);
            r->render(70000,.11,128,true);
            r->point(109,1); r->run(0);
        }
        double energy=0;
        for(int n=0;n<800;++n) {
            if(n==80) view=nullptr;
            context.projectTimeSamples=n<400?n*128:(n-400)*128;
            context.state=n%33?ProcessContext::kPlaying:0;
            for(auto r:{&prefetch,&offline,&live}) {
                if(n==5) {r->point(100,.31,30);r->point(101,.5,30);}
                if(n==7) {r->point(110,1,2);r->point(110,0,4);}
                if(n>400 && n<450) r->point(112,n%2,17);
                auto& d=r->data;
                d.numSamples=128;
                d.inputs[0].silenceFlags=r==&live?0:3;
                std::array<float*,2> previous{};
                for(int c=0;c<2;++c) {
                    auto* src=d.inputs[0].channelBuffers32[c];
                    std::fill_n(src,128,r==&live?0.f:.7f);
                    previous[c]=d.outputs[0].channelBuffers32[c];
                    if(r==&offline) d.outputs[0].channelBuffers32[c]=src;
                }
                {
                    cumulus::CallbackGuard guard;
                    VERIFY(r->audio->process(d)==kResultOk && !guard.violations());
                }
                if(r==&offline) for(int c=0;c<2;++c) {
                    std::copy_n(d.outputs[0].channelBuffers32[c],128,previous[c]);
                    d.outputs[0].channelBuffers32[c]=previous[c];
                }
                r->events.clearQueue();
            }
            for(int c=0;c<2;++c) for(int i=0;i<128;++i) {
                auto v=live.sample(i,c);
                VERIFY(std::isfinite(v) && v==offline.sample(i,c) && v==prefetch.sample(i,c));
                energy+=v*v;
            }
        }
        VERIFY(energy>1e-6);
        auto held=live.status("valid");
        for(int rate:{44100,96000,48000}) {
            reconfigure(live,kRealtime,rate);
            live.render(18000,0,64);
            VERIFY(live.status("frozen") && live.status("valid")==held);
        }
    }
}
