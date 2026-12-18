#include "History.h"
#include "vstgui/lib/cvstguitimer.h"
#include <cstdio>
#include "vstgui/lib/platform/iplatformframe.h"
#include <cstring>

namespace cumulus {
using namespace VSTGUI;
namespace {
constexpr CColor mint{126,233,205,255}, gold{255,191,115,255}, white{231,239,249,255};
constexpr const char* names[]={"Position","Size","Pitch","Density","Texture","Dry / Wet",
                                "Stereo spread","Feedback","Reverb"};

}
class Editor final : public VSTGUIEditor, public IControlListener {
    Controller& owner;
    CControl* controls[13]{};
    CTextLabel* readings[9]{};
    CTextLabel* hint{};
    Trigger* trigger{};
    History* history{};
    CTextLabel *extent{},*status{},*meter{};
    CTextButton *mark{},*recall{},*resetButton{},*cancel{};
    CTextButton *modes[4]{},*qualitiesUI[4]{};
    CTextLabel* axis{};
    int confirmation{};
    uint64_t capture{};
    int mode{};
    const char* notice=nullptr;
    void command(int id) {
        const auto& d=owner.display();
        if(id==203) {
            if(!confirmation && (d.recovery || d.cleared)) owner.request("CMLS/1/ack");
            confirmation=0;
            notice=nullptr;
            return;
        }
        bool chooseMode=id>=210 && id<214, chooseQuality=id>=220;
        if((chooseMode && id==210+d.mode) || (chooseQuality && id==220+d.quality)) {
            confirmation=0;
            return;
        }
        bool destructive=chooseQuality || (chooseMode && (d.mode==3)!=(id==213));
        if(confirmation==id) {
            confirmation=0;
            if(d.captured!=capture || mode!=d.mode) {
                notice="Capture changed. Try again.";
                return;
            }
        } else if(d.frozen && (destructive || id==202 || (id==201 && d.captured!=d.marked))) {
            confirmation=id;
            capture=d.captured;
            mode=d.mode;
            return;
        }
        confirmation=0;
        if(chooseMode) {
            double value=(id-210)/3.;
            owner.beginEdit(111);
            owner.setParamNormalized(111,value);
            owner.performEdit(111,value);
            owner.endEdit(111);
            notice=nullptr;
            return;
        }
        if(chooseQuality) {
            notice=owner.request("CMLS/1/quality",id-220)?nullptr:owner.error();
            return;
        }
        const char* op=id==200?"CMLS/1/mark":id==201?"CMLS/1/recall":"CMLS/1/reset";
        notice=owner.request(op)?nullptr:owner.error();
    }
    CTextLabel* label(CRect rect,const char* text,CColor color,CHoriTxtAlign align=kLeftText) {
        auto l=new CTextLabel(rect,text);
        l->setTransparency(true);
        l->setFontColor(color);
        l->setHoriAlign(align);
        frame->addView(l);
        return l;
    }
    void refresh(bool poll=false) {
        const auto& d=poll?owner.poll():owner.display();
        history->update(d);
        char info[128];
        for(int i=0;i<4;++i) {
            auto title=[&](CTextButton* b,const char* text,bool selected) {
                std::snprintf(info,sizeof info,"%s%s",confirmation==b->getTag()?"Confirm ":selected?"✓  ":"",text);
                b->setTitle(info);
            };
            title(modes[i],modeName(i),d.mode==i);
            title(qualitiesUI[i],qualityName(i),d.quality==i);
        }
        axis->setText(d.mode==3?"BANK POSITION   →        ↑ WARP":"← Older     POSITION     Newer →        ↑ SIZE");
        double rate=d.quality<2?32000.:16000.;
        if(d.mode==3) std::snprintf(info,sizeof info,"%u / %u banks stored   ·   %s",d.valid,d.capacity,d.gate?"Glitch held":"Hold Trigger to glitch");
        else if(d.mode==2 && d.tap) std::snprintf(info,sizeof info,"Tap %.1f ms   ·   %.2f s recorded   /   %.2f s free",1000*d.tap/rate,d.valid/rate,(d.capacity-d.valid)/rate);
        else std::snprintf(info,sizeof info,"%.2f s recorded    /    %.2f s free",d.valid/rate,(d.capacity-d.valid)/rate);
        extent->setText(info);
        std::snprintf(info,sizeof info,"IN  %.2f%%    OUT  %.2f%%",100*d.input,100*d.output);
        meter->setText(info);
        recall->setMouseEnabled(d.point);
        recall->setWantsFocus(d.point);
        recall->setTitle(!d.point?"No mark":confirmation==201?"Confirm recall":"Recall");
        resetButton->setTitle(confirmation==202?"Confirm reset":"Reset");
        mark->setTitle(d.point?"Replace mark":"Mark");
        cancel->setVisible(confirmation || d.recovery || d.cleared || notice);
        cancel->setTitle(confirmation?"Cancel":d.recovery?"Acknowledge":"Dismiss");
        status->setText(confirmation>=210?"This clears held audio. Click the same choice to confirm or Cancel.":confirmation?"Discard the current frozen audio?":
            notice?notice:d.recovery?"State rejected. Previous sound kept.":
            owner.pending()?"Applying command...":d.invalid?"Invalid automation received":
            d.cleared==1?"Spectral mode change cleared history and released Freeze.":
            d.cleared==2?"Quality change cleared history and released Freeze.":
            d.point?(d.marked?"Frozen point saved":"Live point saved"):"Mark a sound to enable Recall");
        for(int i=0;i<13;++i) {
            auto control=controls[i];
            if(!control || control->isEditing()) continue;
            auto v=float(owner.getParamNormalized(100+i));
            if(control->getValueNormalized()!=v) {
                control->setValueNormalized(v);
                control->invalid();
            }
        }
        for(int i=0;i<9;++i) {
            char value[32];
            double v=controls[i]->getValueNormalized();
            if(i==1 && d.mode==3) std::snprintf(value,sizeof value,"%.1f %%   warp %.2f",100*v,.5+4*(v-.5)*(v-.5)*(v-.5));
            else if((i==6 && d.mode!=0) || (i==0 && d.mode==2 && d.tap && !d.frozen))
                std::snprintf(value,sizeof value,"%.1f %%   inactive",100*v);
            else if(i==1) std::snprintf(value,sizeof value,"%.1f %%   %.1f ms",100*v,d.duration);
            else if(i==2) std::snprintf(value,sizeof value,"%+.2f st",96*v-48);
            else std::snprintf(value,sizeof value,"%.1f %%",100*v);
            readings[i]->setText(value);
        }
        auto density=controls[3]->getValueNormalized();
        bool frozen=controls[9]->getValueNormalized()>=.5;
        auto freeze=static_cast<CTextButton*>(controls[9]);
        freeze->setTitle(frozen?"❄  Frozen":"Freeze");
        const char* advice=frozen?
            "Frozen   /   Feedback stops recording and adds reverb.":
            "Live   /   Freeze a phrase, then move Position and Size.";
        if(!frozen && d.mode==1) advice="Stretch   /   Trigger twice to set the sweep time.";
        if(!frozen && d.mode==2) advice=d.tap?"Taps override delay time.":"Free delay   /   Tap Trigger twice to sync.";
        if(!frozen && d.mode==3) advice="Spectral   /   Move between banks and hold Trigger for glitch.";
        if(d.mode==0 && density>=.47f && density<=.53f) advice="Manual grains   /   Trigger or move Density";
        CPoint mouse;
        auto hovered=frame->getCurrentMouseLocation(mouse)?frame->getViewAt(mouse):nullptr;
        for(auto view:{frame->getFocusView(),hovered}) {
            if(view==history) advice=d.mode==3?"Move between banks. Drag up to warp frequencies.":"Drag to select a hit. Move up for longer grains. Arrow keys adjust one axis.";
            for(int i=0;i<9;++i) if(view==controls[i]) advice=listeningHint(i,d.mode,frozen,d.tap);
        }
        if(frozen && owner.emptyHold()) advice="Empty capture   /   Release Freeze to record";
        hint->setText(advice);
#if defined(__APPLE__) && defined(CUMULUS_NATIVE_TRACE)
        extern void historyPilot(void*,const Display&,const char*,const char*);
        if(poll && frame->getPlatformFrame()) historyPilot(frame->getPlatformFrame()->getPlatformRepresentation(),
            d,advice,status->getText().data());
#endif
    }
public:
    explicit Editor(Controller& c):VSTGUIEditor(&c),owner(c) {
        setRect(ViewRect(0,0,736,732));
        setIdleRate(50);
    }
    bool PLUGIN_API open(void* parent,const PlatformType& type) override {
        frame=new CFrame({0,0,736,732},this);
        frame->setBackgroundColor({19,27,39,255});
        frame->setFocusDrawingEnabled(true);
        owner.probe();
        auto title=label({28,16,270,54},"C U M U L U S",white);
        title->setFont(kNormalFontVeryBig);
        axis=label({28,68,395,93},"← Older     POSITION     Newer →        ↑ SIZE",mint);
        extent=label({395,68,706,93},"",white,kRightText);
        history=new History({28,98,706,224},owner);
        frame->addView(history);
        label({28,679,100,717},"QUALITY",mint);
        for(int i=0;i<4;++i) {
            double x=28+112*i;
            modes[i]=new CTextButton({x,229,x+108,256},this,210+i,modeName(i));
            frame->addView(modes[i]);
            x=103+152*i;
            qualitiesUI[i]=new CTextButton({x,681,x+147,715},this,220+i,qualityName(i));
            frame->addView(qualitiesUI[i]);
        }
        meter=label({480,230,706,254},"",white,kRightText);

        Sound defaults;
        for(int i=0;i<9;++i) {
            double x=i<5?28:386,y=260+(i%5)*62;
            label({x,y,x+165,y+24},names[i],white);
            readings[i]=label({x+167,y,x+320,y+24},"",i<5?mint:gold,kRightText);
            auto slider=new CSlider({x,y+29,x+320,y+46},this,100+i,CPoint(0,0),320,nullptr,nullptr);
            slider->setDrawStyle(CSlider::kDrawBack|CSlider::kDrawValue|
                                 (i==2?CSlider::kDrawValueFromCenter:0));
            slider->setBackColor({49,65,84,255});
            slider->setValueColor(i<5?mint:gold);
            slider->setDefaultValue(defaults.values[i]);
            slider->setWantsFocus(true);

            frame->addView(slider);
            controls[i]=slider;
        }
        controls[9]=new CTextButton({338,19,456,56},this,109,"Freeze",CTextButton::kOnOffStyle);
        controls[10]=trigger=new Trigger({466,19,582,56},this);
        controls[12]=new CTextButton({592,19,706,56},this,112,"Bypass",CTextButton::kOnOffStyle);
        for(int i:{9,10,12}) frame->addView(controls[i]);
        auto reset=new CTextButton({386,517,706,554},this,102,"Reset pitch to unison");
        frame->addView(reset);
        hint=label({28,565,706,593},"",white);
        mark=new CTextButton({28,601,163,636},this,200,"Mark");
        recall=new CTextButton({172,601,307,636},this,201,"Recall");
        resetButton=new CTextButton({316,601,451,636},this,202,"Reset");
        cancel=new CTextButton({571,601,706,636},this,203,"Cancel");
        for(auto button:{mark,recall,resetButton,cancel}) frame->addView(button);
        status=label({28,640,706,673},"",gold);
        if(frame->open(parent,type)) {refresh(true); return true;}
        close();
        return false;
    }
    CMessageResult notify(CBaseObject* sender,const char* msg) override {
        if(frame && hint && msg==CVSTGUITimer::kMsgTimer) refresh(true);
        return VSTGUIEditor::notify(sender,msg);
    }
    void beginEdit(int32_t id) override {if(id<200) VSTGUIEditor::beginEdit(id);}
    void endEdit(int32_t id) override {if(id<200) VSTGUIEditor::endEdit(id);}
    void valueChanged(CControl* c) override {
        int id=c->getTag();
        double v=c->getValueNormalized();
        if(id>=200) {if(v>0) {command(id); refresh();} return;}
        if(id==102 && c!=controls[2]) {
            if(v==0) return;
            v=.5;
        }
        owner.setParamNormalized(id,v);
        owner.performEdit(id,v);
        refresh();
    }
    tresult PLUGIN_API onFocus(TBool state) override {
        if(!state && history) history->finish();
        if(!state && trigger) trigger->releaseGate();
        return VSTGUIEditor::onFocus(state);
    }
    void PLUGIN_API close() override {
        if(trigger) trigger->releaseGate();
        if(history) history->finish();
        history=nullptr;
        confirmation=0;
        trigger=nullptr;
        hint=nullptr;
        if(frame) {frame->close(); frame=nullptr;}
    }
};
IPlugView* Controller::createView(FIDString name) {
    if(name && !std::strcmp(name,ViewType::kEditor)) return new Editor(*this);
    return nullptr;
}
}
