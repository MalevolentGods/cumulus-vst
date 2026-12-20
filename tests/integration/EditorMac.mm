#include "host/PointerMac.h"
#include "Rig.h"
#include "../../src/editor/Presets.h"
#include "../../src/editor/PresetFile.h"
#include <filesystem>
#include "pluginterfaces/base/keycodes.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>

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
// The quality list opens from its button; options sit 33 px apart below it.
void quality(NSView* view,int index) {
    clickEditor(view,640,98);
    clickEditor(view,640,132+33*index);
}
// The preset list opens below the header button, 33 px per entry.
void preset(NSView* view,int index) {
    clickEditor(view,487,42);
    clickEditor(view,487,76+33*index);
}
// "User" opens a side list beside the menu; its rows start level with that entry.
void userPreset(NSView* view,int index) {
    clickEditor(view,487,42);
    clickEditor(view,487,76+33*cumulus::presetCount);
    clickEditor(view,690,76+33*(cumulus::presetCount+index));
}
NSBitmapImageRep* capture(NSView* view) {
    auto rep=[view bitmapImageRepForCachingDisplayInRect:view.bounds];
    [view cacheDisplayInRect:view.bounds toBitmapImageRep:rep];
    return rep;
}
void checkClouds(NSView* view,bool confirming) {
    auto rep=capture(view);
    // Sample in editor coordinates at either backing scale. Allow for antialiasing
    // and display colour conversion instead of comparing whole screenshots.
    auto accents=[&](int left,int top,int right,int bottom) {
        struct {int mint=0,lavender=0,gold=0,white=0;} count;
        for(int y=top;y<bottom;++y) for(int x=left;x<right;++x) {
            auto pixel=[rep colorAtX:x*rep.pixelsWide/900 y:y*rep.pixelsHigh/968];
            auto color=[pixel colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
            auto r=color.redComponent,g=color.greenComponent,b=color.blueComponent;
            if(g>.6 && g>r+.2) ++count.mint;
            if(b>.7 && b>g+.2) ++count.lavender;
            if(r>.7 && r>b+.25) ++count.gold;
            if(r>.75 && g>.75 && b>.75) ++count.white;
        }
        return count;
    };
    auto logo=accents(22,16,74,68);
    VERIFY(logo.mint>30 && logo.lavender>20);
    auto memory=accents(728,558,862,646);
    VERIFY(memory.gold>100 && memory.mint>40 && memory.lavender>40);
    auto cancel=accents(728,646,862,678);
    VERIFY(cancel.gold+cancel.mint+cancel.lavender==0);
    VERIFY((cancel.white>10)==confirming);
}
void snapshot(NSView* view,const char* name) {
    auto folder=std::getenv("CUMULUS_EDITOR_SNAPSHOT");
    if(!folder) return;
    auto rep=capture(view);
    NSString* path=[NSString stringWithFormat:@"%s/%s.png",folder,name];
    [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:path atomically:YES];
}
void idle() {
    [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.12]];
}
}
void editorMac(const VST3::Hosting::PluginFactory& factory,const VST3::Hosting::ClassInfo& info) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        auto presetFolder=std::filesystem::temp_directory_path()/"cumulus-editor-presets";
        std::filesystem::remove_all(presetFolder);
        setenv("CUMULUS_PRESET_DIR",presetFolder.c_str(),1);
        Handler handler;
        Rig r(factory,info);
        auto controller=r.provider->getControllerPtr();
        VERIFY(controller->setComponentHandler(&handler)==kResultOk);
        auto plug=owned(controller->createView(ViewType::kEditor));
        NSWindow* window=[[CumulusTestWindow alloc] initWithContentRect:NSMakeRect(0,0,900,968)
            styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        auto parent=window.contentView;
        VERIFY(plug->attached((__bridge void*)parent,kPlatformTypeNSView)==kResultOk);
        NSView* view=parent.subviews.firstObject;
        VERIFY(view);
        idle();
        snapshot(view,"editor-initial");
        clickEditor(view,643,622);
        VERIFY(handler.events.empty() && !r.status("point"));
        pointer(view,NSEventTypeLeftMouseDown,563,237);
        pointer(view,NSEventTypeLeftMouseDragged,502,207);
        pointer(view,NSEventTypeLeftMouseUp,502,207);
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
        clickEditor(view,643,582);
        r.run(0); idle();
        VERIFY(r.status("point") && handler.dirty==1);
        // Freeze new audio so recalling the saved mark requires confirmation.
        r.point(109,0); r.render(12000,.22);
        r.point(109,1); r.run(128); idle();
        snapshot(view,"editor-marked");
        checkClouds(view,false);
        auto gen=r.status("generation");
        clickEditor(view,643,622);
        idle();
        snapshot(view,"editor-confirm-recall");
        checkClouds(view,true);
        clickEditor(view,795,662);
        r.run(0); idle();
        VERIFY(r.status("generation")==gen && r.status("frozen") && handler.events.empty());
        clickEditor(view,643,662);
        clickEditor(view,795,662);
        r.run(0); idle();
        VERIFY(r.status("generation")==gen && r.status("frozen") && handler.events.empty());
        clickEditor(view,643,662);
        clickEditor(view,643,662);
        r.run(0); idle();
        VERIFY(!r.status("frozen") && r.status("point"));
        clickEditor(view,643,622);
        r.run(0); idle();
        VERIFY(r.status("frozen") && handler.events.empty() && handler.changed==2);
        VERIFY(controller->getParamNormalized(100)==x);
        snapshot(view,"editor-frozen");
        clickEditor(view,412,98);  // crossing into Spectral needs confirmation
        clickEditor(view,795,662);
        r.run(0); idle();
        VERIFY(handler.events.empty() && r.status("frozen") && r.status("mode")==0);
        quality(view,3);  // quality, then cancel
        clickEditor(view,795,662);
        r.run(0); idle();
        VERIFY(handler.events.empty() && r.status("frozen") && r.status("quality")==0);
        quality(view,3);
        quality(view,3);
        r.run(0); idle();
        VERIFY(handler.events.empty() && !r.status("frozen") && r.status("quality")==3);
        clickEditor(view,643,622);
        r.run(0); idle();
        VERIFY(r.status("quality")==0 && r.status("frozen"));
        clickEditor(view,412,98);
        clickEditor(view,412,98);
        VERIFY(handler.events==std::vector<int>({111,1111,-111}));
        handler.events.clear();
        // A preset sets the mode and all nine dials as one group edit.
        auto expectPreset=[&](int index) {
            const auto& p=cumulus::presets[index];
            std::vector<int> want{1,111,1111,-111};
            // Presets also set Sync, the three scatter controls, Tape,
            // Feedback boost and Envelope.
            for(int id=100;id<109;++id) {want.insert(want.end(),{id,id+1000,-id});}
            for(int id=113;id<120;++id) {want.insert(want.end(),{id,id+1000,-id});}
            want.push_back(-1);
            VERIFY(handler.events==want);
            VERIFY(controller->getParamNormalized(111)==p.mode/3.);
            for(int i=0;i<9;++i) VERIFY(std::abs(controller->getParamNormalized(100+i)-p.values[i])<1e-9);
            VERIFY(controller->getParamNormalized(113)==p.sync);
            for(int i=0;i<3;++i) VERIFY(std::abs(controller->getParamNormalized(114+i)-p.scatter[i])<1e-9);
            VERIFY(std::abs(controller->getParamNormalized(117)-p.tape)<1e-9);
            VERIFY(std::abs(controller->getParamNormalized(118)-p.boost)<1e-9);
            VERIFY(std::abs(controller->getParamNormalized(119)-p.envelope)<1e-9);
            handler.events.clear();
        };
        preset(view,5);  // Tape Stretch stays outside Spectral: no confirmation
        expectPreset(5);
        idle();
        snapshot(view,"editor-preset");
        clickEditor(view,487,42);  // list open, then closed again by its button
        idle();
        snapshot(view,"editor-preset-list");
        clickEditor(view,487,42);
        VERIFY(handler.events.empty());
        preset(view,8);  // Frozen Spectrum would clear held audio: confirm first
        VERIFY(handler.events.empty());
        preset(view,8);
        expectPreset(8);
        // Save the current sound, the default name and folder.
        clickEditor(view,487,42);
        clickEditor(view,487,76+33*(cumulus::presetCount+1));
        clickEditor(view,469,120);
        VERIFY(handler.events.empty());
        auto saved=cumulus::scanUserPresets(presetFolder);
        VERIFY(saved.size()==1 && saved[0].name=="User preset 1" && saved[0].sound.mode==3);
        for(int i=0;i<9;++i) VERIFY(std::abs(saved[0].sound.values[i]-cumulus::presets[8].values[i])<1e-9);
        preset(view,0);
        expectPreset(0);
        // Loading it crosses into Spectral while frozen, so it asks first.
        userPreset(view,0);
        VERIFY(handler.events.empty());
        userPreset(view,0);
        expectPreset(8);
        // Motion row: Sync toggles parameter 113, scatter dials drag 114–116.
        clickEditor(view,120,830);
        VERIFY((handler.events==std::vector<int>{113,1113,-113}) && controller->getParamNormalized(113)==1);
        handler.events.clear();
        for(int i=0;i<3;++i) {
            double cx=395+190*i;
            pointer(view,NSEventTypeLeftMouseDown,cx,830);
            pointer(view,NSEventTypeLeftMouseDragged,cx,790);
            pointer(view,NSEventTypeLeftMouseUp,cx,790);
            VERIFY(handler.events.size()>=3 && handler.events.front()==114+i && handler.events.back()==-114-i);
            VERIFY(controller->getParamNormalized(114+i)>.55);
            handler.events.clear();
        }
        idle();
        snapshot(view,"editor-motion");
        // A scattered preset shows its own values.
        preset(view,10);
        expectPreset(10);
        // Atmosphere: Boost (118) and Tape (117) sit beside Feedback and Reverb.
        // Envelope (119) is the sixth Grain dial.
        for(auto [cx,id]:{std::pair{324.,118},std::pair{492.,117}}) {
            pointer(view,NSEventTypeLeftMouseDown,cx,630);
            pointer(view,NSEventTypeLeftMouseDragged,cx,590);
            pointer(view,NSEventTypeLeftMouseUp,cx,590);
            VERIFY(handler.events.size()>=3 && handler.events.front()==id && handler.events.back()==-id);
            VERIFY(controller->getParamNormalized(id)>.05);
            handler.events.clear();
        }
        pointer(view,NSEventTypeLeftMouseDown,793,418);
        pointer(view,NSEventTypeLeftMouseDragged,793,378);
        pointer(view,NSEventTypeLeftMouseUp,793,378);
        VERIFY(handler.events.size()>=3 && handler.events.front()==119 && handler.events.back()==-119);
        VERIFY(controller->getParamNormalized(119)>.55);
        handler.events.clear();
        idle();
        snapshot(view,"editor-character");
        // Presets with Tape and boost, and with a reverse Envelope.
        preset(view,14);
        expectPreset(14);
        preset(view,16);
        expectPreset(16);
        std::filesystem::remove_all(presetFolder);
        VERIFY(plug->removed()==kResultOk);
        controller->setComponentHandler(nullptr);
    }
}
