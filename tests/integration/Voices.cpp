#include "Rig.h"
void voicesModule(const VST3::Hosting::PluginFactory& f,const VST3::Hosting::ClassInfo& info) {
    for(int from=0;from<4;++from) for(int to=0;to<4;++to) {
        Rig r(f,info);
        int seq=0;
        auto send=[&](const char* operation,int quality) {
            FUnknownPtr<IConnectionPoint> link(r.provider->getComponentPtr());
            auto msg=owned(new HostMessage);
            msg->setMessageID(operation);
            msg->getAttributes()->setInt("sequence",++seq);
            msg->getAttributes()->setInt("generation",r.status("generation"));
            msg->getAttributes()->setInt("quality",quality);
            VERIFY(link->notify(msg)==kResultOk);
            r.run(0);
        };
        send("CMLS/1/quality",from);
        r.render(64000,.12);
        r.point(109,1); r.run(64);
        auto valid=r.status("valid");
        send("CMLS/1/mark",0);
        send("CMLS/1/quality",to);
        VERIFY(r.status("quality")==to && r.status("frozen")==int(from==to));
        VERIFY(r.status("valid")== (from==to?valid:0));
        send("CMLS/1/recall",0);
        VERIFY(r.status("quality")==from && r.status("valid")==valid && r.status("frozen"));
    }
    for(int from=0;from<4;++from) for(int to=0;to<4;++to) {
        Rig r(f,info,96000);
        r.point(111,from/3.); r.render(150000,.18);
        r.point(109,1); r.run(128);
        auto valid=r.status("valid");
        VERIFY(valid>0 && r.status("frozen"));
        r.point(111,to/3.); r.point(109,1); r.run(0);
        bool clear=(to==3)!=(from==3);
        VERIFY(r.status("mode")==to && r.status("frozen")==!clear);
        VERIFY(r.status("valid")== (clear?0:valid));
        if(clear) VERIFY(r.status("cleared"));
        r.render(4800,.1);
        VERIFY(!r.status("invalid"));
    }
    for(int block:{1,7,64,128}) for(int mode:{1,2,3}) {
        Rig r(f,info,96000);
        r.point(111,mode/3.); r.run(0);
        for(int pos=0;pos<384;pos+=block) {
            for(int j=0;j<std::min(block,384-pos);++j) {
                if(pos+j<7) r.point(110,1-(pos+j)%2,j);
            }
            r.run(std::min(block,384-pos));
        }
        VERIFY(r.status("gate") && r.status("triggers")==4);
        r.point(110,0); r.run(128);
        VERIFY(!r.status("gate"));
    }
}
