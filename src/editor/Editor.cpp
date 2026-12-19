#include "History.h"
#include "Theme.h"
#include "Presets.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/cvstguitimer.h"
#include <cstdio>
#include "vstgui/lib/platform/iplatformframe.h"
#include <cstring>
#include <cmath>

namespace cumulus {
using namespace VSTGUI;
namespace {
using theme::mint; using theme::gold;
constexpr CColor white=theme::ink;
constexpr CCoord W=900,H=790;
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
    CTextButton *modes[4]{},*qualitiesUI[4]{},*qualityMenu{};
    CViewContainer* qualityList{};
    CTextButton *presetMenu{},*presetsUI[presetCount]{};
    CViewContainer* presetList{};
    CTextLabel *axis{},*memo{};
    int shownMode=-1;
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
        bool chooseMode=id>=210 && id<214, chooseQuality=id>=220 && id<224;
        bool choosePreset=id>=240 && id<240+presetCount;
        if((chooseMode && id==210+d.mode) || (chooseQuality && id==220+d.quality)) {
            confirmation=0;
            return;
        }
        bool destructive=chooseQuality || (chooseMode && (d.mode==3)!=(id==213)) ||
            (choosePreset && (d.mode==3)!=(presets[id-240].mode==3));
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
        if(choosePreset) {
            // One undoable step in hosts that group edits.
            const auto& p=presets[id-240];
            owner.startGroupEdit();
            auto set=[&](int32_t param,double value) {
                owner.beginEdit(param);
                owner.setParamNormalized(param,value);
                owner.performEdit(param,value);
                owner.endEdit(param);
            };
            set(111,p.mode/3.);
            for(int i=0;i<9;++i) set(100+i,p.values[i]);
            owner.finishGroupEdit();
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
            title(modes[i],modeName(i),false);
            title(qualitiesUI[i],qualityName(i),d.quality==i);
            if(shownMode!=d.mode) theme::style(modes[i],white,d.mode==i);
        }
        shownMode=d.mode;
        bool qualityConfirm=confirmation>=220 && confirmation<224;
        std::snprintf(info,sizeof info,"%s%s   ▾",qualityConfirm?"Confirm ":"",
                      qualityName(qualityConfirm?confirmation-220:d.quality));
        qualityMenu->setTitle(info);
        // Name the preset the dials still match, or mark it edited.
        int current=-1;
        for(int i=0;i<presetCount && current<0;++i) {
            bool same=std::lround(3*owner.getParamNormalized(111))==presets[i].mode;
            for(int k=0;k<9 && same;++k) same=std::abs(owner.getParamNormalized(100+k)-presets[i].values[k])<5e-4;
            if(same) current=i;
        }
        if(confirmation>=240) std::snprintf(info,sizeof info,"Confirm %s   ▾",presets[confirmation-240].name);
        else std::snprintf(info,sizeof info,"%s   ▾",current>=0?presets[current].name:"Custom");
        presetMenu->setTitle(info);
        for(int i=0;i<presetCount;++i) {
            std::snprintf(info,sizeof info,"%s%s   ·   %s",confirmation==240+i?"Confirm ":current==i?"✓  ":"",
                          presets[i].name,modeName(presets[i].mode));
            presetsUI[i]->setTitle(info);
        }
        axis->setText(d.mode==3?"BANK POSITION   →        ↑ WARP":"← Older     POSITION     Newer →        ↑ SIZE");
        double rate=d.quality<2?32000.:16000.;
        if(d.mode==3) std::snprintf(info,sizeof info,"%u / %u banks stored   ·   %s",d.valid,d.capacity,d.gate?"Glitch held":"Hold Trigger to glitch");
        else if(d.mode==2 && d.tap) std::snprintf(info,sizeof info,"Tap %.1f ms   ·   %.2f s recorded   /   %.2f s free",1000*d.tap/rate,d.valid/rate,(d.capacity-d.valid)/rate);
        else std::snprintf(info,sizeof info,"%.2f s recorded    /    %.2f s free",d.valid/rate,(d.capacity-d.valid)/rate);
        extent->setText(info);
        std::snprintf(info,sizeof info,"IN %.2f%%  ·  OUT %.2f%%",100*d.input,100*d.output);
        meter->setText(info);
        recall->setMouseEnabled(d.point);
        recall->setWantsFocus(d.point);
        recall->setTitle(!d.point?"No mark":confirmation==201?"Confirm recall":"Recall");
        resetButton->setTitle(confirmation==202?"Confirm reset":"Reset");
        mark->setTitle(d.point?"Replace mark":"Mark");
        memo->setText(d.point?(d.marked?"Frozen point saved":"Live point saved"):"No mark yet");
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
            "Frozen   /   Feedback stops recording and adds reverb. Double-click Pitch for unison.":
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
        setRect(ViewRect(0,0,int32_t(W),int32_t(H)));
        setIdleRate(50);
    }
    int32_t getKnobMode() const override {return VSTGUI::kLinearMode;}
    bool PLUGIN_API open(void* parent,const PlatformType& type) override {
        frame=new CFrame({0,0,W,H},this);
        frame->setBackgroundColor(theme::ground);
        frame->setFocusDrawingEnabled(false);
        owner.probe();
        frame->addView(new theme::Contours({0,0,W,130}));
        frame->addView(new theme::Cloud({22,16,74,68},theme::soft,true));
        auto title=label({88,14,420,48},"CUMULUS",white);
        title->setFont(theme::font(28,true));
        auto subtitle=label({89,46,420,64},"G R A N U L A R   T E X T U R E   P R O C E S S O R",theme::soft);
        subtitle->setFont(theme::font(10));

        // Panels first so every control draws above them.
        frame->addView(new theme::Panel({22,126,878,292},"","",mint));
        frame->addView(new theme::Panel({22,304,878,496},"GRAIN","Catch a passing shape",mint));
        frame->addView(new theme::Panel({22,508,540,712},"ATMOSPHERE","Let it drift",theme::lavender));
        frame->addView(new theme::Panel({552,508,878,712},"MEMORY","Return to a cloud you liked",gold));
        frame->addView(new theme::Cloud({682,521,896,735},gold,false));

        axis=label({36,130,470,152},"",mint);
        extent=label({470,130,864,152},"",theme::soft,kRightText);
        history=new History({36,156,864,280},owner);
        frame->addView(history);

        const CCoord modeX[]={22,130,230,364},modeW[]={100,92,126,96};
        for(int i=0;i<4;++i) {
            modes[i]=new CTextButton({modeX[i],82,modeX[i]+modeW[i],114},this,210+i,modeName(i));
            frame->addView(modes[i]);
        }
        label({494,82,552,114},"Quality",theme::muted,kRightText)->setFont(theme::font(12));
        qualityMenu=new CTextButton({558,82,722,114},this,230,"");
        theme::style(qualityMenu);
        frame->addView(qualityMenu);
        label({330,26,384,58},"Preset",theme::muted,kRightText)->setFont(theme::font(12));
        presetMenu=new CTextButton({390,26,584,58},this,231,"");
        theme::style(presetMenu);
        frame->addView(presetMenu);
        meter=label({722,82,878,114},"",theme::muted,kRightText);
        meter->setFont(theme::font(12));

        Sound defaults;
        CColor lavender=theme::lavender;
        for(int i=0;i<9;++i) {
            bool grain=i<5;
            CCoord width=grain?164.8:121.5,cx=38+width*((grain?i:i-5)+.5);
            CCoord top=grain?356:564,size=grain?84:76;
            label({cx-width/2,top,cx+width/2,top+18},names[i],white,kCenterText)->setFont(theme::font(13));
            auto dial=new theme::Dial({cx-size/2,top+20,cx+size/2,top+20+size},this,100+i,grain?mint:lavender,i==2);
            dial->setDefaultValue(defaults.values[i]);
            frame->addView(dial);
            controls[i]=dial;
            readings[i]=label({cx-width/2,top+22+size,cx+width/2,top+40+size},"",theme::soft,kCenterText);
            readings[i]->setFont(theme::font(12));
        }
        controls[9]=new CTextButton({594,26,690,58},this,109,"Freeze",CTextButton::kOnOffStyle);
        controls[10]=trigger=new Trigger({700,26,790,58},this);
        controls[12]=new CTextButton({800,26,878,58},this,112,"Bypass",CTextButton::kOnOffStyle);
        for(int i:{9,10,12}) {
            theme::style(static_cast<CTextButton*>(controls[i]),i==12?theme::coral:white);
            frame->addView(controls[i]);
        }
        mark=new CTextButton({568,566,718,598},this,200,"Mark");
        recall=new CTextButton({568,606,718,638},this,201,"Recall");
        resetButton=new CTextButton({568,646,718,678},this,202,"Reset");
        cancel=new CTextButton({728,646,862,678},this,203,"Cancel");
        for(auto button:{mark,recall,resetButton,cancel}) {
            theme::style(button,button==recall?gold:white);
            frame->addView(button);
        }
        memo=label({568,684,862,704},"",gold);
        memo->setFont(theme::font(12));
        auto rule=new CTextLabel({22,723,878,724},"");
        rule->setBackColor(theme::edge);
        rule->setFrameColor(theme::edge);
        rule->setMouseEnabled(false);
        frame->addView(rule);
        hint=label({22,730,878,750},"",theme::muted);
        hint->setFont(theme::font(12));
        status=label({22,754,878,776},"",gold);
        status->setFont(theme::font(12));

        // Quality list opens below its button, above everything else.
        qualityList=new CViewContainer({558,116,722,248});
        qualityList->setBackgroundColor(theme::edge);
        for(int i=0;i<4;++i) {
            qualitiesUI[i]=new CTextButton({0,CCoord(i*33),164,CCoord(i*33+32)},this,220+i,qualityName(i));
            theme::style(qualitiesUI[i]);
            qualitiesUI[i]->setRoundRadius(0);
            qualityList->addView(qualitiesUI[i]);
        }
        qualityList->setVisible(false);
        frame->addView(qualityList);
        presetList=new CViewContainer({390,60,584,CCoord(60+33*presetCount)});
        presetList->setBackgroundColor(theme::edge);
        for(int i=0;i<presetCount;++i) {
            presetsUI[i]=new CTextButton({0,CCoord(i*33),194,CCoord(i*33+32)},this,240+i,presets[i].name);
            theme::style(presetsUI[i]);
            presetsUI[i]->setRoundRadius(0);
            presetList->addView(presetsUI[i]);
        }
        presetList->setVisible(false);
        frame->addView(presetList);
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
        if(id==230 || id==231) {
            if(v>0) {
                auto list=id==230?qualityList:presetList;
                (id==230?presetList:qualityList)->setVisible(false);
                list->setVisible(!list->isVisible());
            }
            return;
        }
        if(id>=200) {
            if(v>0) {
                if(id>=220) qualityList->setVisible(false);
                if(id>=240) presetList->setVisible(false);
                command(id);
                refresh();
            }
            return;
        }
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
        shownMode=-1;
        if(frame) {frame->close(); frame=nullptr;}
    }
};
IPlugView* Controller::createView(FIDString name) {
    if(name && !std::strcmp(name,ViewType::kEditor)) return new Editor(*this);
    return nullptr;
}
}
