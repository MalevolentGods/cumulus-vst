#include "Rig.h"
void historyModule(const VST3::Hosting::PluginFactory& f,const VST3::Hosting::ClassInfo& info) {
    Rig r(f,info);
    auto controller=r.provider->getControllerPtr();
    auto open=[&]{
        auto view=owned(controller->createView(ViewType::kEditor));
        ViewRect bounds;
        VERIFY(view && view->getSize(&bounds)==kResultOk && bounds.getHeight()>=580);
        return view;
    };
    auto view=open();
    for(int i=0;i<12;++i) {
        r.render(2000,.2); r.render(4000);
    }
    VERIFY(r.status("valid")==32696 && r.status("bins")>20);
    r.point(109,1); r.point(100,.1); r.point(101,.2); r.run(128);
    auto head=r.status("head"),width=r.status("duration"),selection=r.status("selection");
    r.point(100,.85); r.render(4800);
    VERIFY(r.status("selection")!=selection && r.status("duration")==width);
    r.point(101,.9); r.render(4800);
    VERIFY(r.status("duration")>width && r.status("position")==850000);
    view=nullptr;
    r.render(96000);
    view=open();
    VERIFY(r.status("head")==head && r.status("voices")>0);
    VERIFY(r.status("frozen") && !r.status("point"));
}
