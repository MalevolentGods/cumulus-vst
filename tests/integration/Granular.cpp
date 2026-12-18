#include "Rig.h"
#include <algorithm>

static double power(const std::vector<float>& samples,int skip=0) {
    double e=0;
    for(size_t i=skip;i<samples.size();++i) e+=samples[i]*samples[i];
    return e/(samples.size()-skip);
}

void granularModule(const VST3::Hosting::PluginFactory& factory,const VST3::Hosting::ClassInfo& info) {
    for(bool stereo:{false,true}) {
        Rig a(factory,info),b(factory,info);
        b.point(105,0);
        auto mix=a.render(96000,.11,128,stereo);
        auto dry=b.render(96000,.11,128,stereo);
        VERIFY(mix!=dry && power(mix)>.00001 && mix[192]!=0);
        for(int j=192;j<96000;++j) VERIFY(dry[j]==.11f*std::cos((j-192)*.031f));
        a.point(105,1); a.point(109,1);
        auto held=a.render(96000,0);
        VERIFY(power(held,48000)>1e-6);
        for(double pitch:{0.,.375,.5,.625,1.}) {
            a.point(102,pitch); a.point(100,1-pitch); a.point(101,pitch);
            VERIFY(power(a.render(24000))>0);
        }
        a.point(109,0); a.render(96000);
        VERIFY(power(a.render(48000))<1e-9);
    }
    Rig a(factory,info),b(factory,info);
    a.point(109,1); a.point(105,1); a.point(103,.5);
    VERIFY(power(a.render(24000,.2),512)==0);
    VERIFY(a.status("empty") && a.status("center"));
    a.reset(); a.run(0);
    for(auto* rig:{&a,&b}) {
        rig->point(107,.8); rig->point(108,.7);
        rig->point(104,.76); rig->point(106,.9);
        rig->render(96000,.12);
    }
    a.point(112,1); auto marker=a.render(24000,.3);
    for(int i=192;i<24000;++i) VERIFY(marker[i]==.3f*std::cos((i-192)*.031f));
    a.point(112,0);
    auto resumed=a.render(24000),tail=b.render(24000);
    VERIFY(power(tail)>0 && std::equal(resumed.begin()+192,resumed.end(),tail.begin()+192));
    a.point(110,1); a.run(1);
    a.reset();
    VERIFY(power(a.render(96000),192)==0 && !a.status("drops"));
    b.point(107,0); b.point(108,0);
    b.render(59*48000);
    VERIFY(power(b.render(48000))<1e-9);
    auto view=owned(a.provider->getControllerPtr()->createView(ViewType::kEditor));
    ViewRect bounds;
    VERIFY(view && view->getSize(&bounds)==kResultOk && bounds.getHeight()>=300);
}
