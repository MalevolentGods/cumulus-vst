#include "Rig.h"
#include "public.sdk/source/common/memorystream.h"
#include <cstring>
static bool command(Rig& r,const char* name,int sequence,int64 generation) {
    FUnknownPtr<IConnectionPoint> link(r.provider->getComponentPtr());
    auto msg=owned(new HostMessage);
    msg->setMessageID(name);
    msg->getAttributes()->setInt("sequence",sequence);
    msg->getAttributes()->setInt("generation",generation);
    return link->notify(msg)==kResultOk;
}
void recallModule(const VST3::Hosting::PluginFactory& f,const VST3::Hosting::ClassInfo& info) {
    Rig r(f,info),other(f,info);
    VERIFY(!command(r,"CMLS/1/recall",1,0));
    r.point(105,1); r.render(64000,.14);
    r.point(109,1); r.point(100,.61); r.run(128);
    auto gen=r.status("generation");
    VERIFY(!command(r,"CMLS/1/mark",2,gen-1));
    VERIFY(command(r,"CMLS/1/mark",3,gen));
    VERIFY(!command(r,"CMLS/1/mark",4,gen));
    r.run(0);
    VERIFY(r.status("point") && !other.status("point"));
    MemoryStream saved;
    auto component=r.provider->getComponentPtr();
    VERIFY(component->getState(&saved)==kResultOk && saved.getSize()>200000);
    auto data=reinterpret_cast<unsigned char*>(saved.getData());
    data[60]^=1;
    saved.seek(0,0,nullptr);
    VERIFY(component->setState(&saved)!=kResultOk && r.status("recovery"));
    data[60]^=1;
    MemoryStream unchanged;
    VERIFY(component->getState(&unchanged)==kResultOk && saved.getSize()==unchanged.getSize());
    VERIFY(!std::memcmp(saved.getData(),unchanged.getData(),saved.getSize()));
    std::vector<float> first;
    for(int i=0;i<2;++i) {
        r.point(109,0); r.point(100,.1); r.point(102,1); r.render(12000,.22);
        VERIFY(command(r,"CMLS/1/recall",5+i,r.status("generation")));
        r.run(0);
        VERIFY(r.status("position")==610000 && r.status("pitch")==500000);
        auto recalled=r.render(24000);
        if(i) VERIFY(first==recalled);
        else first=recalled;
        r.point(100,.8,64); r.run(128);
        VERIFY(r.status("position")==800000 && r.status("pitch")==500000);
        r.point(102,.4,30); r.run(64);
        VERIFY(r.status("position")==800000 && r.status("pitch")==400000);
        r.reset(); r.run(0);
        VERIFY(r.status("point") && r.status("position")==200000);
    }
    VERIFY(command(r,"CMLS/1/mark",10,r.status("generation")));
    r.run(0); r.render(12000,.2);
    auto extent=r.status("valid");
    VERIFY(command(r,"CMLS/1/recall",11,r.status("generation")));
    r.run(0);
    VERIFY(r.status("valid")==extent);
}

#include <filesystem>
#include <fstream>
void stateModule(const VST3::Hosting::PluginFactory& factory,const VST3::Hosting::ClassInfo& info) {
    Rig rig(factory,info);
    auto component=rig.provider->getComponentPtr();
    auto controller=rig.provider->getControllerPtr();
    int valid=0,invalid=0;
    for(auto& file:std::filesystem::directory_iterator("sessions")) {
        if(file.path().extension()==".upgraded") continue;
        std::ifstream input(file.path(),std::ios::binary);
        std::vector<char> payload(std::istreambuf_iterator<char>(input),{});
        MemoryStream stream(payload.data(),payload.size());
        bool good=file.path().extension()==".good";
        MemoryStream before,after;
        VERIFY(component->getState(&before)==kResultOk);
        VERIFY((component->setState(&stream)==kResultOk)==good);
        stream.seek(0,0,nullptr);
        VERIFY((controller->setComponentState(&stream)==kResultOk)==good);
        rig.run(0);
        VERIFY(component->getState(&after)==kResultOk);
        if(good) {
            // Version 1 and 2 projects save back as version 3 with the
            // controls they lack at their defaults (see the state fixtures).
            auto expected=payload;
            if(payload[4]<3) {
                auto upgraded=file.path();
                upgraded.replace_extension(".upgraded");
                std::ifstream up(upgraded,std::ios::binary);
                expected.assign(std::istreambuf_iterator<char>(up),{});
            }
            VERIFY(after.getSize()==expected.size());
            VERIFY(!std::memcmp(expected.data(),after.getData(),expected.size()));
            if(payload[18]==3) {
                rig.render(24000,.12f);
                rig.point(110,1); rig.point(102,0); rig.point(104,.25);
                rig.render(12000);
                rig.point(110,0); rig.run(64);
            }
            ++valid;
        } else {
            VERIFY(rig.status("recovery"));
            VERIFY(after.getSize()==before.getSize());
            VERIFY(!std::memcmp(before.getData(),after.getData(),before.getSize()));
            ++invalid;
        }
    }
    VERIFY(valid==49 && invalid>=110);
}
