#include "host/PointerMac.h"
#include "Rig.h"
#include "pluginterfaces/base/keycodes.h"
#include <cstdio>

@interface CumulusTestWindow : NSWindow
@end
@implementation CumulusTestWindow
- (BOOL)isKeyWindow {return YES;}
@end
namespace {
struct Handler final : IComponentHandler,IComponentHandler2 {
    std::vector<int> events;
    int dirty=0,changed=0;
    uint32 PLUGIN_API addRef() override {return 1;}
    uint32 PLUGIN_API release() override {return 1;}
    tresult PLUGIN_API queryInterface(const TUID id,void** ptr) override {
        if(FUnknownPrivate::iidEqual(id,IComponentHandler2::iid)) *ptr=static_cast<IComponentHandler2*>(this);
        else if(FUnknownPrivate::iidEqual(id,IComponentHandler::iid) ||
                FUnknownPrivate::iidEqual(id,FUnknown::iid)) *ptr=static_cast<IComponentHandler*>(this);
        else {*ptr=nullptr; return kNoInterface;}
        return kResultOk;
    }
    tresult PLUGIN_API beginEdit(ParamID id) override {events.push_back(id);return kResultOk;}
    tresult PLUGIN_API performEdit(ParamID id,double) override {events.push_back(id+1000);return kResultOk;}
    tresult PLUGIN_API endEdit(ParamID id) override {events.push_back(-int(id));return kResultOk;}
    tresult PLUGIN_API restartComponent(int32 flags) override {if(flags&kParamValuesChanged) ++changed;return kResultOk;}
    tresult PLUGIN_API setDirty(TBool v) override {dirty+=v;return kResultOk;}
    tresult PLUGIN_API requestOpenEditor(FIDString) override {return kNotImplemented;}
    tresult PLUGIN_API startGroupEdit() override {events.push_back(1);return kResultOk;}
    tresult PLUGIN_API finishGroupEdit() override {events.push_back(-1);return kResultOk;}
};
void idle() {
    [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.12]];
}
}
void editorMac(const VST3::Hosting::PluginFactory& factory,const VST3::Hosting::ClassInfo& info) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        Handler handler;
        Rig r(factory,info);
        auto controller=r.provider->getControllerPtr();
        VERIFY(controller->setComponentHandler(&handler)==kResultOk);
        auto plug=owned(controller->createView(ViewType::kEditor));
        NSWindow* window=[[CumulusTestWindow alloc] initWithContentRect:NSMakeRect(0,0,736,732)
            styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        auto parent=window.contentView;
        VERIFY(plug->attached((__bridge void*)parent,kPlatformTypeNSView)==kResultOk);
        NSView* view=parent.subviews.firstObject;
        VERIFY(view);
        idle();
        clickEditor(view,238,619);
        VERIFY(handler.events.empty() && !r.status("point"));
        pointer(view,NSEventTypeLeftMouseDown,460,180);
        pointer(view,NSEventTypeLeftMouseDragged,410,150);
        pointer(view,NSEventTypeLeftMouseUp,410,150);
        for(auto x:handler.events) std::fprintf(stderr,"%d ",x);
        VERIFY(handler.events==std::vector<int>({1,100,101,-1,1,1100,1101,-1,1,1100,1101,-1,1,-100,-101,-1}));
        handler.events.clear();
        auto x=controller->getParamNormalized(100), y=controller->getParamNormalized(101);
        VERIFY(x>.2 && y>.4 && plug->onKeyDown(0,KEY_UP,0)==kResultOk);
        VERIFY(x==controller->getParamNormalized(100) && y<controller->getParamNormalized(101));
        VERIFY(handler.events==std::vector<int>({101,1101,-101}));
        handler.events.clear();
        r.render(56000,.15);
        r.point(109,1); r.point(100,x); r.run(128); idle();
        clickEditor(view,90,619);
        r.run(0); idle();
        VERIFY(r.status("point") && handler.dirty==1);
        auto gen=r.status("generation");
        clickEditor(view,380,619);
        clickEditor(view,635,619);
        r.run(0); idle();
        VERIFY(r.status("generation")==gen && r.status("frozen") && handler.events.empty());
        clickEditor(view,380,619);
        clickEditor(view,380,619);
        r.run(0); idle();
        VERIFY(!r.status("frozen") && r.status("point"));
        clickEditor(view,238,619);
        r.run(0); idle();
        VERIFY(r.status("frozen") && handler.events.empty() && handler.changed==2);
        VERIFY(controller->getParamNormalized(100)==x);
        clickEditor(view,410,243);  // crossing into Spectral needs confirmation
        clickEditor(view,630,619);
        r.run(0); idle();
        VERIFY(handler.events.empty() && r.status("frozen") && r.status("mode")==0);
        clickEditor(view,605,697);  // quality, then cancel
        clickEditor(view,630,619);
        r.run(0); idle();
        VERIFY(handler.events.empty() && r.status("frozen") && r.status("quality")==0);
        clickEditor(view,605,697);
        clickEditor(view,605,697);
        r.run(0); idle();
        VERIFY(handler.events.empty() && !r.status("frozen") && r.status("quality")==3);
        clickEditor(view,238,619);
        r.run(0); idle();
        VERIFY(r.status("quality")==0 && r.status("frozen"));
        clickEditor(view,410,243);
        clickEditor(view,410,243);
        VERIFY(handler.events==std::vector<int>({111,1111,-111}));
        VERIFY(plug->removed()==kResultOk);
        controller->setComponentHandler(nullptr);
    }
}
