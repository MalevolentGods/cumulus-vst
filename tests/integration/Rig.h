#pragma once
#include "host/CallbackGuard.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/gui/iplugview.h"
#include <cmath>
#include <stdexcept>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
#define VERIFY(x) do {if(!(x)) throw std::runtime_error(#x);}while(false)

struct Rig {
    IPtr<PlugProvider> provider;
    FUnknownPtr<IAudioProcessor> audio;
    HostProcessData data;
    ParameterChanges events{20};
    int rate;
    Rig(const VST3::Hosting::PluginFactory& factory,const VST3::Hosting::ClassInfo& info,int hz=48000)
        :provider(owned(new PlugProvider(factory,info,true))),rate(hz) {
        VERIFY(provider->initialize());
        auto component=provider->getComponentPtr();
        audio=FUnknownPtr<IAudioProcessor>(component);
        ProcessSetup setup{kRealtime,kSample32,128,double(rate)};
        VERIFY(audio && audio->setupProcessing(setup)==kResultOk);
        for(auto dir:{kInput,kOutput}) VERIFY(component->activateBus(kAudio,dir,0,true)==kResultOk);
        VERIFY(data.prepare(*component,128,kSample32));
        data.inputParameterChanges=&events;
        VERIFY(component->setActive(true)==kResultOk && audio->setProcessing(true)==kResultOk);
    }
    ~Rig() {
        audio->setProcessing(false);
        provider->getComponentPtr()->setActive(false);
    }
    void point(ParamID id,double value,int offset=0) {
        int32 index;
        auto queue=events.addParameterData(id,index);
        VERIFY(queue && queue->addPoint(offset,value,index)==kResultOk);
    }
    int64 status(const char* field) {
        auto msg=owned(new HostMessage);
        msg->setMessageID("CMLS/1/status");
        FUnknownPtr<IConnectionPoint> link(provider->getComponentPtr());
        VERIFY(link->notify(msg)==kResultOk);
        int64 value;
        VERIFY(msg->getAttributes()->getInt(field,value)==kResultOk);
        return value;
    }
    void reset() {
        auto msg=owned(new HostMessage);
        msg->setMessageID("CMLS/1/reset");
        FUnknownPtr<IConnectionPoint> link(provider->getComponentPtr());
        VERIFY(link->notify(msg)==kResultOk);
    }
    void run(int n,float input=0,int start=0,bool stereo=false) {
        data.numSamples=n;
        data.inputs[0].silenceFlags=data.outputs[0].silenceFlags=0;
        for(int c=0;c<2;++c) for(int j=0;j<n;++j) {
            data.inputs[0].channelBuffers32[c][j]=input*std::cos((start+j)*(stereo&&c?.053f:.031f));
            data.outputs[0].channelBuffers32[c][j]=NAN;
        }
        {
            cumulus::CallbackGuard guard;
            VERIFY(audio->process(data)==kResultOk && !guard.violations());
        }
        events.clearQueue();
        for(int c=0;c<2;++c) for(int j=0;j<n;++j) VERIFY(std::isfinite(sample(j,c)));
    }
    float sample(int i,int c=0) const {return data.outputs[0].channelBuffers32[c][i];}
    std::vector<float> render(int length,float level=0,int block=128,bool stereo=false) {
        std::vector<float> v;
        for(int pos=0;pos<length;pos+=block) {
            int n=std::min(block,length-pos);
            run(n,level,pos,stereo);
            for(int j=0;j<n;++j) v.push_back(sample(j));
        }
        return v;
    }
};
void granularModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
void automationModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
void motionModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
void characterModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
