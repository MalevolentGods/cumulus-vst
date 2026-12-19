// Tape and Feedback boost through the built bundle (BEADS_UPDATE.md, items 3
// and 4).
#include "Rig.h"
#include "public.sdk/source/common/memorystream.h"
#include <algorithm>
#include <cstring>

namespace {
double rms(const std::vector<float>& v,size_t from=0) {
    double sum=0;
    for(size_t i=from;i<v.size();++i) sum+=double(v[i])*v[i];
    return std::sqrt(sum/double(v.size()-from));
}
float peak(const std::vector<float>& v) {
    float p=0;
    for(float x:v) p=std::max(p,std::abs(x));
    return p;
}
}

void characterModule(const VST3::Hosting::PluginFactory& factory,const VST3::Hosting::ClassInfo& info) {
    // At zero both controls leave the output exactly as it was; Tape at full
    // changes it.
    {
        Rig plain(factory,info),zero(factory,info),worn(factory,info);
        zero.point(117,0); zero.point(118,0); zero.point(119,.5);
        worn.point(117,1);
        for(auto* r:{&plain,&zero,&worn}) r->point(105,1);
        auto a=plain.render(48000,.3f),b=zero.render(48000,.3f),c=worn.render(48000,.3f);
        VERIFY(a==b);
        VERIFY(a!=c && rms(c,24000)>.2*rms(a,24000));
    }

    // Feedback at the top with full boost rings on after the input stops and
    // the output stays under full scale.
    {
        Rig r(factory,info);
        r.point(111,1/3.); r.point(105,1); r.point(107,.6); r.point(118,1); r.point(104,.5);
        r.render(48000,.5f);
        auto tail=r.render(96000);
        VERIFY(rms(tail,48000)>.05);
        VERIFY(peak(tail)<=1.f);
    }

    // Both survive a state round trip and reach the controller.
    {
        Rig r(factory,info);
        r.point(117,.6); r.point(118,.3); r.point(119,.2);
        r.run(64,.1f);
        FUnknownPtr<IComponent> component(r.provider->getComponentPtr());
        auto saved=owned(new MemoryStream);
        VERIFY(component->getState(saved)==kResultOk);
        int64 size=0;
        saved->seek(0,IBStream::kIBSeekEnd,&size);
        VERIFY(size==16+2+3+72+4+1+24+16+8);
        VERIFY(!std::memcmp(saved->getData(),"CMLS\4\0\0\0",8));
        Rig other(factory,info);
        FUnknownPtr<IComponent> second(other.provider->getComponentPtr());
        saved->seek(0,IBStream::kIBSeekSet,nullptr);
        VERIFY(second->setState(saved)==kResultOk);
        other.run(64,.1f);
        auto again=owned(new MemoryStream);
        VERIFY(second->getState(again)==kResultOk);
        VERIFY(again->getSize()==saved->getSize() &&
               !std::memcmp(again->getData(),saved->getData(),size_t(size)));
        auto controller=other.provider->getControllerPtr();
        saved->seek(0,IBStream::kIBSeekSet,nullptr);
        VERIFY(controller->setComponentState(saved)==kResultOk);
        VERIFY(std::abs(controller->getParamNormalized(117)-.6)<1e-12);
        VERIFY(std::abs(controller->getParamNormalized(118)-.3)<1e-12);
        VERIFY(std::abs(controller->getParamNormalized(119)-.2)<1e-12);
    }

    // Envelope reshapes Granular grains: percussive and reverse settings
    // each change the output, and the center matches the default.
    {
        std::vector<float> out[3];
        for(int k=0;k<3;++k) {
            Rig r(factory,info);
            r.point(105,1); r.point(103,.3); r.point(101,.7);
            if(k) r.point(119,k==1?0:1);
            r.render(48000,.3f);
            out[k]=r.render(48000,.3f);
        }
        VERIFY(out[0]!=out[1] && out[0]!=out[2] && out[1]!=out[2]);
        VERIFY(rms(out[1])>.01 && rms(out[2])>.01);
    }
}
