#include "Rig.h"
#include "public.sdk/source/common/memorystream.h"
#include <atomic>
#include <thread>
#include <cstring>
using Bytes=std::vector<char>;
static Bytes save(Rig& r) {
    MemoryStream s;
    VERIFY(r.provider->getComponentPtr()->getState(&s)==kResultOk);
    auto first=static_cast<char*>(s.getData());
    return {first,first+s.getSize()};
}
static void load(Rig& r,Bytes& b) {
    MemoryStream s(b.data(),b.size());
    VERIFY(r.provider->getComponentPtr()->setState(&s)==kResultOk);
    s.seek(0,0,nullptr);
    VERIFY(r.provider->getControllerPtr()->setComponentState(&s)==kResultOk);
}
void projectStateModule(const VST3::Hosting::PluginFactory& f,const VST3::Hosting::ClassInfo& info) {
    Rig first(f,info),second(f,info),target(f,info);
    for(auto r:{&first,&second}) {
        r->point(111,2./3.); r->point(105,1);
        r->point(100,r==&first?.22:.61);
        r->render(64000,r==&first?.14:.24);
        for(int i=0;i<2;++i) {
            r->point(110,1); r->point(110,0,15);
            r->render(12000,.10);
        }
        r->point(109,1);
        r->run(64);
        VERIFY(r->status("tap")==8000);
    }
    auto b=save(second),a=save(first);
    VERIFY(a!=b);
    auto controller=target.provider->getControllerPtr();
    VERIFY(target.audio->setProcessing(false)==kResultOk);
    load(target,a);
    VERIFY(save(target)==a && target.status("tap")==8000);
    VERIFY(controller->getParamNormalized(100)==.22 && controller->getParamNormalized(109)==1);
    VERIFY(target.audio->setProcessing(true)==kResultOk);
    auto fresh=target.render(16000);
    load(target,b);
    VERIFY(save(target)==a);
    target.run(0);
    VERIFY(save(target)==b && controller->getParamNormalized(100)==.61);
    target.render(19000);
    load(target,a);
    VERIFY(fresh==target.render(16000));
    std::atomic<bool> ready{},finish{};
    std::atomic<int> reads{};
    auto read=[&]{
        ready=true;
        while(!finish.load()) {
            auto bytes=save(target);
            VERIFY(bytes==a || bytes==b);
            ++reads;
        }
    };
    std::thread reader(read);
    while(!ready.load()) std::this_thread::yield();
    for(int i=0;i<60;++i) { load(target,i%2?a:b); target.run(0); }
    finish=true;
    reader.join();
    VERIFY(reads>0);
    auto damaged=a;
    damaged.back()^=1;
    MemoryStream invalid(damaged.data(),damaged.size());
    VERIFY(target.provider->getComponentPtr()->setState(&invalid)!=kResultOk);
    VERIFY(save(target)==a && target.status("recovery"));
    target.point(112,1); target.run(0);
    auto bypassed=save(target);
    load(second,bypassed);
    second.run(0);
    VERIFY(second.provider->getControllerPtr()->getParamNormalized(112)==1);
    VERIFY(save(second)==bypassed);
}
