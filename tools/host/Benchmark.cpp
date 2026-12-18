// Time only the public process calls. Never link callback_guard into this host.
#include "Rig.h"
#include <array>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <numeric>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <pthread.h>
#endif
#include "Pacer.h"
static uint64_t stamp() {
#ifdef __APPLE__
    return mach_absolute_time();
#else
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}
struct Sample { uint64_t start,end; int frames; bool freeze,change; };

#if defined(__APPLE__) && !defined(CUMULUS_CLOCK_ANCHORS)
int stressMac(std::vector<std::unique_ptr<Rig>>&,const char*,int);
#endif
#if defined(__APPLE__) && !defined(CUMULUS_CLOCK_ANCHORS)
#include "MatrixMac.h"
#endif
int main(int argc,char** argv) try {
#if defined(__APPLE__) && !defined(CUMULUS_CLOCK_ANCHORS)
    if(argc==11 && std::string(argv[2])=="matrix") return matrixMac(argv);
#endif
    VERIFY(argc==6);
    int rate=std::stoi(argv[2]),split=std::stoi(argv[3]),instances=std::stoi(argv[4]);
    VERIFY((rate==44100 || rate==48000 || rate==96000) &&
           split>=0 && split<64 && (instances==1 || instances==2));
    HostApplication host;
    PluginContextFactory::instance().setPluginContext(&host);
    std::string error;
    auto module=VST3::Hosting::Module::create(argv[1],error);
    VERIFY(module);
    auto factory=module->getFactory();
    std::vector<std::unique_ptr<Rig>> tracks;
    for(auto info:factory.classInfos()) if(info.category()==kVstAudioEffectClass) {
        VERIFY(info.name()=="Cumulus");
        for(int i=0;i<instances;++i) {
            auto& r=*tracks.emplace_back(std::make_unique<Rig>(factory,info,rate));
            auto component=r.provider->getComponentPtr();
            VERIFY(r.audio->setProcessing(false)==kResultOk && component->setActive(false)==kResultOk);
            ProcessSetup setup{kRealtime,kSample32,64,double(rate)};
            VERIFY(r.audio->setupProcessing(setup)==kResultOk);
            VERIFY(component->setActive(true)==kResultOk && r.audio->setProcessing(true)==kResultOk);
            VERIFY(r.audio->getLatencySamples()==std::lround(rate*.004));
        }
    }
    VERIFY(tracks.size()==size_t(instances));
#if defined(__APPLE__) && !defined(CUMULUS_CLOCK_ANCHORS)
    if(!split) {
        VERIFY(rate==96000 && instances==2);
        return stressMac(tracks,argv[5],1800);
    }
#endif
    VERIFY(split>0);
#ifdef CUMULUS_CLOCK_ANCHORS
    int periods=(18*rate+63)/64;
#else
    int periods=(70*rate+63)/64;
#endif
    std::vector<Sample> samples(periods*2);
    std::array<std::array<float,4096>,2> source{};
    for(int c=0;c<2;++c) for(int i=0;i<4096;++i)
        source[c][i]=float(.06*std::sin(.042*i*(c+1))+.05*std::cos(.007*i));
    int pos=0;
#ifdef CUMULUS_CLOCK_ANCHORS
    anchors();
#endif
    Pacer pace(true,rate);
    for(int period=0;period<periods;++period) {
        pace.wait();
        for(int side=0;side<2;++side) {
            int n=side?64-split:split;
            int step=period*2+side;
            bool change=step%501==0,freeze=step%1501==813;
            for(int k=0;k<instances;++k) {
                auto& r=*tracks[k];
                r.events.clearQueue();
                if(!step) {
                    r.point(111,1); r.point(105,1); r.point(103,.96);
                    r.point(107,.78); r.point(108,.75);
                }
                if(change) r.point(100,.15+.7*((step/501)%2),step%n);
                if(freeze) r.point(109,1-(step/1501)%2,0);
                auto& d=r.data;
                d.numSamples=n;
                d.inputs[0].silenceFlags=d.outputs[0].silenceFlags=0;
                for(int c=0;c<2;++c) for(int i=0;i<n;++i)
                    d.inputs[0].channelBuffers32[c][i]=source[c][(pos+i+743*k)%4096];
            }
            auto start=stamp();
            auto a=tracks[0]->audio->process(tracks[0]->data);
            auto b=instances==2?tracks[1]->audio->process(tracks[1]->data):kResultOk;
            auto end=stamp();
            VERIFY(end>=start);
            VERIFY(a==kResultOk && b==kResultOk);
            for(auto& r:tracks) for(int c=0;c<2;++c) for(int i=0;i<n;++i)
                VERIFY(std::isfinite(r->sample(i,c)));
            samples[step]={start,end,n,freeze,change};
            pos+=n;
        }
        pace.finish();
    }
    pace.stop();
#ifdef CUMULUS_CLOCK_ANCHORS
    anchors();
#endif
    std::ofstream out(argv[5]);
#ifdef __APPLE__
    const uint64_t num=pace.timebase.numer, den=pace.timebase.denom;
#else
    const uint64_t num=1, den=1;
#endif
    out<<"call,frames,ns,freeze_event,position_event,start_tick,end_tick\n";
    for(int i=0;i<int(samples.size());++i) {
        auto v=samples[i];
        // Absolute time is quantized. Charge a full extra tick and round
        // upward, including calls whose entry and exit lie in the same tick.
        auto upper=((v.end-v.start+1)*num+den-1)/den;
        out<<i<<','<<v.frames<<','<<upper<<','<<v.freeze<<','<<v.change
           <<','<<v.start<<','<<v.end<<'\n';
    }
    VERIFY(out.flush());
    std::cout<<"periods "<<pace.periods<<" late "<<pace.late<<" max_wake_ns "<<pace.maxLate<<" tick_ns "<<num<<"/"<<den<<'\n';
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
