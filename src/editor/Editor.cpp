#include <algorithm>
#include "History.h"
#include "Theme.h"
#include "Presets.h"
#include "PresetFile.h"
#include "engine/Motion.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/cscrollview.h"
#include <string>
#include <vector>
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
constexpr CCoord W=900,H=968;
constexpr const char* names[]={"Position","Size","Pitch","Density","Texture","Dry / Wet",
                                "Stereo spread","Feedback","Reverb"};
constexpr const char* scatterNames[]={"Position scatter","Size scatter","Pitch scatter"};
constexpr const char* stepNames[]={"1/1","1/2","1/4","1/8","1/8T","1/16","1/16T","1/32"};
const char* stepName(double step) {
    for(int i=0;i<8;++i) if(std::abs(gridSteps[i]-step)<1e-9) return stepNames[i];
    return "";
}

}
class Editor final : public VSTGUIEditor, public IControlListener {
    Controller& owner;
    // Parameters 100–119 by ID offset; 111 (mode) has no control.
    CControl* controls[20]{};
    // The nine dials, then Tape (117), Feedback boost (118) and Envelope (119).
    CTextLabel* readings[12]{};
    CTextLabel* motion[4]{};
    CTextLabel* hint{};
    Trigger* trigger{};
    History* history{};
    CTextLabel *extent{},*status{},*meter{};
    CTextButton *mark{},*recall{},*resetButton{},*cancel{};
    CTextButton *modes[4]{},*qualitiesUI[4]{},*qualityMenu{};
    CViewContainer* qualityList{};
    CTextButton *presetMenu{},*presetsUI[presetCount]{},*userRow{},*saveRow{},*saveButton{};
    CViewContainer *presetList{},*userPanel{},*savePanel{};
    CScrollView* userList{};
    CTextButton* reveal{};
    CTextEdit* saveName{};
    std::vector<UserPreset> userPresets;
    bool replacing{};
    char message[192]{};
    static constexpr int firstUser=300;
    CTextLabel *axis{},*memo{};
    int shownMode=-1;
    int confirmation{};
    uint64_t capture{};
    int mode{};
    const char* notice=nullptr;
    std::optional<PresetValues> presetFor(int id) const {
        if(id>=240 && id<240+presetCount) {
            const auto& p=presets[id-240];
            return PresetValues{p.mode,p.values,p.sync,p.scatter,p.tape,p.boost,p.envelope};
        }
        if(id>=firstUser && id<firstUser+int(userPresets.size())) return userPresets[id-firstUser].sound;
        return std::nullopt;
    }
    const char* presetName(int id) const {
        return id<firstUser?presets[id-240].name:userPresets[id-firstUser].name.c_str();
    }
    PresetValues currentSound() const {
        PresetValues p{int(std::lround(3*owner.getParamNormalized(111))),{}};
        for(int i=0;i<9;++i) p.values[i]=owner.getParamNormalized(100+i);
        p.sync=owner.getParamNormalized(113)>=.5;
        for(int i=0;i<3;++i) p.scatter[i]=owner.getParamNormalized(114+i);
        p.tape=owner.getParamNormalized(117);
        p.boost=owner.getParamNormalized(118);
        p.envelope=owner.getParamNormalized(119);
        return p;
    }
    static bool matches(const PresetValues& a,const PresetValues& b) {
        if(a.mode!=b.mode) return false;
        for(int k=0;k<9;++k) if(std::abs(a.values[k]-b.values[k])>=5e-4) return false;
        for(int k=0;k<3;++k) if(std::abs(a.scatter[k]-b.scatter[k])>=5e-4) return false;
        if(std::abs(a.tape-b.tape)>=5e-4 || std::abs(a.boost-b.boost)>=5e-4) return false;
        if(std::abs(a.envelope-b.envelope)>=5e-4) return false;
        return a.sync==b.sync;
    }
    void hidePopovers(CViewContainer* keep=nullptr) {
        for(auto view:{qualityList,presetList,userPanel,savePanel})
            if(view && view!=keep) view->setVisible(false);
    }
    // Rescan the User folder each time the menu opens, so files added in the
    // Finder or Explorer show up without reopening the editor.
    void rebuildUser() {
        userPresets=scanUserPresets(userPresetFolder());
        userList->removeAll();
        int rows=std::max(1,int(userPresets.size()));
        userList->setContainerSize({0,0,216,CCoord(rows*33)});
        // Show up to ten rows, then scroll; the folder link sits underneath.
        int shown=std::min(rows,10);
        auto panel=userPanel->getViewSize();
        panel.bottom=panel.top+33*shown+33;
        userPanel->setViewSize(panel);
        userPanel->setMouseableArea(panel);
        userList->setViewSize({0,0,216,CCoord(33*shown)});
        userList->setMouseableArea({0,0,216,CCoord(33*shown)});
        reveal->setViewSize({0,CCoord(33*shown),216,CCoord(33*shown+32)});
        reveal->setMouseableArea({0,CCoord(33*shown),216,CCoord(33*shown+32)});
        if(userPresets.empty()) {
            auto none=new CTextLabel({0,0,216,32},"No saved presets");
            none->setTransparency(true);
            none->setFontColor(theme::muted);
            none->setFont(theme::font(12));
            userList->addView(none);
        }
        for(int i=0;i<int(userPresets.size());++i) {
            auto row=new CTextButton({0,CCoord(i*33),216,CCoord(i*33+32)},this,firstUser+i,
                                     userPresets[i].name.c_str());
            theme::style(row);
            row->setRoundRadius(0);
            userList->addView(row);
        }
        userList->invalid();
    }
    std::string nextName() const {
        for(int n=1;;++n) {
            auto name="User preset "+std::to_string(n);
            bool taken=false;
            for(auto& p:userPresets) taken|=p.name==name;
            if(!taken) return name;
        }
    }
    void save() {
        std::string name=saveName->getText().getString();
        while(!name.empty() && name.back()==' ') name.pop_back();
        while(!name.empty() && name.front()==' ') name.erase(0,1);
        auto result=saveUserPreset(userPresetFolder(),name,currentSound(),replacing);
        replacing=false;
        if(result==SaveResult::Exists) {
            replacing=true;
            std::snprintf(message,sizeof message,"\"%s\" already exists. Click Replace to overwrite it, or rename.",name.c_str());
            return;
        }
        if(result==SaveResult::Invalid)
            std::snprintf(message,sizeof message,"Choose a name without / \\ : * ? \" < > | or leading dots.");
        else if(result==SaveResult::Failed)
            std::snprintf(message,sizeof message,"Could not save to the User folder.");
        else {
            std::snprintf(message,sizeof message,"Saved \"%s\" to User presets.",name.c_str());
            savePanel->setVisible(false);
            userPresets=scanUserPresets(userPresetFolder());
        }
    }
    void command(int id) {
        const auto& d=owner.display();
        if(id==203) {
            if(!confirmation && (d.recovery || d.cleared)) owner.request("CMLS/1/ack");
            confirmation=0;
            notice=nullptr;
            return;
        }
        bool chooseMode=id>=210 && id<214, chooseQuality=id>=220 && id<224;
        auto chosen=presetFor(id);
        bool choosePreset=chosen.has_value();
        if((chooseMode && id==210+d.mode) || (chooseQuality && id==220+d.quality)) {
            confirmation=0;
            return;
        }
        bool destructive=chooseQuality || (chooseMode && (d.mode==3)!=(id==213)) ||
            (choosePreset && (d.mode==3)!=(chosen->mode==3));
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
            const auto& p=*chosen;
            owner.startGroupEdit();
            auto set=[&](int32_t param,double value) {
                owner.beginEdit(param);
                owner.setParamNormalized(param,value);
                owner.performEdit(param,value);
                owner.endEdit(param);
            };
            set(111,p.mode/3.);
            for(int i=0;i<9;++i) set(100+i,p.values[i]);
            set(113,p.sync);
            for(int i=0;i<3;++i) set(114+i,p.scatter[i]);
            set(117,p.tape);
            set(118,p.boost);
            set(119,p.envelope);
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
        auto sound=currentSound();
        int current=-1;
        for(int i=0;i<presetCount && current<0;++i)
            if(matches(sound,*presetFor(240+i))) current=240+i;
        for(int i=0;i<int(userPresets.size()) && current<0;++i)
            if(matches(sound,userPresets[i].sound)) current=firstUser+i;
        if(presetFor(confirmation)) std::snprintf(info,sizeof info,"Confirm %s   ▾",presetName(confirmation));
        else std::snprintf(info,sizeof info,"%s   ▾",current>=0?presetName(current):"Custom");
        presetMenu->setTitle(info);
        saveButton->setTitle(replacing?"Replace":"Save");
        for(int i=0;i<presetCount;++i) {
            std::snprintf(info,sizeof info,"%s%s   ·   %s",confirmation==240+i?"Confirm ":current==240+i?"✓  ":"",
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
            notice?notice:*message?message:d.recovery?"State rejected. Previous sound kept.":
            owner.pending()?"Applying command...":d.invalid?"Invalid automation received":
            d.cleared==1?"Spectral mode change cleared history and released Freeze.":
            d.cleared==2?"Quality change cleared history and released Freeze.":
            d.point?(d.marked?"Frozen point saved":"Live point saved"):"Mark a sound to enable Recall");
        for(int i=0;i<20;++i) {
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
        {
            char value[48];
            double tape=controls[17]->getValueNormalized(),boost=controls[18]->getValueNormalized();
            if(tape<5e-4) std::snprintf(value,sizeof value,"Clean");
            else std::snprintf(value,sizeof value,"%.1f %%",100*tape);
            readings[9]->setText(value);
            if(boost<5e-4) std::snprintf(value,sizeof value,"Off");
            else std::snprintf(value,sizeof value,"×%.2f",1+2*boost);
            readings[10]->setText(value);
            double shape=controls[19]->getValueNormalized(),amount=std::abs(shape-.5)*200;
            if(amount<.05) std::snprintf(value,sizeof value,"Texture shape");
            else std::snprintf(value,sizeof value,"%s %.0f %%%s",shape<.5?"Percussive":"Reverse",amount,
                               d.mode?"   inactive":"");
            readings[11]->setText(value);
        }
        // Motion row: what Sync does in this mode, and drift or scatter.
        bool synced=controls[13]->getValueNormalized()>=.5;
        {
            char value[48];
            auto d3=controls[3]->getValueNormalized();
            double step=gridStep(d3);
            if(!synced) std::snprintf(value,sizeof value,"Free timing");
            else if(d.mode==2) std::snprintf(value,sizeof value,d.tap?"Taps override the grid":"Delay and loop in note values");
            else if(d.mode!=0) std::snprintf(value,sizeof value,"inactive in %s",modeName(d.mode));
            else if(step==0) std::snprintf(value,sizeof value,"Trigger only");
            else if(d3>.53) std::snprintf(value,sizeof value,"1/16 grid   ·   %.0f %% chance",100*gridChance(d3));
            else std::snprintf(value,sizeof value,"Grains every %s",stepName(step));
            motion[0]->setText(value);
            for(int i=0;i<3;++i) {
                double v=controls[14+i]->getValueNormalized();
                double amount=std::abs(v-.5)*200;
                if(amount<.05) std::snprintf(value,sizeof value,"Off");
                else if(v<.5) std::snprintf(value,sizeof value,"Drift %.0f %%",amount);
                else std::snprintf(value,sizeof value,"Scatter %.0f %%%s",amount,d.mode?"   inactive":"");
                motion[1+i]->setText(value);
            }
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
            if(view==controls[13]) advice=d.mode==2?"Sync   /   Position and Size pick note values at the host tempo.":
                "Sync   /   Density picks a beat division on the left, a 1/16 grid with chance on the right.";
            if(view==controls[19]) advice=d.mode?"Envelope   /   Shapes Granular grains; inactive in this mode.":
                "Envelope   /   Left: sharp attack and falling tail. Right: grains swell and cut off, like reversed sound.";
            if(view==controls[17]) advice="Tape   /   Wow, flutter and a darker, saturated tone. Safe to automate.";
            if(view==controls[18]) advice="Feedback boost   /   Pushes Feedback up to three times; a limiter keeps it in check.";
            for(int i=0;i<3;++i) if(view==controls[14+i])
                advice=d.mode?"Left of center the control drifts slowly. Scatter on the right needs Granular.":
                    "Left of center the control drifts slowly. Right of center every grain gets its own value.";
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
        frame->addView(new theme::Cloud({22,16,74,68},true));
        auto title=label({88,14,420,48},"CUMULUS",white);
        title->setFont(theme::font(28,true));
        auto subtitle=label({89,46,420,64},"G R A N U L A R   T E X T U R E   P R O C E S S O R",theme::soft);
        subtitle->setFont(theme::font(10));

        // Panels first so every control draws above them.
        frame->addView(new theme::Panel({22,126,878,292},"","",mint));
        frame->addView(new theme::Panel({22,304,878,496},"GRAIN","",mint));
        frame->addView(new theme::Panel({22,508,540,712},"ATMOSPHERE","",theme::lavender));
        frame->addView(new theme::Panel({552,508,878,712},"MEMORY","Return to a cloud you liked",gold));
        // Leave the bottom row clear for Cancel, Dismiss and Acknowledge.
        frame->addView(new theme::Cloud({734,562,856,642},false));
        frame->addView(new theme::Panel({22,724,878,892},"MOTION","Lock to the beat, let grains wander",mint));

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
        // Grain: five dials. Atmosphere: Dry/Wet, Spread, Feedback, Feedback
        // boost, Reverb and Tape (BEADS_UPDATE.md items 3 and 4).
        // Grain also holds Envelope (119) after Texture.
        constexpr int atmosphere[]={5,6,7,18,8,17};
        for(int i=0;i<12;++i) {
            bool grain=i<5 || i==11;
            int id=i<9?i:i==9?17:i==10?18:19;
            int slot=i==11?5:grain?i:int(std::find(std::begin(atmosphere),std::end(atmosphere),id)-atmosphere);
            CCoord width=grain?137.3:84,cx=grain?38+width*(slot+.5):30+width*(slot+.5);
            CCoord top=grain?356:564,size=grain?84:64;
            const char* name=i<9?names[i]:i==9?"Tape":i==10?"Boost":"Envelope";
            if(i==6) name="Spread";
            label({cx-width/2,top,cx+width/2,top+18},name,white,kCenterText)->setFont(theme::font(13));
            CCoord gap=grain?20:24;
            auto dial=new theme::Dial({cx-size/2,top+gap,cx+size/2,top+gap+size},this,100+id,grain?mint:lavender,i==2 || i==11);
            dial->setDefaultValue(i<9?defaults.values[i]:i==11?.5:0);
            frame->addView(dial);
            controls[id]=dial;
            readings[i]=label({cx-width/2,top+gap+2+size,cx+width/2,top+gap+20+size},"",theme::soft,kCenterText);
            readings[i]->setFont(theme::font(12));
        }
        controls[9]=new CTextButton({594,26,690,58},this,109,"Freeze",CTextButton::kOnOffStyle);
        controls[10]=trigger=new Trigger({700,26,790,58},this);
        controls[12]=new CTextButton({800,26,878,58},this,112,"Bypass",CTextButton::kOnOffStyle);
        for(int i:{9,10,12}) {
            theme::style(static_cast<CTextButton*>(controls[i]),i==12?theme::coral:white);
            frame->addView(controls[i]);
        }
        // Motion row (BEADS_UPDATE.md): Sync and the three scatter dials.
        label({50,776,190,794},"Tempo",white,kCenterText)->setFont(theme::font(13));
        controls[13]=new CTextButton({50,814,190,846},this,113,"Sync",CTextButton::kOnOffStyle);
        theme::style(static_cast<CTextButton*>(controls[13]),mint);
        frame->addView(controls[13]);
        motion[0]=label({30,856,270,876},"",theme::soft,kCenterText);
        motion[0]->setFont(theme::font(12));
        for(int i=0;i<3;++i) {
            CCoord cx=395+190*i;
            label({cx-95,776,cx+95,794},scatterNames[i],white,kCenterText)->setFont(theme::font(13));
            auto dial=new theme::Dial({cx-34,796,cx+34,864},this,114+i,mint,true);
            dial->setDefaultValue(.5);
            frame->addView(dial);
            controls[14+i]=dial;
            motion[1+i]=label({cx-95,864,cx+95,882},"",theme::soft,kCenterText);
            motion[1+i]->setFont(theme::font(12));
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
        auto rule=new CTextLabel({22,903,878,904},"");
        rule->setBackColor(theme::edge);
        rule->setFrameColor(theme::edge);
        rule->setMouseEnabled(false);
        frame->addView(rule);
        hint=label({22,910,878,930},"",theme::muted);
        hint->setFont(theme::font(12));
        status=label({22,934,878,956},"",gold);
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
        presetList=new CViewContainer({390,60,650,CCoord(60+33*(presetCount+2))});
        presetList->setBackgroundColor(theme::edge);
        for(int i=0;i<presetCount;++i) {
            presetsUI[i]=new CTextButton({0,CCoord(i*33),260,CCoord(i*33+32)},this,240+i,presets[i].name);
            theme::style(presetsUI[i]);
            presetsUI[i]->setRoundRadius(0);
            presetList->addView(presetsUI[i]);
        }
        userRow=new CTextButton({0,CCoord(presetCount*33),260,CCoord(presetCount*33+32)},this,232,"User   ▸");
        saveRow=new CTextButton({0,CCoord((presetCount+1)*33),260,CCoord((presetCount+1)*33+32)},this,233,"Save preset…");
        for(auto row:{userRow,saveRow}) {
            theme::style(row,gold);
            row->setRoundRadius(0);
            presetList->addView(row);
        }
        presetList->setVisible(false);
        frame->addView(presetList);

        // User presets open beside the menu, level with its User entry.
        CCoord top=60+33*presetCount;
        userPanel=new CViewContainer({652,top,868,top+66});
        userPanel->setBackgroundColor(theme::edge);
        userList=new CScrollView({0,0,216,33},{0,0,216,33},
            CScrollView::kVerticalScrollbar|CScrollView::kAutoHideScrollbars|CScrollView::kDontDrawFrame);
        userList->setBackgroundColor(theme::panel);
        userPanel->addView(userList);
        reveal=new CTextButton({0,33,216,65},this,234,"Show User folder…");
        theme::style(reveal,theme::muted);
        reveal->setRoundRadius(0);
        userPanel->addView(reveal);
        userPanel->setVisible(false);
        frame->addView(userPanel);

        savePanel=new CViewContainer({390,60,700,144});
        savePanel->setBackgroundColor(theme::edge);
        saveName=new CTextEdit({8,8,302,36},nullptr,-1,"");
        saveName->setBackColor(theme::knob);
        saveName->setFrameColor(theme::buttonEdge);
        saveName->setFontColor(white);
        saveName->setFont(theme::font(13));
        saveName->setHoriAlign(kLeftText);
        saveName->setTextInset({8,0});
        savePanel->addView(saveName);
        saveButton=new CTextButton({8,44,150,76},this,235,"Save");
        auto cancelSave=new CTextButton({158,44,302,76},this,236,"Cancel");
        theme::style(saveButton,gold);
        theme::style(cancelSave);
        savePanel->addView(saveButton);
        savePanel->addView(cancelSave);
        savePanel->setVisible(false);
        frame->addView(savePanel);
        userPresets=scanUserPresets(userPresetFolder());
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
                bool show=!list->isVisible();
                hidePopovers();
                if(show && id==231) rebuildUser();
                list->setVisible(show);
            }
            return;
        }
        if(id>=232 && id<=236) {
            if(v<=0) return;
            if(id==232) userPanel->setVisible(!userPanel->isVisible());
            if(id==233) {
                hidePopovers(savePanel);
                replacing=false;
                *message=0;
                saveName->setText(nextName().c_str());
                savePanel->setVisible(true);
                saveName->takeFocus();
            }
            if(id==234) {
                hidePopovers();
                if(!revealFolder(userPresetFolder()))
                    std::snprintf(message,sizeof message,"Could not open the User folder.");
            }
            if(id==235) save();
            if(id==236) {replacing=false; *message=0; savePanel->setVisible(false);}
            refresh();
            return;
        }
        if(id>=200) {
            if(v>0) {
                if(id>=220) qualityList->setVisible(false);
                if(id>=240) hidePopovers();
                *message=0;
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
